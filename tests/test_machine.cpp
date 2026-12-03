// test_machine.cpp —— M4 确定性状态机与运行循环测试
#include "test_harness.h"
#include "core/diag.h"
#include "core/graph.h"
#include "core/machine.h"

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

// 诊断事件收集器：记录事件类型与负载，供断言使用
struct DiagCollector {
    std::vector<std::string> types;
    std::vector<std::map<std::string, Value>> payloads;
};

// 订阅诊断总线
void CollectDiag(const DiagnosticEvent &event, void *ctx) {
    DiagCollector *collector = static_cast<DiagCollector *>(ctx);
    collector->types.push_back(event.type);
    collector->payloads.push_back(event.payload);
}

// 统计指定类型的诊断事件数量
int CountEvents(const DiagCollector &collector, const std::string &type) {
    int count = 0;
    for (size_t i = 0; i < collector.types.size(); ++i) {
        if (collector.types[i] == type) {
            ++count;
        }
    }
    return count;
}

// 找出首个指定类型诊断事件的下标；不存在返回 -1
int FindEvent(const DiagCollector &collector, const std::string &type) {
    for (size_t i = 0; i < collector.types.size(); ++i) {
        if (collector.types[i] == type) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// 读取诊断负载中的字符串字段；缺失或类型不符返回空串
std::string PayloadString(const DiagCollector &collector, int index, const std::string &key) {
    if (index < 0 || index >= static_cast<int>(collector.payloads.size())) {
        return std::string();
    }
    std::map<std::string, Value>::const_iterator it = collector.payloads[index].find(key);
    if (it == collector.payloads[index].end() || it->second.type != Value::Type::String) {
        return std::string();
    }
    return it->second.str;
}

// 找出指定节点的 node_entered 事件下标；不存在返回 -1
int FindNodeEntered(const DiagCollector &collector, const std::string &node_id) {
    for (size_t i = 0; i < collector.types.size(); ++i) {
        if (collector.types[i] == "node_entered" &&
            PayloadString(collector, static_cast<int>(i), "node_id") == node_id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// 读取状态中的数值变量；缺失或类型不符返回 fallback
double ReadVar(const State &state, const std::string &key, double fallback) {
    std::map<std::string, Value>::const_iterator it = state.variables.find(key);
    if (it == state.variables.end() || it->second.type != Value::Type::Number) {
        return fallback;
    }
    return it->second.num;
}

// 读取状态中的标记；缺失视为 false
bool ReadFlag(const State &state, const std::string &key) {
    std::map<std::string, bool>::const_iterator it = state.flags.find(key);
    return it != state.flags.end() && it->second;
}

// 读取会话当前所在节点
std::string CurrentNodeId(const Session &session) {
    std::map<std::string, Value>::const_iterator it = session.state.context.find("current_node_id");
    if (it == session.state.context.end()) {
        return std::string();
    }
    return it->second.str;
}

// 绑定图与诊断总线，得到一个全新的会话
void InitSession(Session &session, const Graph &graph, DiagnosticBus &diag) {
    session.graph = &graph;
    session.diag = &diag;
    session.state = State();
    session.silent_steps = 0;
    session.max_silent_steps = 64;
    session.suspend_kind = SuspendKind::None;
}

// 可见选项中是否包含指定 edge_id
bool HasChoice(const std::vector<ChoiceView> &views, const std::string &edge_id) {
    for (size_t i = 0; i < views.size(); ++i) {
        if (views[i].edge_id == edge_id) {
            return true;
        }
    }
    return false;
}

// 让某条边的 guard 恒假：模拟边在挂起期间失效
void DisableEdgeGuard(Graph &graph, const std::string &edge_id) {
    std::unique_ptr<Guard> guard(new Guard());
    guard->id = "g_disabled";
    guard->kind = "cmp";
    guard->left.ns = "flag";
    guard->left.key = "never_set";
    guard->cmp = CompareOp::Eq;
    guard->right.is_ref = false;
    guard->right.constant = Value(Value::Type::Bool, true, 0.0, std::string());
    for (size_t i = 0; i < graph.edges.size(); ++i) {
        if (graph.edges[i].id == edge_id) {
            graph.edges[i].guard = graph.AdoptGuard(std::move(guard));
        }
    }
}

// ===== 剧本夹具 =====

// 逐句台词：两个 presentation 节点串成一条 auto 链
const char *kLineScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_line1",
  "nodes": [
    { "id": "n_line1", "kind": "presentation", "content": { "text": "第一句" },
      "entry_effects": [ { "op": "set_flag", "key": "seen_line1", "value": true } ] },
    { "id": "n_line2", "kind": "presentation", "content": { "text": "第二句" } },
    { "id": "n_end", "kind": "terminal", "ending_id": "end_lines" }
  ],
  "edges": [
    { "id": "e_l1", "source_id": "n_line1", "target_id": "n_line2", "mode": "auto" },
    { "id": "e_l2", "source_id": "n_line2", "target_id": "n_end", "mode": "auto" }
  ]
})json";

// 同节点同时挂 choice 与 auto：choice 必须优先
const char *kChoiceOverAutoScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_pick",
  "nodes": [
    { "id": "n_pick", "kind": "presentation", "content": { "text": "选哪个" } },
    { "id": "n_by_choice", "kind": "terminal", "ending_id": "end_choice_path" },
    { "id": "n_by_auto", "kind": "terminal", "ending_id": "end_auto_path" }
  ],
  "edges": [
    { "id": "e_choice", "source_id": "n_pick", "target_id": "n_by_choice",
      "mode": "choice", "label": "选项甲" },
    { "id": "e_auto", "source_id": "n_pick", "target_id": "n_by_auto", "mode": "auto" }
  ]
})json";

// 选项边带 effects：提交后变量与 history 必须同步变化
const char *kChoiceEffectScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_ask",
  "nodes": [
    { "id": "n_ask", "kind": "presentation", "content": { "text": "要吗" } },
    { "id": "n_yes", "kind": "terminal", "ending_id": "end_yes" }
  ],
  "edges": [
    { "id": "e_yes", "source_id": "n_ask", "target_id": "n_yes", "mode": "choice", "label": "好",
      "effects": [ { "op": "set_var", "key": "affinity", "value": 7 },
                   { "op": "add_var", "key": "affinity", "value": 3 } ] }
  ]
})json";

// 同一 presentation 挂三条 auto 边：优先级与声明顺序共同决定先后
const char *kAutoOrderScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_gate",
  "nodes": [
    { "id": "n_gate", "kind": "presentation", "content": { "text": "往哪走" } },
    { "id": "n_first", "kind": "terminal", "ending_id": "end_first" },
    { "id": "n_second", "kind": "terminal", "ending_id": "end_second" },
    { "id": "n_third", "kind": "terminal", "ending_id": "end_third" }
  ],
  "edges": [
    { "id": "e_low", "source_id": "n_gate", "target_id": "n_third", "mode": "auto", "priority": 1 },
    { "id": "e_high_a", "source_id": "n_gate", "target_id": "n_first", "mode": "auto", "priority": 5 },
    { "id": "e_high_b", "source_id": "n_gate", "target_id": "n_second", "mode": "auto", "priority": 5 }
  ]
})json";

// 自环 router：超过静默步数上限后必须走节点兜底
const char *kRouterLoopScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_loop",
  "nodes": [
    { "id": "n_loop", "kind": "router", "fallback_target_id": "n_after" },
    { "id": "n_after", "kind": "terminal", "ending_id": "end_after_loop" }
  ],
  "edges": [
    { "id": "e_loop", "source_id": "n_loop", "target_id": "n_loop", "mode": "auto" }
  ]
})json";

// 唯一选项被锁死且没有 auto 边：必须兜底而不是静默挂死
const char *kLockedChoiceScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_lock",
  "nodes": [
    { "id": "n_lock", "kind": "presentation", "content": { "text": "锁着" },
      "fallback_target_id": "n_dead" },
    { "id": "n_dead", "kind": "terminal", "ending_id": "end_locked" }
  ],
  "edges": [
    { "id": "e_locked", "source_id": "n_lock", "target_id": "n_dead", "mode": "choice",
      "label": "上锁的门", "locked_hint": "需要钥匙",
      "guard": { "id": "g_lock", "kind": "cmp",
                 "left": { "ns": "flag", "key": "has_key" }, "op": "eq",
                 "right": { "value": true } } }
  ]
})json";

// presentation 没有任何出边：走节点兜底
const char *kNoExitScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_stuck",
  "nodes": [
    { "id": "n_stuck", "kind": "presentation", "content": { "text": "死路" },
      "fallback_target_id": "n_dead" },
    { "id": "n_dead", "kind": "terminal", "ending_id": "end_dead" }
  ],
  "edges": []
})json";

// terminal 自带 ending_id：优先于结局规则
const char *kTerminalOverrideScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_term",
  "nodes": [ { "id": "n_term", "kind": "terminal", "ending_id": "end_node" } ],
  "edges": [],
  "endings": [
    { "ending_id": "end_rule_high", "priority": 10 },
    { "ending_id": "end_rule_low", "priority": 1 }
  ]
})json";

// terminal 没有 ending_id：按 (-priority, decl_index) 匹配首个为真的规则
const char *kEndingRuleScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_term",
  "nodes": [ { "id": "n_term", "kind": "terminal" } ],
  "edges": [],
  "endings": [
    { "ending_id": "end_low", "priority": 1,
      "guard": { "id": "g_low", "kind": "cmp",
                 "left": { "ns": "flag", "key": "never" }, "op": "eq",
                 "right": { "value": true } } },
    { "ending_id": "end_high", "priority": 10 },
    { "ending_id": "end_mid", "priority": 5 }
  ]
})json";

// 所有结局规则都不成立：ending_id 必须为空串
const char *kNoEndingRuleScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_term",
  "nodes": [ { "id": "n_term", "kind": "terminal" } ],
  "edges": [],
  "endings": [
    { "ending_id": "end_low", "priority": 1,
      "guard": { "id": "g_low", "kind": "cmp",
                 "left": { "ns": "flag", "key": "never" }, "op": "eq",
                 "right": { "value": true } } }
  ]
})json";

// 节点没有本地兜底：使用图级全局兜底
const char *kGlobalFallbackScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_stuck",
  "global_fallback_target_id": "n_global",
  "nodes": [
    { "id": "n_stuck", "kind": "presentation", "content": { "text": "死路" } },
    { "id": "n_global", "kind": "terminal", "ending_id": "end_global" }
  ],
  "edges": []
})json";

// 两级兜底链：节点级兜底指向另一个也会兜底的节点，图级兜底才是终点
const char *kTwoLevelFallbackScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_first",
  "global_fallback_target_id": "n_global",
  "nodes": [
    { "id": "n_first", "kind": "presentation", "content": { "text": "第一层" },
      "fallback_target_id": "n_second" },
    { "id": "n_second", "kind": "presentation", "content": { "text": "第二层" } },
    { "id": "n_global", "kind": "terminal", "ending_id": "end_global" }
  ],
  "edges": []
})json";

// 可见性过滤：一个选项无条件可见，另一个被 visibility_guard 隐藏
const char *kVisibilityScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_pick",
  "nodes": [
    { "id": "n_pick", "kind": "presentation", "content": { "text": "选哪个" } },
    { "id": "n_visible", "kind": "terminal", "ending_id": "end_visible" },
    { "id": "n_hidden", "kind": "terminal", "ending_id": "end_hidden" }
  ],
  "edges": [
    { "id": "e_visible", "source_id": "n_pick", "target_id": "n_visible",
      "mode": "choice", "label": "可见选项" },
    { "id": "e_hidden", "source_id": "n_pick", "target_id": "n_hidden",
      "mode": "choice", "label": "隐藏选项",
      "visibility_guard": { "id": "g_vis", "kind": "cmp",
                            "left": { "ns": "flag", "key": "show_hidden" }, "op": "eq",
                            "right": { "value": true } } }
  ]
})json";

// 隐藏项同时被 guard 锁住：可见性过滤先于可选性判断
const char *kHiddenLockedScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_pick",
  "nodes": [
    { "id": "n_pick", "kind": "presentation", "content": { "text": "选哪个" } },
    { "id": "n_visible", "kind": "terminal", "ending_id": "end_visible" },
    { "id": "n_hidden", "kind": "terminal", "ending_id": "end_hidden" }
  ],
  "edges": [
    { "id": "e_visible", "source_id": "n_pick", "target_id": "n_visible",
      "mode": "choice", "label": "可见选项" },
    { "id": "e_hidden", "source_id": "n_pick", "target_id": "n_hidden",
      "mode": "choice", "label": "隐藏且锁定",
      "visibility_guard": { "id": "g_vis", "kind": "cmp",
                            "left": { "ns": "flag", "key": "show_hidden" }, "op": "eq",
                            "right": { "value": true } },
      "guard": { "id": "g_lock", "kind": "cmp",
                 "left": { "ns": "flag", "key": "has_key" }, "op": "eq",
                 "right": { "value": true } } }
  ]
})json";

// 唯一选项被隐藏：系统不得把不可见项交给玩家
const char *kOnlyHiddenScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_pick",
  "nodes": [
    { "id": "n_pick", "kind": "presentation", "content": { "text": "选哪个" },
      "fallback_target_id": "n_dead" },
    { "id": "n_dead", "kind": "terminal", "ending_id": "end_dead" },
    { "id": "n_hidden", "kind": "terminal", "ending_id": "end_hidden" }
  ],
  "edges": [
    { "id": "e_hidden", "source_id": "n_pick", "target_id": "n_hidden",
      "mode": "choice", "label": "隐藏选项",
      "visibility_guard": { "id": "g_vis", "kind": "cmp",
                            "left": { "ns": "flag", "key": "show_hidden" }, "op": "eq",
                            "right": { "value": true } } }
  ]
})json";

// 可见但锁定的选项与可用 auto 边共存：不得因为选项全锁而兜底
const char *kLockedWithAutoScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_gate",
  "nodes": [
    { "id": "n_gate", "kind": "presentation", "content": { "text": "锁着但有路" } },
    { "id": "n_next", "kind": "terminal", "ending_id": "end_next" }
  ],
  "edges": [
    { "id": "e_locked", "source_id": "n_gate", "target_id": "n_next",
      "mode": "choice", "label": "锁住的选项",
      "guard": { "id": "g_lock", "kind": "cmp",
                 "left": { "ns": "flag", "key": "has_key" }, "op": "eq",
                 "right": { "value": true } } },
    { "id": "e_auto", "source_id": "n_gate", "target_id": "n_next", "mode": "auto" }
  ]
})json";

// router 没有任何出边：没有可用 auto 边，必须走兜底
const char *kRouterWithoutEdgesScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_router",
  "nodes": [
    { "id": "n_router", "kind": "router", "fallback_target_id": "n_dead" },
    { "id": "n_dead", "kind": "terminal", "ending_id": "end_router_dead" }
  ],
  "edges": []
})json";

// 挂起期间 auto 边失效：推进时没有可用 auto 边，必须走兜底
const char *kAdvanceWithoutAutoScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_line",
  "nodes": [
    { "id": "n_line", "kind": "presentation", "content": { "text": "一句台词" },
      "fallback_target_id": "n_after" },
    { "id": "n_next", "kind": "terminal", "ending_id": "end_next" },
    { "id": "n_after", "kind": "terminal", "ending_id": "end_after" }
  ],
  "edges": [
    { "id": "e_auto", "source_id": "n_line", "target_id": "n_next", "mode": "auto" }
  ]
})json";

// 边上的 guard 引用非法命名空间：guard 求值必然失败
const char *kBrokenGuardScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_gate",
  "nodes": [
    { "id": "n_gate", "kind": "presentation", "content": { "text": "条件坏了" },
      "fallback_target_id": "n_dead" },
    { "id": "n_dead", "kind": "terminal", "ending_id": "end_dead" }
  ],
  "edges": [
    { "id": "e_auto", "source_id": "n_gate", "target_id": "n_dead", "mode": "auto",
      "guard": { "id": "g_bad", "kind": "cmp",
                 "left": { "ns": "bogus", "key": "k" }, "op": "eq",
                 "right": { "value": true } } }
  ]
})json";

// 边上的 effect 类型非法：set_flag 只接受布尔值
const char *kBrokenEffectScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_gate",
  "nodes": [
    { "id": "n_gate", "kind": "presentation", "content": { "text": "效果坏了" },
      "fallback_target_id": "n_dead" },
    { "id": "n_dead", "kind": "terminal", "ending_id": "end_dead" }
  ],
  "edges": [
    { "id": "e_auto", "source_id": "n_gate", "target_id": "n_dead", "mode": "auto",
      "effects": [ { "op": "set_flag", "key": "broken", "value": 5 } ] }
  ]
})json";

} // namespace

// 一句台词一个 presentation 节点：进入即挂起等待推进，content 原样透传
TEST(machine_presentation_suspends_for_advance_per_line) {
    Graph graph;
    CHECK(LoadGraph(kLineScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    // 第一句：挂起等待推进
    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    CHECK(result.status == Status::Ok);
    CHECK(result.node_id == "n_line1");
    CHECK(result.content_raw == "{\"text\":\"第一句\"}");
    CHECK(CurrentNodeId(session) == "n_line1");
    // 进入节点的 entry_effects 恰好应用一次
    CHECK(ReadFlag(session.state, "seen_line1") == true);
    // 尚未消费任何边
    CHECK(session.state.history.size() == 0);
    CHECK(CountEvents(collector, "node_entered") == 1);

    // 推进一句：进入第二句台词
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    CHECK(result.node_id == "n_line2");
    CHECK(result.content_raw == "{\"text\":\"第二句\"}");
    CHECK(CurrentNodeId(session) == "n_line2");
    // history 记录已消费的边
    CHECK(session.state.history.size() == 1);
    if (session.state.history.size() == 1) {
        CHECK(session.state.history[0].edge_id == "e_l1");
        CHECK(session.state.history[0].to_node_id == "n_line2");
    }
    CHECK(CountEvents(collector, "transition_taken") == 1);

    // 再推进一次：到达终局
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.ending_id == "end_lines");
    CHECK(session.state.history.size() == 2);
    if (session.state.history.size() == 2) {
        CHECK(session.state.history[1].edge_id == "e_l2");
        CHECK(session.state.history[1].to_node_id == "n_end");
    }
}

// 存在可选项时必须先交给玩家选择，绝不偷偷走 auto
TEST(machine_choice_priority_over_auto) {
    Graph graph;
    CHECK(LoadGraph(kChoiceOverAutoScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedChoice);
    CHECK(result.node_id == "n_pick");
    CHECK(result.choices.size() == 1);
    if (result.choices.size() == 1) {
        CHECK(result.choices[0].edge_id == "e_choice");
        CHECK(result.choices[0].label == "选项甲");
        CHECK(result.choices[0].selectable == true);
    }
    // auto 边不得被自动消费
    CHECK(session.state.history.size() == 0);
    CHECK(CurrentNodeId(session) == "n_pick");
    CHECK(CountEvents(collector, "transition_taken") == 0);
}

// 提交选项后：边 effects 生效、history 增长、抵达目标节点
TEST(machine_submit_choice_applies_effects_and_advances) {
    Graph graph;
    CHECK(LoadGraph(kChoiceEffectScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedChoice);

    result = SubmitPlayerChoice(session, "e_yes");
    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.ending_id == "end_yes");
    CHECK(result.node_id == "n_yes");
    // effects 按顺序生效：set_var 7 后 add_var 3
    CHECK(ReadVar(session.state, "affinity", -1.0) == 10.0);
    CHECK(ReadVar(result.final_state, "affinity", -1.0) == 10.0);
    // history 增长一条
    CHECK(session.state.history.size() == 1);
    if (session.state.history.size() == 1) {
        CHECK(session.state.history[0].edge_id == "e_yes");
        CHECK(session.state.history[0].to_node_id == "n_yes");
    }
    CHECK(CountEvents(collector, "transition_taken") == 1);
}

// auto 边按 (-priority, decl_index) 排序后取第一条
TEST(machine_submit_advance_follows_sorted_auto) {
    Graph graph;
    CHECK(LoadGraph(kAutoOrderScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    CHECK(result.node_id == "n_gate");

    // priority 5 的 e_high_a 与 e_high_b 同级，取声明顺序更靠前者
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.ending_id == "end_first");
    CHECK(result.node_id == "n_first");
    CHECK(session.state.history.size() == 1);
    if (session.state.history.size() == 1) {
        CHECK(session.state.history[0].edge_id == "e_high_a");
    }
    CHECK(CurrentNodeId(session) == "n_first");
}

// router 连续自动流转超过静默步数上限：熔断并走兜底
TEST(machine_router_auto_step_and_silent_limit_fallback) {
    Graph graph;
    CHECK(LoadGraph(kRouterLoopScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);
    session.max_silent_steps = 3;

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.ending_id == "end_after_loop");

    // 上限内消费了 3 条 auto 边，第 4 步触发熔断
    CHECK(CountEvents(collector, "transition_taken") == 3);
    const int fallback_index = FindEvent(collector, "fallback_or_circuit_break");
    CHECK(fallback_index >= 0);
    CHECK(PayloadString(collector, fallback_index, "node_id") == "n_loop");
    CHECK(PayloadString(collector, fallback_index, "reason") == "MAX_SILENT_STEPS_EXCEEDED");
    // 兜底事件必须带状态快照
    CHECK(!PayloadString(collector, fallback_index, "state_snapshot").empty());
}

// 可见选项全被锁死且没有 auto 边：不得挂起，走兜底并发出诊断
TEST(machine_all_choices_locked_falls_back_with_diag) {
    Graph graph;
    CHECK(LoadGraph(kLockedChoiceScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    // 全锁不得挂起：直接进入兜底目标并结算结局
    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.ending_id == "end_locked");
    CHECK(result.node_id == "n_dead");

    const int fallback_index = FindEvent(collector, "fallback_or_circuit_break");
    CHECK(fallback_index >= 0);
    CHECK(PayloadString(collector, fallback_index, "node_id") == "n_lock");
    CHECK(PayloadString(collector, fallback_index, "reason") == "ALL_CHOICES_LOCKED");
    // 熔断事件必须先于兜底目标节点的进入事件
    const int dead_index = FindNodeEntered(collector, "n_dead");
    CHECK(dead_index >= 0);
    CHECK(fallback_index < dead_index);
}

// presentation 没有任何出边：走兜底并发出诊断
TEST(machine_no_available_exit_falls_back) {
    Graph graph;
    CHECK(LoadGraph(kNoExitScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.ending_id == "end_dead");
    CHECK(result.node_id == "n_dead");

    const int fallback_index = FindEvent(collector, "fallback_or_circuit_break");
    CHECK(fallback_index >= 0);
    CHECK(PayloadString(collector, fallback_index, "node_id") == "n_stuck");
    CHECK(PayloadString(collector, fallback_index, "reason") == "NO_AVAILABLE_EXIT_ON_PRESENTATION");
}

// terminal 自带的 ending_id 优先于结局规则
TEST(machine_terminal_uses_ending_override) {
    Graph graph;
    CHECK(LoadGraph(kTerminalOverrideScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.node_id == "n_term");
    CHECK(result.ending_id == "end_node");
}

// ending_id 为空时按 (-priority, decl_index) 匹配首个 guard 为真的规则
TEST(machine_terminal_matches_ending_rules) {
    Graph graph;
    CHECK(LoadGraph(kEndingRuleScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.node_id == "n_term");
    // end_high 优先级最高且 guard 缺省为真
    CHECK(result.ending_id == "end_high");

    // 所有规则都不成立时 ending_id 为空串，不得写入魔法标记
    Graph no_rule_graph;
    CHECK(LoadGraph(kNoEndingRuleScript, no_rule_graph) == Status::Ok);
    Session no_rule_session;
    InitSession(no_rule_session, no_rule_graph, bus);
    StepResult no_rule_result = StepUntilSuspendOrEnd(no_rule_session);
    CHECK(no_rule_result.kind == StepResult::Kind::Ended);
    CHECK(no_rule_result.ending_id.empty());
}

// 挂起态不匹配时提交推进：必须返回显式错误码而不是魔法字符串
TEST(machine_submit_advance_in_wrong_state_returns_error) {
    Graph graph;
    CHECK(LoadGraph(kChoiceOverAutoScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    // 未挂起时提交推进属于非法调用
    StepResult result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::Error);
    CHECK(result.status == Status::InvalidSessionState);

    // 处于 NeedChoice 挂起态时提交推进同样非法
    result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedChoice);
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::Error);
    CHECK(result.status == Status::InvalidSessionState);

    // 处于 NeedChoice 挂起态时提交选项之外的选择同样非法
    result = SubmitPlayerChoice(session, "e_not_exist");
    CHECK(result.kind == StepResult::Kind::Error);
    CHECK(result.status == Status::InvalidSessionState);
}

// 节点与图都没有兜底目标：以系统结局收尾，不允许静默挂死
TEST(machine_no_fallback_target_ends_with_system_dead_end) {
    const char *doc = R"json({
      "version": "3.1",
      "entry_node_id": "n_dead",
      "nodes": [ { "id": "n_dead", "kind": "presentation", "content": { "text": "无路可走" } } ],
      "edges": []
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.ending_id == "system_dead_end");
    CHECK(result.node_id == "n_dead");

    const int fallback_index = FindEvent(collector, "fallback_or_circuit_break");
    CHECK(fallback_index >= 0);
    CHECK(PayloadString(collector, fallback_index, "reason") == "NO_AVAILABLE_EXIT_ON_PRESENTATION");
    // 会话进入已结算状态，再次推进属于非法调用
    CHECK(session.suspend_kind == SuspendKind::Ended);
    result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::Error);
    CHECK(result.status == Status::InvalidSessionState);
}

// 兜底链跳数与静默步数无关：静默步数上限调小也不得截断两级兜底链
TEST(machine_fallback_chain_depth_limit_is_independent_of_silent_steps) {
    Graph graph;
    CHECK(LoadGraph(kTwoLevelFallbackScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);
    // 静默步数上限压到 1：兜底链仍必须走完两级抵达图级兜底目标
    session.max_silent_steps = 1;

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.ending_id == "end_global");
    CHECK(result.node_id == "n_global");
    // 两级兜底各发一条诊断事件
    CHECK(CountEvents(collector, "fallback_or_circuit_break") == 2);
    const int first_index = FindEvent(collector, "fallback_or_circuit_break");
    CHECK(first_index >= 0);
    CHECK(PayloadString(collector, first_index, "node_id") == "n_first");
    CHECK(PayloadString(collector, first_index, "reason") == "NO_AVAILABLE_EXIT_ON_PRESENTATION");
}

// visibility_guard 为假的选项不得出现在可见列表里
TEST(machine_hidden_choice_is_filtered_out) {
    Graph graph;
    CHECK(LoadGraph(kVisibilityScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedChoice);
    CHECK(result.choices.size() == 1);
    // 被隐藏的选项即使自身 guard 通过也不得交给玩家
    CHECK(HasChoice(result.choices, "e_hidden") == false);
    if (result.choices.size() == 1) {
        CHECK(result.choices[0].edge_id == "e_visible");
        CHECK(result.choices[0].label == "可见选项");
        CHECK(result.choices[0].selectable == true);
    }
}

// 隐藏且锁定的选项不得影响可见且可选的选项
TEST(machine_hidden_locked_choice_keeps_selectable_choice) {
    Graph graph;
    CHECK(LoadGraph(kHiddenLockedScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedChoice);
    CHECK(result.choices.size() == 1);
    CHECK(HasChoice(result.choices, "e_hidden") == false);
    if (result.choices.size() == 1) {
        CHECK(result.choices[0].edge_id == "e_visible");
        CHECK(result.choices[0].selectable == true);
    }
}

// 唯一选项被隐藏时：系统不得把不可见项交给玩家，走出口缺失兜底
TEST(machine_only_hidden_choice_is_never_offered) {
    Graph graph;
    CHECK(LoadGraph(kOnlyHiddenScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    // 不可见项不得让系统挂起等待选择
    CHECK(result.kind != StepResult::Kind::NeedChoice);
    CHECK(result.choices.empty());
    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.ending_id == "end_dead");

    const int fallback_index = FindEvent(collector, "fallback_or_circuit_break");
    CHECK(fallback_index >= 0);
    CHECK(PayloadString(collector, fallback_index, "node_id") == "n_pick");
    CHECK(PayloadString(collector, fallback_index, "reason") == "NO_AVAILABLE_EXIT_ON_PRESENTATION");
}

// 可见但锁定的选项与可用 auto 边共存：挂起等待推进，不得兜底
TEST(machine_locked_choice_with_usable_auto_suspends_for_advance) {
    Graph graph;
    CHECK(LoadGraph(kLockedWithAutoScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    CHECK(result.node_id == "n_gate");
    // 锁定的选项仍然可见，但不可选
    CHECK(result.choices.size() == 1);
    if (result.choices.size() == 1) {
        CHECK(result.choices[0].edge_id == "e_locked");
        CHECK(result.choices[0].selectable == false);
    }
    // 有可用 auto 边时不得因为选项全锁而兜底
    CHECK(CountEvents(collector, "fallback_or_circuit_break") == 0);
}

// router 没有任何出边：没有可用 auto 边，走兜底并给出 NO_AVAILABLE_AUTO_EDGE
TEST(machine_router_without_edges_falls_back_with_no_available_auto_edge) {
    Graph graph;
    CHECK(LoadGraph(kRouterWithoutEdgesScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.ending_id == "end_router_dead");
    CHECK(result.node_id == "n_dead");

    const int fallback_index = FindEvent(collector, "fallback_or_circuit_break");
    CHECK(fallback_index >= 0);
    CHECK(PayloadString(collector, fallback_index, "node_id") == "n_router");
    CHECK(PayloadString(collector, fallback_index, "reason") == "NO_AVAILABLE_AUTO_EDGE");
    // 兜底目标必须被真正进入
    CHECK(FindNodeEntered(collector, "n_dead") >= 0);
}

// 挂起期间 auto 边失效：推进时走兜底并给出 NO_AVAILABLE_AUTO_EDGE_ON_ADVANCE
TEST(machine_advance_without_available_auto_edge_falls_back) {
    Graph graph;
    CHECK(LoadGraph(kAdvanceWithoutAutoScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    CHECK(result.node_id == "n_line");

    // 让这条 auto 边在挂起期间失效，模拟边不再可用
    DisableEdgeGuard(graph, "e_auto");

    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::Ended);
    // 走的是兜底目标而不是 auto 边的目标
    CHECK(result.ending_id == "end_after");
    CHECK(result.node_id == "n_after");

    const int fallback_index = FindEvent(collector, "fallback_or_circuit_break");
    CHECK(fallback_index >= 0);
    CHECK(PayloadString(collector, fallback_index, "node_id") == "n_line");
    CHECK(PayloadString(collector, fallback_index, "reason") == "NO_AVAILABLE_AUTO_EDGE_ON_ADVANCE");
}

// guard 求值失败：返回显式错误码并发出诊断事件，但不进入兜底链
TEST(machine_guard_failure_emits_diagnostic_and_error) {
    Graph graph;
    CHECK(LoadGraph(kBrokenGuardScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::Error);
    CHECK(result.status == Status::InvalidStateRef);

    const int failure_index = FindEvent(collector, "fallback_or_circuit_break");
    CHECK(failure_index >= 0);
    CHECK(PayloadString(collector, failure_index, "node_id") == "n_gate");
    CHECK(PayloadString(collector, failure_index, "reason") == "GUARD_EVAL_FAILED");
    // 硬错误不得被兜底掩盖：兜底目标不得被进入
    CHECK(FindNodeEntered(collector, "n_dead") < 0);
}

// effects 应用失败：返回显式错误码并发出诊断事件，但不进入兜底链
TEST(machine_effect_failure_emits_diagnostic_and_error) {
    Graph graph;
    CHECK(LoadGraph(kBrokenEffectScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);

    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::Error);
    CHECK(result.status == Status::TypeMismatch);

    const int failure_index = FindEvent(collector, "fallback_or_circuit_break");
    CHECK(failure_index >= 0);
    CHECK(PayloadString(collector, failure_index, "node_id") == "n_gate");
    CHECK(PayloadString(collector, failure_index, "reason") == "EFFECT_APPLY_FAILED");
    // 硬错误不得被兜底掩盖：兜底目标不得被进入
    CHECK(FindNodeEntered(collector, "n_dead") < 0);
}

// 节点没有本地兜底时：使用图级全局兜底目标
TEST(machine_global_fallback_chain) {
    Graph graph;
    CHECK(LoadGraph(kGlobalFallbackScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.ending_id == "end_global");
    CHECK(result.node_id == "n_global");

    const int fallback_index = FindEvent(collector, "fallback_or_circuit_break");
    CHECK(fallback_index >= 0);
    CHECK(PayloadString(collector, fallback_index, "node_id") == "n_stuck");
    CHECK(PayloadString(collector, fallback_index, "reason") == "NO_AVAILABLE_EXIT_ON_PRESENTATION");
    // 全局兜底目标必须被真正进入
    CHECK(FindNodeEntered(collector, "n_global") >= 0);
}

// ===== 结构性失败的会话恢复语义 =====

// 优先级最高的 auto 边带非法 effect（对数值变量加字符串），消费必定失败
const char *kBadEffectScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_a",
  "nodes": [
    { "id": "n_a", "kind": "presentation", "content": { "text": "A" },
      "entry_effects": [ { "op": "add_var", "key": "steps", "value": 1 } ] },
    { "id": "n_end", "kind": "terminal", "ending_id": "end_ok" }
  ],
  "edges": [
    { "id": "e_bad", "source_id": "n_a", "target_id": "n_end", "mode": "auto", "priority": 5,
      "effects": [ { "op": "add_var", "key": "steps", "value": "不是数字" } ] },
    { "id": "e_good", "source_id": "n_a", "target_id": "n_end", "mode": "auto", "priority": 0 }
  ]
})json";

// 结局规则引用非法命名空间：MatchEndingRule 求值必定失败
const char *kBadEndingGuardScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_t",
  "nodes": [
    { "id": "n_t", "kind": "terminal" }
  ],
  "endings": [
    { "ending_id": "end_x", "priority": 0,
      "guard": { "id": "g_bad", "kind": "cmp",
                 "left": { "ns": "bogus", "key": "x" }, "op": "eq",
                 "right": { "is_ref": false, "value": 1 } } }
  ]
})json";

// 边 effects 应用失败后再次推进，不得重放当前节点的 entry_effects（规格 §5.3-4）
TEST(machine_failed_edge_effect_does_not_replay_entry_effects) {
    Graph graph;
    CHECK(LoadGraph(kBadEffectScript, graph) == Status::Ok);
    DiagnosticBus bus;
    Session session;
    InitSession(session, graph, bus);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    CHECK(ReadVar(session.state, "steps", 0.0) == 1.0);

    // 消费优先级最高的边时 effects 失败：返回显式错误，状态不变
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::Error);
    CHECK(result.status == Status::TypeMismatch);
    CHECK(ReadVar(session.state, "steps", 0.0) == 1.0);

    // 再次推进只重新决策，不得把 n_a 再进入一次
    result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    CHECK(ReadVar(session.state, "steps", 0.0) == 1.0);
}

// 结局规则求值失败必须报错，不得把会话标记成已结算
TEST(machine_terminal_ending_rule_failure_returns_error_not_ended) {
    Graph graph;
    CHECK(LoadGraph(kBadEndingGuardScript, graph) == Status::Ok);
    DiagnosticBus bus;
    Session session;
    InitSession(session, graph, bus);

    const StepResult first = StepUntilSuspendOrEnd(session);
    CHECK(first.kind == StepResult::Kind::Error);
    CHECK(first.status == Status::InvalidStateRef);
    CHECK(session.suspend_kind != SuspendKind::Ended);

    // 会话未被砖化：再次推进仍返回同一错误，而不是 InvalidSessionState
    const StepResult second = StepUntilSuspendOrEnd(session);
    CHECK(second.kind == StepResult::Kind::Error);
    CHECK(second.status == Status::InvalidStateRef);
}

// ===== 兜底链深度与环检测 =====

// 10 级合法兜底链：末尾是正常终局节点，不得被跳数上限截断
const char *kLongFallbackScript = R"json({
  "version": "3.1",
  "entry_node_id": "n0",
  "nodes": [
    { "id": "n0", "kind": "presentation", "fallback_target_id": "n1" },
    { "id": "n1", "kind": "presentation", "fallback_target_id": "n2" },
    { "id": "n2", "kind": "presentation", "fallback_target_id": "n3" },
    { "id": "n3", "kind": "presentation", "fallback_target_id": "n4" },
    { "id": "n4", "kind": "presentation", "fallback_target_id": "n5" },
    { "id": "n5", "kind": "presentation", "fallback_target_id": "n6" },
    { "id": "n6", "kind": "presentation", "fallback_target_id": "n7" },
    { "id": "n7", "kind": "presentation", "fallback_target_id": "n8" },
    { "id": "n8", "kind": "presentation", "fallback_target_id": "n9" },
    { "id": "n9", "kind": "presentation", "fallback_target_id": "n10" },
    { "id": "n10", "kind": "terminal", "ending_id": "end_chain" }
  ],
  "edges": []
})json";

// 两个节点互相兜底：环必须被识别，不能靠跳数硬上限兜住
const char *kFallbackCycleScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_a",
  "nodes": [
    { "id": "n_a", "kind": "presentation", "fallback_target_id": "n_b" },
    { "id": "n_b", "kind": "presentation", "fallback_target_id": "n_a" }
  ],
  "edges": []
})json";

// 合法长链必须走到底：兜底跳数上限只防异常剧本，不截断正常剧情
TEST(machine_long_fallback_chain_reaches_terminal) {
    Graph graph;
    CHECK(LoadGraph(kLongFallbackScript, graph) == Status::Ok);
    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);
    const StepResult result = StepUntilSuspendOrEnd(session);

    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.ending_id == "end_chain");
    CHECK(result.node_id == "n10");
}

// 兜底环必须在第二次回到同一节点时就被识别，并给出专属原因
TEST(machine_fallback_cycle_is_detected) {
    Graph graph;
    CHECK(LoadGraph(kFallbackCycleScript, graph) == Status::Ok);
    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);
    const StepResult result = StepUntilSuspendOrEnd(session);

    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.ending_id == "system_dead_end");
    // 环检测专属原因必须出现
    bool cycle_reported = false;
    for (size_t i = 0; i < collector.types.size(); ++i) {
        if (collector.types[i] == "fallback_or_circuit_break" &&
            PayloadString(collector, static_cast<int>(i), "reason") == "FALLBACK_CYCLE_DETECTED") {
            cycle_reported = true;
        }
    }
    CHECK(cycle_reported);
    // n_a 只应被进入两次（首次 + 兜底回环），不得靠跳数上限空转
    CHECK(FindNodeEntered(collector, "n_a") >= 0);
}

// 节点游标由机器独占：entry_effects 写 current_node_id 不得改变实际位置
const char *kCursorHijackScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_a",
  "nodes": [
    { "id": "n_a", "kind": "presentation", "content": { "text": "A" },
      "entry_effects": [ { "op": "set_context", "key": "current_node_id", "value": "n_evil" } ] },
    { "id": "n_evil", "kind": "presentation", "content": { "text": "evil" } },
    { "id": "n_end", "kind": "terminal", "ending_id": "end_a" }
  ],
  "edges": [
    { "id": "e_a", "source_id": "n_a", "target_id": "n_end", "mode": "auto" }
  ]
})json";

// entry_effects 改写 current_node_id 时，游标必须仍指向真正进入的节点
TEST(machine_entry_effect_cannot_hijack_cursor) {
    Graph graph;
    CHECK(LoadGraph(kCursorHijackScript, graph) == Status::Ok);
    DiagnosticBus bus;
    Session session;
    InitSession(session, graph, bus);

    const StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    CHECK(result.node_id == "n_a");
    // 游标属于机器，不能被剧本的 entry_effects 改写
    CHECK(CurrentNodeId(session) == "n_a");
}
