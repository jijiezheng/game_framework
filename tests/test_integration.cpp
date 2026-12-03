// test_integration.cpp —— T8 端到端集成测试：一份完整剧本图串起 M1–M6 全链路
#include "test_harness.h"
#include "core/diag.h"
#include "core/graph.h"
#include "core/manager.h"
#include "core/machine.h"
#include "core/validator.h"

#include <map>
#include <string>
#include <vector>

namespace {

// ===== 诊断事件收集 =====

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

// 读取诊断负载中的字符串字段；下标越界、缺失或类型不符返回空串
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

// 找出首个指定类型、且负载中 key 字段等于 value 的事件下标；不存在返回 -1
int FindEvent(const DiagCollector &collector, const std::string &type, const std::string &key,
              const std::string &value) {
    for (size_t i = 0; i < collector.types.size(); ++i) {
        if (collector.types[i] != type) {
            continue;
        }
        if (PayloadString(collector, static_cast<int>(i), key) == value) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// 统计指定节点的 node_entered 次数
int CountNodeEntered(const DiagCollector &collector, const std::string &node_id) {
    int count = 0;
    for (size_t i = 0; i < collector.types.size(); ++i) {
        if (collector.types[i] != "node_entered") {
            continue;
        }
        if (PayloadString(collector, static_cast<int>(i), "node_id") == node_id) {
            ++count;
        }
    }
    return count;
}

// ===== 状态读取 =====

// 读取状态中的数值变量；缺失或类型不符返回 fallback
double ReadVar(const State &state, const std::string &key, double fallback) {
    std::map<std::string, Value>::const_iterator it = state.variables.find(key);
    if (it == state.variables.end() || it->second.type != Value::Type::Number) {
        return fallback;
    }
    return it->second.num;
}

// 状态里是否存在该数值变量
bool HasVar(const State &state, const std::string &key) {
    return state.variables.find(key) != state.variables.end();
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

// 播种初始好感度：不同初始状态决定哪个选项解锁
void SeedAffinity(Session &session, double affinity) {
    session.state.variables["affinity"] =
        Value(Value::Type::Number, false, affinity, std::string());
}

// 找到指定 edge_id 的选项视图；不存在返回空指针
const ChoiceView *FindChoice(const std::vector<ChoiceView> &views, const std::string &edge_id) {
    for (size_t i = 0; i < views.size(); ++i) {
        if (views[i].edge_id == edge_id) {
            return &views[i];
        }
    }
    return nullptr;
}

// ===== 剧本夹具 =====

// 完整剧本图：台词节点 → 选项节点 → 分支台词 → 条件路由 → 两个结局
// 台词节点的 content 是透传文本，核心不解析
// 选项边的 guard 由好感度与阈值决定，只有满足条件的那条可提交
// 路由节点的 guard 同时要求分支标记与集合印记，确保分流只认实际走过的支线
// 终局节点不写 ending_id，由结局规则按标记决定结局
const char *kIntegrationScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_greet",
  "global_fallback_target_id": "n_system_end",
  "declarations": {
    "flags": ["took_left", "took_right"],
    "vars": {
      "affinity": 0, "branch_threshold": 1,
      "greet_visits": 0, "pick_visits": 0, "line_visits": 0, "router_visits": 0
    },
    "collections": ["items"]
  },
  "nodes": [
    { "id": "n_greet", "kind": "presentation", "content": { "text": "你站在岔路口" },
      "entry_effects": [ { "op": "add_var", "key": "greet_visits", "value": 1 } ] },
    { "id": "n_pick", "kind": "presentation", "content": { "text": "走哪边" },
      "entry_effects": [ { "op": "add_var", "key": "pick_visits", "value": 1 } ] },
    { "id": "n_left_line", "kind": "presentation", "content": { "text": "你走向左边" },
      "entry_effects": [ { "op": "set_flag", "key": "took_left", "value": true },
                         { "op": "add_var", "key": "line_visits", "value": 1 } ] },
    { "id": "n_right_line", "kind": "presentation", "content": { "text": "你走向右边" },
      "entry_effects": [ { "op": "set_flag", "key": "took_right", "value": true },
                         { "op": "add_var", "key": "line_visits", "value": 1 } ] },
    { "id": "n_router", "kind": "router",
      "entry_effects": [ { "op": "add_var", "key": "router_visits", "value": 1 } ],
      "fallback_target_id": "n_system_end" },
    { "id": "n_end_left", "kind": "terminal" },
    { "id": "n_end_right", "kind": "terminal" },
    { "id": "n_system_end", "kind": "terminal", "ending_id": "system_dead_end" }
  ],
  "edges": [
    { "id": "e_greet_to_pick", "source_id": "n_greet", "target_id": "n_pick", "mode": "auto" },
    { "id": "e_pick_left", "source_id": "n_pick", "target_id": "n_left_line", "mode": "choice",
      "label": "走向左边", "locked_hint": "你还不够坚定",
      "guard": { "id": "g_pick_left", "kind": "cmp",
                 "left": { "ns": "var", "key": "affinity", "default_value": 0 },
                 "op": "lt",
                 "right": { "is_ref": true,
                            "ref": { "ns": "var", "key": "branch_threshold", "default_value": 1 } } },
      "effects": [ { "op": "add_item", "key": "items", "value": "左边的印记" } ] },
    { "id": "e_pick_right", "source_id": "n_pick", "target_id": "n_right_line", "mode": "choice",
      "label": "走向右边", "locked_hint": "你还不够坚定",
      "guard": { "id": "g_pick_right", "kind": "cmp",
                 "left": { "ns": "var", "key": "affinity", "default_value": 0 },
                 "op": "ge",
                 "right": { "is_ref": true,
                            "ref": { "ns": "var", "key": "branch_threshold", "default_value": 1 } } },
      "effects": [ { "op": "add_item", "key": "items", "value": "右边的印记" } ] },
    { "id": "e_left_to_router", "source_id": "n_left_line", "target_id": "n_router", "mode": "auto" },
    { "id": "e_right_to_router", "source_id": "n_right_line", "target_id": "n_router", "mode": "auto" },
    { "id": "e_route_left", "source_id": "n_router", "target_id": "n_end_left", "mode": "auto",
      "guard": { "id": "g_route_left", "kind": "and", "children": [
        { "id": "g_route_left_flag", "kind": "cmp",
          "left": { "ns": "flag", "key": "took_left", "default_value": false },
          "op": "eq", "right": { "is_ref": false, "value": true } },
        { "id": "g_route_left_item", "kind": "contains",
          "collection": { "ns": "collection", "key": "items" },
          "item": { "is_ref": false, "value": "左边的印记" } } ] } },
    { "id": "e_route_right", "source_id": "n_router", "target_id": "n_end_right", "mode": "auto",
      "guard": { "id": "g_route_right", "kind": "and", "children": [
        { "id": "g_route_right_flag", "kind": "cmp",
          "left": { "ns": "flag", "key": "took_right", "default_value": false },
          "op": "eq", "right": { "is_ref": false, "value": true } },
        { "id": "g_route_right_item", "kind": "contains",
          "collection": { "ns": "collection", "key": "items" },
          "item": { "is_ref": false, "value": "右边的印记" } } ] } }
  ],
  "endings": [
    { "ending_id": "end_left", "priority": 0,
      "guard": { "id": "g_end_left", "kind": "cmp",
                 "left": { "ns": "flag", "key": "took_left", "default_value": false },
                 "op": "eq", "right": { "is_ref": false, "value": true } } },
    { "ending_id": "end_right", "priority": 0,
      "guard": { "id": "g_end_right", "kind": "cmp",
                 "left": { "ns": "flag", "key": "took_right", "default_value": false },
                 "op": "eq", "right": { "is_ref": false, "value": true } } }
  ]
})json";

// 构造坏剧本：把一条边的目标改成不存在的节点，其余内容与正式剧本一致
std::string MakeBrokenScript() {
    std::string text(kIntegrationScript);
    const std::string from = "\"target_id\": \"n_end_left\"";
    const std::string to = "\"target_id\": \"n_missing\"";
    const size_t pos = text.find(from);
    if (pos == std::string::npos) {
        return std::string();
    }
    text.replace(pos, from.size(), to);
    return text;
}

// 校验报告里的阻断级错误条数
int CountErrors(const ValidationReport &report) {
    int count = 0;
    for (size_t i = 0; i < report.issues.size(); ++i) {
        if (report.issues[i].error) {
            ++count;
        }
    }
    return count;
}

// ===== 通关观测 =====

// 一次通关的观测结果
struct Playthrough {
    StepResult greet;     // 首次进入台词节点
    StepResult pick;      // 推进到选项节点
    StepResult rejected;  // 提交被锁住的选项
    StepResult branch;    // 提交解锁选项后进入的分支台词
    StepResult ending;    // 终局结果
    double greet_visits;
    double pick_visits;
    double line_visits;
    double router_visits;
};

// 一条线路的预期结果
struct Expectation {
    std::string pick_edge;      // 应该可选的选项
    std::string locked_edge;    // 应该被锁住、不可提交的选项
    std::string branch_node;    // 选中后进入的分支节点
    std::string terminal_node;  // 终局所在节点
    std::string ending_id;      // 终局结局
};

// 走完一条线路：进入台词 → 推进到选项 → 试提交锁住的选项 → 提交解锁选项 → 推进到终局
void RunPlaythrough(Session &session, const Expectation &expectation, Playthrough &out) {
    out.greet = StepUntilSuspendOrEnd(session);
    out.pick = SubmitAdvance(session);
    out.rejected = SubmitPlayerChoice(session, expectation.locked_edge);
    out.branch = SubmitPlayerChoice(session, expectation.pick_edge);
    out.ending = SubmitAdvance(session);
    out.greet_visits = ReadVar(session.state, "greet_visits", -1.0);
    out.pick_visits = ReadVar(session.state, "pick_visits", -1.0);
    out.line_visits = ReadVar(session.state, "line_visits", -1.0);
    out.router_visits = ReadVar(session.state, "router_visits", -1.0);
}

// 断言诊断事件序列：进入节点与转移事件成对出现，正常路线不得触发兜底
void CheckCommonDiagnostics(const DiagCollector &events) {
    CHECK(events.types.size() > 0);
    CHECK(events.types[0] == "node_entered");
    CHECK(CountEvents(events, "node_entered") > 0);
    CHECK(CountEvents(events, "transition_taken") > 0);
    CHECK(CountEvents(events, "fallback_or_circuit_break") == 0);
    const int entered = FindEvent(events, "node_entered", "node_id", "n_greet");
    const int moved = FindEvent(events, "transition_taken", "edge_id", "e_greet_to_pick");
    CHECK(entered >= 0);
    CHECK(moved > entered);
    CHECK(PayloadString(events, moved, "target_id") == "n_pick");
    CHECK(CountNodeEntered(events, "n_greet") == 1);
}

// 断言一次通关：选项可见性、guard 分流、router 静默步进、结局归属与入口效果计数
void CheckPlaythrough(const Playthrough &play, const DiagCollector &events,
                      const Expectation &expectation) {
    // 首次进入台词节点：挂起等推进，台词原样透传
    CHECK(play.greet.kind == StepResult::Kind::NeedAdvance);
    CHECK(play.greet.node_id == "n_greet");
    CHECK(play.greet.content_raw == "{\"text\":\"你站在岔路口\"}");
    // 推进到选项节点：两个选项都可见，只有一个可选
    CHECK(play.pick.kind == StepResult::Kind::NeedChoice);
    CHECK(play.pick.node_id == "n_pick");
    CHECK(play.pick.choices.size() == 2);
    const ChoiceView *pickable = FindChoice(play.pick.choices, expectation.pick_edge);
    const ChoiceView *locked = FindChoice(play.pick.choices, expectation.locked_edge);
    CHECK(pickable != nullptr);
    CHECK(locked != nullptr);
    if (pickable != nullptr) {
        CHECK(pickable->selectable);
    }
    if (locked != nullptr) {
        CHECK(!locked->selectable);
        CHECK(!locked->locked_hint.empty());
    }
    // 锁住的选项不能提交：guard 为假时必须拒绝且不改状态
    CHECK(play.rejected.kind == StepResult::Kind::Error);
    CHECK(play.rejected.status == Status::InvalidSessionState);
    // 提交解锁选项后进入对应支线
    CHECK(play.branch.kind == StepResult::Kind::NeedAdvance);
    CHECK(play.branch.node_id == expectation.branch_node);
    // router 静默步进直到终局，结局与所走支线一致
    CHECK(play.ending.kind == StepResult::Kind::Ended);
    CHECK(play.ending.node_id == expectation.terminal_node);
    CHECK(play.ending.ending_id == expectation.ending_id);
    // 每个节点的入口效果只生效一次
    CHECK(play.greet_visits == 1.0);
    CHECK(play.pick_visits == 1.0);
    CHECK(play.line_visits == 1.0);
    CHECK(play.router_visits == 1.0);
    CheckCommonDiagnostics(events);
}

} // namespace

// ===== 用例 =====

// 构造一条线路的预期结果
Expectation MakeExpectation(const std::string &pick_edge, const std::string &locked_edge,
                            const std::string &branch_node, const std::string &terminal_node,
                            const std::string &ending_id) {
    Expectation expectation;
    expectation.pick_edge = pick_edge;
    expectation.locked_edge = locked_edge;
    expectation.branch_node = branch_node;
    expectation.terminal_node = terminal_node;
    expectation.ending_id = ending_id;
    return expectation;
}

// 校验剧本：正式剧本零错误，坏剧本必须报错（反向对照）
void CheckValidatorResult(const Graph &graph) {
    ValidationReport report = ValidateGraph(graph);
    CHECK(!report.HasError());
    CHECK(CountErrors(report) == 0);
    // 反向对照：边指向不存在的节点时校验器必须报错，说明零错误断言不是空断言
    Graph broken;
    CHECK(LoadGraph(MakeBrokenScript(), broken) == Status::Ok);
    ValidationReport broken_report = ValidateGraph(broken);
    CHECK(broken_report.HasError());
    CHECK(CountErrors(broken_report) > 0);
}

// 在独立诊断总线上跑完一条线路：事件收集在 out_events 中
void RunIsolatedPlaythrough(const Graph &graph, double affinity, const Expectation &expectation,
                            Playthrough &out, DiagCollector &out_events) {
    DiagnosticBus bus;
    CHECK(bus.Subscribe(CollectDiag, &out_events) == Status::Ok);
    Session session;
    InitSession(session, graph, bus);
    SeedAffinity(session, affinity);
    RunPlaythrough(session, expectation, out);
}

// 端到端通关：同一份剧本按不同初始状态走两条支线，落到两个不同结局
TEST(integration_full_playthrough_multi_ending) {
    Graph graph;
    CHECK(LoadGraph(kIntegrationScript, graph) == Status::Ok);
    // 静态校验器必须对这份剧本零错误
    CheckValidatorResult(graph);

    const Expectation left = MakeExpectation("e_pick_left", "e_pick_right", "n_left_line",
                                             "n_end_left", "end_left");
    const Expectation right = MakeExpectation("e_pick_right", "e_pick_left", "n_right_line",
                                              "n_end_right", "end_right");

    // 左线：好感度 0，只有"走向左边"解锁
    DiagCollector left_events;
    Playthrough left_play;
    RunIsolatedPlaythrough(graph, 0.0, left, left_play, left_events);
    CheckPlaythrough(left_play, left_events, left);

    // 右线：好感度 3，只有"走向右边"解锁
    DiagCollector right_events;
    Playthrough right_play;
    RunIsolatedPlaythrough(graph, 3.0, right, right_play, right_events);
    CheckPlaythrough(right_play, right_events, right);
}

// 回溯集成：走两步后回溯到第一步，更早节点的入口效果不得重放
TEST(integration_rewind_does_not_replay_earlier_entry_effects) {
    Graph graph;
    CHECK(LoadGraph(kIntegrationScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector events;
    CHECK(bus.Subscribe(CollectDiag, &events) == Status::Ok);

    RewindStore store;
    RewindRecorder recorder;
    Session session;
    InitSession(session, graph, bus);
    SeedAffinity(session, 0.0);
    CHECK(recorder.Attach(session, store) == Status::Ok);

    // 走两步：进入台词 → 推进到选项 → 选中左支线
    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    CHECK(result.node_id == "n_greet");
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::NeedChoice);
    CHECK(result.node_id == "n_pick");
    result = SubmitPlayerChoice(session, "e_pick_left");
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    CHECK(result.node_id == "n_left_line");

    // 两步走完：各节点的入口效果各生效一次
    CHECK(ReadVar(session.state, "greet_visits", -1.0) == 1.0);
    CHECK(ReadVar(session.state, "pick_visits", -1.0) == 1.0);
    CHECK(ReadVar(session.state, "line_visits", -1.0) == 1.0);
    CHECK(CountNodeEntered(events, "n_greet") == 1);

    // 回溯到第一步：回到选项节点，台词节点的入口效果不得重放
    StepResult rewind_result;
    CHECK(RewindToStep(session, store, 1, rewind_result) == Status::Ok);
    CHECK(rewind_result.kind == StepResult::Kind::NeedChoice);
    CHECK(rewind_result.node_id == "n_pick");
    CHECK(CurrentNodeId(session) == "n_pick");
    CHECK(ReadVar(session.state, "greet_visits", -1.0) == 1.0);
    CHECK(ReadVar(session.state, "pick_visits", -1.0) == 1.0);
    // 分支台词节点尚未进入，它的入口效果没有被提前应用
    CHECK(!HasVar(session.state, "line_visits"));
    // 台词节点没有再次进入，选项节点恰好进入两次
    CHECK(CountNodeEntered(events, "n_greet") == 1);
    CHECK(CountNodeEntered(events, "n_pick") == 2);
    // 历史被截断到目标步，并留下回溯诊断事件
    CHECK(session.state.history.size() == 1);
    CHECK(CountEvents(events, "rewind_applied") == 1);
}
