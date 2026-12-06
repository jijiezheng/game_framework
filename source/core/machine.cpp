// machine.cpp —— M4 确定性状态机与运行循环实现
#include "machine.h"

#include "guard.h"
#include "state.h"

#include <json.hpp>

#include <algorithm>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

// ordered_json 保留插入顺序，状态快照的键序稳定可复现
using json = nlohmann::ordered_json;

namespace {

// ===== 常量 =====

// 兜底链跳数硬上限：只用于防御超长异常剧本；正常长链由环检测提前截断
const int kMaxFallbackHops = 64;

// 兜底链异常原因
const char *kReasonFallbackCycle = "FALLBACK_CYCLE_DETECTED";
const char *kReasonFallbackHopLimit = "FALLBACK_HOP_LIMIT_EXCEEDED";

// 结构性失败的诊断原因
const char *kReasonGuardFailed = "GUARD_EVAL_FAILED";
const char *kReasonEffectFailed = "EFFECT_APPLY_FAILED";
const char *kReasonNodeNotFound = "NODE_NOT_FOUND";
const char *kReasonNodeKindMismatch = "NODE_KIND_MISMATCH";
const char *kReasonInvalidNodeKind = "INVALID_NODE_KIND";

// ===== 结果与标量构造 =====

// 构造错误结果：错误码随结果返回，并携带出错时的状态快照
StepResult MakeError(const Session &session, Status status) {
    StepResult result;
    result.kind = StepResult::Kind::Error;
    result.status = status;
    result.final_state = session.state;
    return result;
}

// 构造成功结果：状态码恒为 Ok
StepResult MakeResult(StepResult::Kind kind, const Session &session) {
    StepResult result;
    result.kind = kind;
    result.status = Status::Ok;
    result.final_state = session.state;
    return result;
}

// 构造字符串标量值
Value MakeString(const std::string &text) {
    return Value(Value::Type::String, false, 0.0, text);
}

// ===== 状态快照序列化 =====

// 标量值转 JSON 值
json ValueToJson(const Value &value) {
    switch (value.type) {
    case Value::Type::Null:
        return json();
    case Value::Type::Bool:
        return json(value.b);
    case Value::Type::Number:
        return json(value.num);
    case Value::Type::String:
        return json(value.str);
    }
    return json();
}

// 把状态序列化为确定性 JSON 文本，供诊断快照使用
std::string SerializeState(const State &state) {
    json doc = json::object();

    json flags = json::object();
    for (std::map<std::string, bool>::const_iterator it = state.flags.begin();
         it != state.flags.end(); ++it) {
        flags[it->first] = it->second;
    }
    doc["flags"] = flags;

    json variables = json::object();
    for (std::map<std::string, Value>::const_iterator it = state.variables.begin();
         it != state.variables.end(); ++it) {
        variables[it->first] = ValueToJson(it->second);
    }
    doc["variables"] = variables;

    json collections = json::object();
    for (std::map<std::string, std::set<std::string>>::const_iterator it = state.collections.begin();
         it != state.collections.end(); ++it) {
        json items = json::array();
        for (std::set<std::string>::const_iterator item = it->second.begin();
             item != it->second.end(); ++item) {
            items.push_back(*item);
        }
        collections[it->first] = items;
    }
    doc["collections"] = collections;

    json context = json::object();
    for (std::map<std::string, Value>::const_iterator it = state.context.begin();
         it != state.context.end(); ++it) {
        context[it->first] = ValueToJson(it->second);
    }
    doc["context"] = context;

    json history = json::array();
    for (size_t i = 0; i < state.history.size(); ++i) {
        json item = json::object();
        item["edge_id"] = state.history[i].edge_id;
        item["to_node_id"] = state.history[i].to_node_id;
        history.push_back(item);
    }
    doc["history"] = history;

    return doc.dump();
}

// ===== 诊断事件 =====

// 发出节点进入事件
void EmitNodeEntered(const Session &session, const Node &node) {
    if (session.diag == nullptr) {
        return;
    }
    std::map<std::string, Value> payload;
    payload["node_id"] = MakeString(node.id);
    payload["kind"] = MakeString(node.kind);
    session.diag->Emit("node_entered", payload);
}

// 发出转移事件
void EmitTransitionTaken(const Session &session, const Edge &edge) {
    if (session.diag == nullptr) {
        return;
    }
    std::map<std::string, Value> payload;
    payload["edge_id"] = MakeString(edge.id);
    payload["target_id"] = MakeString(edge.target_id);
    session.diag->Emit("transition_taken", payload);
}

// 发出兜底/熔断事件：含节点、原因与状态快照
// 结构性失败同样复用该事件类型，但不会进入兜底链
void EmitFailure(const Session &session, const std::string &node_id, const std::string &reason) {
    if (session.diag == nullptr) {
        return;
    }
    std::map<std::string, Value> payload;
    payload["node_id"] = MakeString(node_id);
    payload["reason"] = MakeString(reason);
    payload["state_snapshot"] = MakeString(SerializeState(session.state));
    session.diag->Emit("fallback_or_circuit_break", payload);
}

// 结构性失败：发出诊断事件并返回显式错误码；硬错误不进入兜底链，避免被兜底掩盖
StepResult MakeStructuralFailure(const Session &session, const std::string &node_id,
                                 const char *reason, Status status) {
    EmitFailure(session, node_id, reason);
    return MakeError(session, status);
}

// ===== 图查询 =====

// 查找节点；找不到返回空指针
const Node *FindNode(const Graph &graph, const std::string &node_id) {
    std::map<std::string, Node>::const_iterator it = graph.nodes.find(node_id);
    if (it == graph.nodes.end()) {
        return nullptr;
    }
    return &it->second;
}

// 查找边；找不到返回空指针
const Edge *FindEdge(const Graph &graph, const std::string &edge_id) {
    for (size_t i = 0; i < graph.edges.size(); ++i) {
        if (graph.edges[i].id == edge_id) {
            return &graph.edges[i];
        }
    }
    return nullptr;
}

// 读取会话当前节点：context 未记录时退回图的入口节点
std::string ReadCurrentNodeId(const Session &session) {
    std::map<std::string, Value>::const_iterator it =
        session.state.context.find("current_node_id");
    if (it != session.state.context.end() && it->second.type == Value::Type::String) {
        return it->second.str;
    }
    return session.graph->entry_node_id;
}

// 写入会话当前节点
void WriteCurrentNodeId(Session &session, const std::string &node_id) {
    session.state.context["current_node_id"] = MakeString(node_id);
}

// 读取已应用过 entry_effects 的节点 id；未记录时返回空串
std::string ReadEnteredNodeId(const Session &session) {
    std::map<std::string, Value>::const_iterator it =
        session.state.context.find("entered_node_id");
    if (it != session.state.context.end() && it->second.type == Value::Type::String) {
        return it->second.str;
    }
    return std::string();
}

// 记录已应用 entry_effects 的节点
void WriteEnteredNodeId(Session &session, const std::string &node_id) {
    session.state.context["entered_node_id"] = MakeString(node_id);
}

// 是否处于挂起态
bool IsSuspended(SuspendKind kind) {
    return kind == SuspendKind::NeedAdvance || kind == SuspendKind::NeedChoice;
}

// ===== 排序 =====

// 出边排序键：priority 降序、同 priority 按声明顺序升序（等价于 (-priority, decl_index) 升序）
bool EdgeLess(const Edge *a, const Edge *b) {
    if (a->priority != b->priority) {
        return a->priority > b->priority;
    }
    return a->decl_index < b->decl_index;
}

// 结局规则排序键：与出边同一套确定性规则
bool EndingLess(const EndingRule *a, const EndingRule *b) {
    if (a->priority != b->priority) {
        return a->priority > b->priority;
    }
    return a->decl_index < b->decl_index;
}

// ===== 条件与边收集 =====

// 收集指定模式的出边
std::vector<const Edge *> CollectEdgesByMode(const Graph &graph, const std::string &node_id,
                                             const std::string &mode) {
    std::vector<const Edge *> result;
    for (size_t i = 0; i < graph.edges.size(); ++i) {
        if (graph.edges[i].source_id == node_id && graph.edges[i].mode == mode) {
            result.push_back(&graph.edges[i]);
        }
    }
    return result;
}

// 收集 guard 为真的 auto 边，并按确定性顺序排序
// guard 求值失败属于结构性失败：发出诊断事件后原样上报错误码
Status CollectAutoEdges(const Session &session, const std::string &node_id,
                        std::vector<const Edge *> &out) {
    std::vector<const Edge *> candidates = CollectEdgesByMode(*session.graph, node_id, "auto");
    std::vector<const Edge *> usable;
    for (size_t i = 0; i < candidates.size(); ++i) {
        bool allowed = false;
        const Status status =
            EvaluateGuard(candidates[i]->guard, session.state, allowed, session.diag);
        if (status != Status::Ok) {
            EmitFailure(session, node_id, kReasonGuardFailed);
            return status;
        }
        if (allowed) {
            usable.push_back(candidates[i]);
        }
    }
    std::sort(usable.begin(), usable.end(), EdgeLess);
    out = usable;
    return Status::Ok;
}

// 收集可见选项：visibility_guard 决定可见性，guard 决定可选性
// 可见性过滤先于可选性判断：不可见的选项不会出现在视图里
Status CollectVisibleChoices(const Session &session, const std::string &node_id,
                              std::vector<ChoiceView> &views) {
    std::vector<const Edge *> choices = CollectEdgesByMode(*session.graph, node_id, "choice");
    std::sort(choices.begin(), choices.end(), EdgeLess);
    for (size_t i = 0; i < choices.size(); ++i) {
        bool visible = false;
        Status status =
            EvaluateGuard(choices[i]->visibility_guard, session.state, visible, session.diag);
        if (status != Status::Ok) {
            EmitFailure(session, node_id, kReasonGuardFailed);
            return status;
        }
        if (!visible) {
            continue;
        }
        bool selectable = false;
        status = EvaluateGuard(choices[i]->guard, session.state, selectable, session.diag);
        if (status != Status::Ok) {
            EmitFailure(session, node_id, kReasonGuardFailed);
            return status;
        }
        ChoiceView view;
        view.edge_id = choices[i]->id;
        view.label = choices[i]->label;
        view.locked_hint = choices[i]->locked_hint;
        view.selectable = selectable;
        views.push_back(view);
    }
    return Status::Ok;
}

// ===== 边消耗与节点进入 =====

// 消耗一条边：应用 effects、记录 history、更新当前节点并发出转移事件
// effects 应用失败属于结构性失败：发出诊断事件后原样上报错误码
Status ConsumeEdge(Session &session, const Edge &edge) {
    State next;
    const Status status = ApplyAll(session.state, edge.effects, next);
    if (status != Status::Ok) {
        EmitFailure(session, edge.source_id, kReasonEffectFailed);
        return status;
    }
    session.state = next;
    HistoryEntry entry;
    entry.edge_id = edge.id;
    entry.to_node_id = edge.target_id;
    session.state.history.push_back(entry);
    WriteCurrentNodeId(session, edge.target_id);
    EmitTransitionTaken(session, edge);
    return Status::Ok;
}

// ===== 结局结算 =====

// 按 (-priority, decl_index) 顺序匹配首个 guard 为真的结局规则
// guard 求值失败属于结构性失败：发出诊断事件后原样上报错误码
Status MatchEndingRule(Session &session, std::string &out) {
    std::vector<const EndingRule *> rules;
    for (size_t i = 0; i < session.graph->endings.size(); ++i) {
        rules.push_back(&session.graph->endings[i]);
    }
    std::sort(rules.begin(), rules.end(), EndingLess);
    for (size_t i = 0; i < rules.size(); ++i) {
        bool matched = false;
        const Status status =
            EvaluateGuard(rules[i]->guard, session.state, matched, session.diag);
        if (status != Status::Ok) {
            EmitFailure(session, ReadCurrentNodeId(session), kReasonGuardFailed);
            return status;
        }
        if (matched) {
            out = rules[i]->ending_id;
            return Status::Ok;
        }
    }
    out.clear();
    return Status::Ok;
}

// 结局结算：显式覆盖优先，其次节点 ending_id，最后匹配结局规则；都没有则为空串
StepResult FinishTerminal(Session &session, const std::string &ending_override_id) {
    const std::string node_id = ReadCurrentNodeId(session);
    std::string ending_id = ending_override_id;
    if (ending_id.empty()) {
        const Node *node = FindNode(*session.graph, node_id);
        if (node != nullptr) {
            ending_id = node->ending_id;
        }
    }
    if (ending_id.empty()) {
        const Status status = MatchEndingRule(session, ending_id);
        if (status != Status::Ok) {
            return MakeError(session, status);
        }
    }
    StepResult result = MakeResult(StepResult::Kind::Ended, session);
    result.node_id = node_id;
    result.ending_id = ending_id;
    return result;
}

// ===== 节点访问 =====

// 单次节点访问的结果类型
enum class VisitOutcome {
    Continue,   // 已消费边，继续处理下一个节点
    Suspended,  // 已挂起等待玩家
    Ended,      // 已结算结局
    Fallback,   // 需要触发兜底，原因见 reason
    Failed      // 结构性错误，错误码见结果
};

// 构造挂起结果：带上节点内容与可见选项
StepResult MakeSuspend(StepResult::Kind kind, const Session &session, const Node &node,
                       const std::vector<ChoiceView> &views) {
    StepResult result = MakeResult(kind, session);
    result.node_id = node.id;
    result.node_kind = node.kind;
    result.content_raw = node.content_raw;
    result.choices = views;
    return result;
}

// 展示节点决策：有可选项优先等玩家选择，否则等玩家推进；全锁或无出口时走兜底
VisitOutcome DecidePresentation(Session &session, const Node &node, StepResult &result,
                                std::string &reason) {
    std::vector<ChoiceView> views;
    Status status = CollectVisibleChoices(session, node.id, views);
    if (status != Status::Ok) {
        result = MakeError(session, status);
        return VisitOutcome::Failed;
    }
    bool has_selectable = false;
    for (size_t i = 0; i < views.size(); ++i) {
        if (views[i].selectable) {
            has_selectable = true;
        }
    }
    // 有可选项：严格交由玩家选择，即使同时存在可用 auto 边
    if (has_selectable) {
        result = MakeSuspend(StepResult::Kind::NeedChoice, session, node, views);
        return VisitOutcome::Suspended;
    }
    std::vector<const Edge *> auto_edges;
    status = CollectAutoEdges(session, node.id, auto_edges);
    if (status != Status::Ok) {
        result = MakeError(session, status);
        return VisitOutcome::Failed;
    }
    // 没有可选项但有可用 auto 边：仍需展示台词，挂起等玩家推进
    if (!auto_edges.empty()) {
        result = MakeSuspend(StepResult::Kind::NeedAdvance, session, node, views);
        return VisitOutcome::Suspended;
    }
    // 可见选项全锁且无 auto：软锁走兜底；完全没有出口则另行标记
    reason = views.empty() ? "NO_AVAILABLE_EXIT_ON_PRESENTATION" : "ALL_CHOICES_LOCKED";
    return VisitOutcome::Fallback;
}

// 静默节点（router/action）：连续自动流转，步数超限或无可用 auto 边时走兜底
VisitOutcome StepSilentNode(Session &session, const Node &node, StepResult &result,
                            std::string &reason) {
    session.silent_steps += 1;
    if (session.silent_steps > session.max_silent_steps) {
        reason = "MAX_SILENT_STEPS_EXCEEDED";
        return VisitOutcome::Fallback;
    }
    std::vector<const Edge *> auto_edges;
    const Status status = CollectAutoEdges(session, node.id, auto_edges);
    if (status != Status::Ok) {
        result = MakeError(session, status);
        return VisitOutcome::Failed;
    }
    if (auto_edges.empty()) {
        reason = "NO_AVAILABLE_AUTO_EDGE";
        return VisitOutcome::Fallback;
    }
    const Status consumed = ConsumeEdge(session, *auto_edges[0]);
    if (consumed != Status::Ok) {
        result = MakeError(session, consumed);
        return VisitOutcome::Failed;
    }
    return VisitOutcome::Continue;
}

// 访问当前节点：进入节点、应用 entry_effects、发出节点进入事件，再按类型分派
VisitOutcome VisitCurrentNode(Session &session, StepResult &result, std::string &reason) {
    const std::string node_id = ReadCurrentNodeId(session);
    const Node *node = FindNode(*session.graph, node_id);
    if (node == nullptr) {
        result = MakeStructuralFailure(session, node_id, kReasonNodeNotFound,
                                        Status::NodeNotFound);
        return VisitOutcome::Failed;
    }
    // 当前节点写入 context：表现层与存档都以此定位游标
    WriteCurrentNodeId(session, node->id);
    // entry_effects 每条进入路径只应用一次：结构性失败后重试不得重复应用（规格 §5.3-4）
    if (ReadEnteredNodeId(session) != node->id) {
        State next;
        const Status status = ApplyAll(session.state, node->entry_effects, next);
        if (status != Status::Ok) {
            result = MakeStructuralFailure(session, node->id, kReasonEffectFailed, status);
            return VisitOutcome::Failed;
        }
        session.state = next;
        WriteEnteredNodeId(session, node->id);
        // 游标属于机器：entry_effects 里的 set_context 不得改写它
        WriteCurrentNodeId(session, node->id);
        EmitNodeEntered(session, *node);
    }
    if (node->kind == "terminal") {
        result = FinishTerminal(session, node->ending_id);
        // 结局规则求值失败属于结构性失败：不得把会话标记成正常结算
        if (result.kind == StepResult::Kind::Error) {
            return VisitOutcome::Failed;
        }
        return VisitOutcome::Ended;
    }
    if (node->kind == "router" || node->kind == "action") {
        return StepSilentNode(session, *node, result, reason);
    }
    // timed 与 presentation 同属展示态：挂起等推进，不静默跨越
    if (node->kind == "presentation" || node->kind == "timed") {
        session.silent_steps = 0;
        return DecidePresentation(session, *node, result, reason);
    }
    result = MakeStructuralFailure(session, node->id, kReasonInvalidNodeKind,
                                    Status::InvalidGraph);
    return VisitOutcome::Failed;
}

// 挂起态下再次推进：不重复进入节点（entry_effects 不再应用），只复算挂起结果
VisitOutcome ResumeSuspended(Session &session, StepResult &result, std::string &reason) {
    const std::string node_id = ReadCurrentNodeId(session);
    const Node *node = FindNode(*session.graph, node_id);
    if (node == nullptr) {
        result = MakeStructuralFailure(session, node_id, kReasonNodeNotFound,
                                        Status::NodeNotFound);
        return VisitOutcome::Failed;
    }
    // 只有展示节点才可能挂起：节点类型不符说明会话状态被外部破坏
    if (node->kind != "presentation" && node->kind != "timed") {
        result = MakeStructuralFailure(session, node->id, kReasonNodeKindMismatch,
                                        Status::InvalidSessionState);
        return VisitOutcome::Failed;
    }
    return DecidePresentation(session, *node, result, reason);
}

// ===== 兜底 =====

// 选择兜底目标：优先节点本地兜底，其次图级兜底；都没有返回 false
bool PickFallbackTarget(const Session &session, const std::string &node_id, std::string &target) {
    const Node *node = FindNode(*session.graph, node_id);
    if (node != nullptr && !node->fallback_target_id.empty() &&
        FindNode(*session.graph, node->fallback_target_id) != nullptr) {
        target = node->fallback_target_id;
        return true;
    }
    const std::string &global_target = session.graph->global_fallback_target_id;
    if (!global_target.empty() && FindNode(*session.graph, global_target) != nullptr) {
        target = global_target;
        return true;
    }
    return false;
}

// 处理一次兜底：先发诊断事件再选定下一跳；返回 false 表示应以系统结局收尾
bool HandleFallback(Session &session, const std::string &reason, int &hops,
                    std::set<std::string> &visited) {
    const std::string node_id = ReadCurrentNodeId(session);
    EmitFailure(session, node_id, reason);
    hops += 1;
    // 同一节点第二次成为兜底起点即为环：立即熔断，不靠跳数空转
    if (visited.count(node_id) == 1) {
        EmitFailure(session, node_id, kReasonFallbackCycle);
        return false;
    }
    visited.insert(node_id);
    // 环检测之外的硬上限：防御超长但无环的异常剧本
    if (hops > kMaxFallbackHops) {
        EmitFailure(session, node_id, kReasonFallbackHopLimit);
        return false;
    }
    std::string target;
    if (!PickFallbackTarget(session, node_id, target)) {
        return false;
    }
    session.suspend_kind = SuspendKind::None;
    WriteCurrentNodeId(session, target);
    return true;
}

// ===== 运行循环 =====

// 推进节点、消费边、触发兜底，直到挂起或结算结局
// pending_reason 非空表示本轮先以该原因触发一次兜底
StepResult RunMachine(Session &session, const std::string &pending_reason) {
    std::string reason = pending_reason;
    int fallback_hops = 0;
    // 单次 RunMachine 内记录已作为兜底起点的节点，用于环检测
    std::set<std::string> fallback_visited;
    while (true) {
        if (!reason.empty()) {
            if (!HandleFallback(session, reason, fallback_hops, fallback_visited)) {
                // 兜底链断裂：以系统结局收尾，会话随即进入已结算状态
                session.suspend_kind = SuspendKind::Ended;
                return FinishTerminal(session, "system_dead_end");
            }
            reason.clear();
            continue;
        }
        StepResult result;
        std::string visit_reason;
        const VisitOutcome outcome =
            IsSuspended(session.suspend_kind)
                ? ResumeSuspended(session, result, visit_reason)
                : VisitCurrentNode(session, result, visit_reason);
        if (outcome == VisitOutcome::Suspended) {
            session.suspend_kind = result.kind == StepResult::Kind::NeedChoice
                                       ? SuspendKind::NeedChoice
                                       : SuspendKind::NeedAdvance;
            return result;
        }
        if (outcome == VisitOutcome::Ended) {
            session.suspend_kind = SuspendKind::Ended;
            return result;
        }
        if (outcome == VisitOutcome::Failed) {
            // 失败不改变挂起态：会话仍停在当前节点，调用方可重试或改选其它选项
            return result;
        }
        if (outcome == VisitOutcome::Fallback) {
            reason = visit_reason;
        }
    }
}

} // namespace

StepResult StepUntilSuspendOrEnd(Session &session) {
    if (session.graph == nullptr) {
        return MakeError(session, Status::InvalidGraph);
    }
    if (session.suspend_kind == SuspendKind::Ended) {
        // 会话已结算结局，不能再次推进
        return MakeError(session, Status::InvalidSessionState);
    }
    return RunMachine(session, std::string());
}

StepResult SubmitAdvance(Session &session) {
    if (session.graph == nullptr) {
        return MakeError(session, Status::InvalidGraph);
    }
    if (session.suspend_kind != SuspendKind::NeedAdvance) {
        return MakeError(session, Status::InvalidSessionState);
    }
    const std::string node_id = ReadCurrentNodeId(session);
    std::vector<const Edge *> auto_edges;
    const Status status = CollectAutoEdges(session, node_id, auto_edges);
    if (status != Status::Ok) {
        return MakeError(session, status);
    }
    if (auto_edges.empty()) {
        // 挂起期间没有可用 auto 边：走兜底而不是静默挂死
        return RunMachine(session, "NO_AVAILABLE_AUTO_EDGE_ON_ADVANCE");
    }
    // 边成功消费后才清挂起态：消费失败时会话必须仍停在原节点，允许重试
    const Status consumed = ConsumeEdge(session, *auto_edges[0]);
    if (consumed != Status::Ok) {
        return MakeError(session, consumed);
    }
    session.suspend_kind = SuspendKind::None;
    return RunMachine(session, std::string());
}

StepResult SubmitPlayerChoice(Session &session, const std::string &edge_id) {
    if (session.graph == nullptr) {
        return MakeError(session, Status::InvalidGraph);
    }
    if (session.suspend_kind != SuspendKind::NeedChoice) {
        return MakeError(session, Status::InvalidSessionState);
    }
    const Edge *edge = FindEdge(*session.graph, edge_id);
    if (edge == nullptr || edge->mode != "choice" ||
        edge->source_id != ReadCurrentNodeId(session)) {
        return MakeError(session, Status::InvalidSessionState);
    }
    bool selectable = false;
    const Status status = EvaluateGuard(edge->guard, session.state, selectable, session.diag);
    if (status != Status::Ok) {
        EmitFailure(session, edge->source_id, kReasonGuardFailed);
        return MakeError(session, status);
    }
    if (!selectable) {
        return MakeError(session, Status::InvalidSessionState);
    }
    // 边成功消费后才清挂起态：消费失败时会话必须仍停在原节点，允许改选
    const Status consumed = ConsumeEdge(session, *edge);
    if (consumed != Status::Ok) {
        return MakeError(session, consumed);
    }
    session.suspend_kind = SuspendKind::None;
    return RunMachine(session, std::string());
}
