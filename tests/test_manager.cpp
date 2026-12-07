// test_manager.cpp —— M6 存档、全局鉴赏与回溯管理器测试
#include "test_harness.h"
#include "core/diag.h"
#include "core/graph.h"
#include "core/manager.h"
#include "core/machine.h"

#include <json.hpp>

#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

// ===== 内存存档后端 =====

// 测试用 SaveBackend 实现：存档数据只存在于内存
class MemorySaveBackend : public SaveBackend {
  public:
    Status Load(const std::string &key, std::string &out) {
        std::map<std::string, std::string>::const_iterator it = data_.find(key);
        if (it == data_.end()) {
            return Status::NodeNotFound;
        }
        out = it->second;
        return Status::Ok;
    }

    Status Save(const std::string &key, const std::string &data) {
        data_[key] = data;
        return Status::Ok;
    }

    Status Exists(const std::string &key, bool &out) {
        out = data_.find(key) != data_.end();
        return Status::Ok;
    }

    bool HasKey(const std::string &key) const {
        return data_.find(key) != data_.end();
    }

  private:
    std::map<std::string, std::string> data_;
};

// 危险后端：存档确实存在，但 Load 报 NodeNotFound（模拟"读失败被当成缺失"）
// 用于验证全局存档不会被静默覆盖
class AmbiguousBackend : public SaveBackend {
  public:
    Status Load(const std::string &key, std::string &out) {
        (void)key;
        out.clear();
        return Status::NodeNotFound;
    }

    Status Save(const std::string &key, const std::string &data) {
        (void)key;
        (void)data;
        ++save_calls;
        return Status::Ok;
    }

    Status Exists(const std::string &key, bool &out) {
        (void)key;
        out = true;
        return Status::Ok;
    }

    int save_calls;

    AmbiguousBackend() : save_calls(0) {
    }
};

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

// 找出首个指定类型诊断事件的下标；不存在返回 -1
int FindEvent(const DiagCollector &collector, const std::string &type) {
    for (size_t i = 0; i < collector.types.size(); ++i) {
        if (collector.types[i] == type) {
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
        std::map<std::string, Value>::const_iterator it = collector.payloads[i].find("node_id");
        if (it != collector.payloads[i].end() && it->second.type == Value::Type::String &&
            it->second.str == node_id) {
            ++count;
        }
    }
    return count;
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

// 读取诊断负载中的数值字段；缺失或类型不符返回 fallback
double PayloadNumber(const DiagCollector &collector, int index, const std::string &key,
                     double fallback) {
    if (index < 0 || index >= static_cast<int>(collector.payloads.size())) {
        return fallback;
    }
    std::map<std::string, Value>::const_iterator it = collector.payloads[index].find(key);
    if (it == collector.payloads[index].end() || it->second.type != Value::Type::Number) {
        return fallback;
    }
    return it->second.num;
}

// ===== 状态读取与比较 =====

// 读取状态中的数值变量；缺失或类型不符返回 fallback
double ReadVar(const State &state, const std::string &key, double fallback) {
    std::map<std::string, Value>::const_iterator it = state.variables.find(key);
    if (it == state.variables.end() || it->second.type != Value::Type::Number) {
        return fallback;
    }
    return it->second.num;
}

// 读取会话当前所在节点
std::string CurrentNodeId(const Session &session) {
    std::map<std::string, Value>::const_iterator it = session.state.context.find("current_node_id");
    if (it == session.state.context.end()) {
        return std::string();
    }
    return it->second.str;
}

// 比较两个标量值是否完全一致（含类型）
bool SameValue(const Value &a, const Value &b) {
    if (a.type != b.type) {
        return false;
    }
    switch (a.type) {
    case Value::Type::Null:
        return true;
    case Value::Type::Bool:
        return a.b == b.b;
    case Value::Type::Number:
        return a.num == b.num;
    case Value::Type::String:
        return a.str == b.str;
    }
    return false;
}

// 比较两个标量字典
bool SameValues(const std::map<std::string, Value> &a, const std::map<std::string, Value> &b) {
    if (a.size() != b.size()) {
        return false;
    }
    std::map<std::string, Value>::const_iterator it = a.begin();
    std::map<std::string, Value>::const_iterator jt = b.begin();
    for (; it != a.end(); ++it, ++jt) {
        if (it->first != jt->first || !SameValue(it->second, jt->second)) {
            return false;
        }
    }
    return true;
}

// 比较两个集合字典
bool SameCollections(const std::map<std::string, std::set<std::string>> &a,
                     const std::map<std::string, std::set<std::string>> &b) {
    if (a.size() != b.size()) {
        return false;
    }
    std::map<std::string, std::set<std::string>>::const_iterator it = a.begin();
    std::map<std::string, std::set<std::string>>::const_iterator jt = b.begin();
    for (; it != a.end(); ++it, ++jt) {
        if (it->first != jt->first || it->second != jt->second) {
            return false;
        }
    }
    return true;
}

// 比较两段历史轨迹
bool SameHistory(const std::vector<HistoryEntry> &a, const std::vector<HistoryEntry> &b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].edge_id != b[i].edge_id || a[i].to_node_id != b[i].to_node_id) {
            return false;
        }
    }
    return true;
}

// 比较两个状态的五个字段
bool SameState(const State &a, const State &b) {
    if (a.flags != b.flags) {
        return false;
    }
    if (!SameValues(a.variables, b.variables)) {
        return false;
    }
    if (!SameCollections(a.collections, b.collections)) {
        return false;
    }
    if (!SameValues(a.context, b.context)) {
        return false;
    }
    return SameHistory(a.history, b.history);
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

// 给会话塞入标记状态：用于验证加载失败时会话确实未被改写
void MarkSessionState(Session &session) {
    session.state.flags["keep_flag"] = true;
    session.state.variables["keep_var"] =
        Value(Value::Type::Number, false, 42.0, std::string());
    session.state.context["keep_marker"] = Value(Value::Type::String, false, 0.0, "keep");
}

// 读取状态中的标记；缺失视为 false
bool ReadFlag(const State &state, const std::string &key) {
    std::map<std::string, bool>::const_iterator it = state.flags.find(key);
    return it != state.flags.end() && it->second;
}

// 变量是否存在且为指定类型
bool HasVarOfType(const State &state, const std::string &key, Value::Type type) {
    std::map<std::string, Value>::const_iterator it = state.variables.find(key);
    return it != state.variables.end() && it->second.type == type;
}

// ===== 存档文本工具 =====

// 读出后端里的存档文本
std::string ReadStoredText(MemorySaveBackend &backend, const std::string &key) {
    std::string text;
    backend.Load(key, text);
    return text;
}

// 解析存档文本：解析失败时返回 discarded 值
nlohmann::ordered_json ParseJsonText(const std::string &text) {
    return nlohmann::ordered_json::parse(text, nullptr, false);
}

// 存档文本转回字符串
std::string DumpJsonText(const nlohmann::ordered_json &doc) {
    return doc.dump(-1, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

// ===== 剧本夹具 =====

// 三句台词串成一条线：entry_effects 累加 entry_count，边 effects 写 score 并放入集合
const char *kRewindScript = R"json({
  "version": "3.1",
  "entry_node_id": "n1",
  "nodes": [
    { "id": "n1", "kind": "presentation", "content": { "text": "第一句" },
      "entry_effects": [
        { "op": "add_var", "key": "entry_count", "value": 1 },
        { "op": "set_flag", "key": "seen_first", "value": true }
      ] },
    { "id": "n2", "kind": "presentation", "content": { "text": "第二句" },
      "entry_effects": [ { "op": "add_var", "key": "entry_count", "value": 1 } ] },
    { "id": "n3", "kind": "presentation", "content": { "text": "第三句" } },
    { "id": "n_end", "kind": "terminal", "ending_id": "end_demo" }
  ],
  "edges": [
    { "id": "e1", "source_id": "n1", "target_id": "n2", "mode": "auto",
      "effects": [
        { "op": "set_var", "key": "score", "value": 10 },
        { "op": "add_item", "key": "bag", "value": "key" }
      ] },
    { "id": "e2", "source_id": "n2", "target_id": "n3", "mode": "auto",
      "effects": [ { "op": "set_var", "key": "score", "value": 20 } ] },
    { "id": "e3", "source_id": "n3", "target_id": "n_end", "mode": "auto" }
  ]
})json";

// 起点一个选项，通向两个不同结局：用于跨线全局数据合并
const char *kTwoRouteScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_start",
  "nodes": [
    { "id": "n_start", "kind": "presentation", "content": { "text": "起点" } },
    { "id": "n_end_a", "kind": "terminal", "ending_id": "end_a" },
    { "id": "n_end_b", "kind": "terminal", "ending_id": "end_b" }
  ],
  "edges": [
    { "id": "e_a", "source_id": "n_start", "target_id": "n_end_a",
      "mode": "choice", "label": "走甲线" },
    { "id": "e_b", "source_id": "n_start", "target_id": "n_end_b",
      "mode": "choice", "label": "走乙线" }
  ]
})json";

// 线路结果：结局 id 与本次线路进入过的节点
struct RouteOutcome {
    std::string ending_id;
    std::set<std::string> read_nodes;
};

// 走完一条线路：进入起点后选择指定选项，并记录进入过的节点
RouteOutcome PlayRoute(const Graph &graph, const std::string &edge_id) {
    DiagnosticBus bus;
    ReadNodeCollector reader;
    CHECK(reader.Attach(bus) == Status::Ok);
    Session session;
    InitSession(session, graph, bus);

    RouteOutcome outcome;
    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedChoice);
    result = SubmitPlayerChoice(session, edge_id);
    CHECK(result.kind == StepResult::Kind::Ended);
    outcome.ending_id = result.ending_id;
    outcome.read_nodes = reader.ReadNodes();
    return outcome;
}

} // namespace

// 槽位存档往返：保存后由另一个会话加载，状态逐字段一致
TEST(manager_slot_save_roundtrip) {
    Graph graph;
    CHECK(LoadGraph(kRewindScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);

    // 玩到第三句：状态里已有标记、变量、集合与两条历史
    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    CHECK(CurrentNodeId(session) == "n3");
    CHECK(ReadVar(session.state, "score", -1.0) == 20.0);

    MemorySaveBackend backend;
    CHECK(CommitSlotSave(backend, 1, session) == Status::Ok);
    CHECK(backend.HasKey("slot_1"));

    // 另一个会话加载同一槽位：状态与游标必须完全一致
    Session loaded;
    InitSession(loaded, graph, bus);
    CHECK(LoadSlotSave(backend, 1, loaded) == Status::Ok);
    CHECK(SameState(session.state, loaded.state));
    CHECK(loaded.silent_steps == session.silent_steps);
    CHECK(loaded.suspend_kind == session.suspend_kind);
    CHECK(CurrentNodeId(loaded) == "n3");

    // 加载后的会话能继续推进，说明恢复的挂起态有效
    result = SubmitAdvance(loaded);
    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.ending_id == "end_demo");
}

// 保存时间元数据：core 只透传字符串，加载仍按旧契约忽略未知字段
TEST(manager_slot_save_timestamp_roundtrip) {
    Graph graph;
    CHECK(LoadGraph(kRewindScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    Session session;
    InitSession(session, graph, bus);
    StepUntilSuspendOrEnd(session);

    MemorySaveBackend backend;
    const std::string stamp("2026-12-08 00:13");
    CHECK(CommitSlotSave(backend, 0, session, stamp) == Status::Ok);

    std::string out_stamp;
    CHECK(SlotSaveTimestamp(backend, 0, out_stamp) == Status::Ok);
    CHECK(out_stamp == stamp);

    // 旧存档（无时间参数）仍可写入与加载，时间串为空
    CHECK(CommitSlotSave(backend, 1, session) == Status::Ok);
    CHECK(SlotSaveTimestamp(backend, 1, out_stamp) == Status::Ok);
    CHECK(out_stamp.empty());
    Session loaded;
    InitSession(loaded, graph, bus);
    CHECK(LoadSlotSave(backend, 1, loaded) == Status::Ok);
    CHECK(SameState(session.state, loaded.state));

    // 空槽与损坏存档的错误路径
    CHECK(SlotSaveTimestamp(backend, 2, out_stamp) == Status::NodeNotFound);
    CHECK(out_stamp.empty());
    backend.Save("slot_2", "{not json");
    CHECK(SlotSaveTimestamp(backend, 2, out_stamp) == Status::InvalidSessionState);
    CHECK(out_stamp.empty());
    CHECK(SlotSaveTimestamp(backend, -1, out_stamp) == Status::InvalidStateRef);
}

// 空槽位加载：必须给出显式错误码而不是静默返回空状态
TEST(manager_load_empty_slot_returns_error) {
    Graph graph;
    CHECK(LoadGraph(kRewindScript, graph) == Status::Ok);

    DiagnosticBus bus;
    Session session;
    InitSession(session, graph, bus);

    MemorySaveBackend backend;
    CHECK(LoadSlotSave(backend, 3, session) == Status::NodeNotFound);
}

// 回溯恢复快照：游标与变量回到目标 step 的状态
TEST(manager_rewind_restores_snapshot) {
    Graph graph;
    CHECK(LoadGraph(kRewindScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    RewindStore store;
    RewindRecorder recorder;
    Session session;
    InitSession(session, graph, bus);
    CHECK(recorder.Attach(session, store) == Status::Ok);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    CHECK(CurrentNodeId(session) == "n3");
    CHECK(ReadVar(session.state, "score", -1.0) == 20.0);
    // 每次转移采集一个快照
    CHECK(store.snapshots.size() == 2);

    // 回溯到第一步：游标与边 effects 的结果都回到目标 step
    StepResult rewind_result;
    CHECK(RewindToStep(session, store, 1, rewind_result) == Status::Ok);
    CHECK(rewind_result.kind == StepResult::Kind::NeedAdvance);
    CHECK(rewind_result.node_id == "n2");
    CHECK(CurrentNodeId(session) == "n2");
    CHECK(ReadVar(session.state, "score", -1.0) == 10.0);
    // 历史被截断到目标步
    CHECK(session.state.history.size() == 1);
    CHECK(session.suspend_kind == SuspendKind::NeedAdvance);
}

// 回溯不重放更早节点的 entry_effects：变量计数只允许目标节点自己再算一次
TEST(manager_rewind_does_not_replay_earlier_entry_effects) {
    Graph graph;
    CHECK(LoadGraph(kRewindScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    RewindStore store;
    RewindRecorder recorder;
    Session session;
    InitSession(session, graph, bus);
    CHECK(recorder.Attach(session, store) == Status::Ok);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    // n1 与 n2 各应用一次 entry_effects
    CHECK(ReadVar(session.state, "entry_count", -1.0) == 2.0);
    CHECK(CountNodeEntered(collector, "n1") == 1);

    // 回溯到第一步：n1 不得再进入，n2 恰好再进入一次
    CHECK(RewindToStep(session, store, 1) == Status::Ok);
    CHECK(CountNodeEntered(collector, "n1") == 1);
    CHECK(CountNodeEntered(collector, "n2") == 2);
    CHECK(ReadVar(session.state, "entry_count", -1.0) == 2.0);
}

// 回溯到不存在的 step：返回显式错误码且不改动会话
TEST(manager_rewind_target_not_found_returns_error) {
    Graph graph;
    CHECK(LoadGraph(kRewindScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    RewindStore store;
    RewindRecorder recorder;
    Session session;
    InitSession(session, graph, bus);
    CHECK(recorder.Attach(session, store) == Status::Ok);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);

    // 不存在的 step
    CHECK(RewindToStep(session, store, 99) == Status::RewindTargetNotFound);
    // 会话不得被半途改动
    CHECK(CurrentNodeId(session) == "n2");
    CHECK(ReadVar(session.state, "score", -1.0) == 10.0);
    CHECK(session.state.history.size() == 1);
}

// 历史截断后：目标之后的 step 不可再回溯，旧时间线的快照必须被丢弃
TEST(manager_unknown_rewind_step_after_truncate_returns_error) {
    Graph graph;
    CHECK(LoadGraph(kRewindScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    RewindStore store;
    RewindRecorder recorder;
    Session session;
    InitSession(session, graph, bus);
    CHECK(recorder.Attach(session, store) == Status::Ok);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    CHECK(store.snapshots.size() == 2);

    // 回溯到第一步：历史被截断
    CHECK(RewindToStep(session, store, 1) == Status::Ok);
    CHECK(session.state.history.size() == 1);

    // 被截断掉的 step 不可再回溯
    CHECK(RewindToStep(session, store, 2) == Status::RewindTargetNotFound);
    CHECK(RewindToStep(session, store, 3) == Status::RewindTargetNotFound);

    // 继续推进：旧时间线的快照必须被丢弃，只留下新时间线的快照
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    CHECK(store.snapshots.count(2) == 1);
    CHECK(store.snapshots.count(3) == 0);
}

// 跨线合并：两条不同线的结局、CG 与已读节点合并后全部保留
TEST(manager_global_merge_keeps_cross_route_data) {
    Graph graph;
    CHECK(LoadGraph(kTwoRouteScript, graph) == Status::Ok);

    MemorySaveBackend backend;

    // 线一：走甲线
    const RouteOutcome route_a = PlayRoute(graph, "e_a");
    CHECK(route_a.ending_id == "end_a");
    CHECK(route_a.read_nodes.count("n_start") == 1);
    CHECK(route_a.read_nodes.count("n_end_a") == 1);

    std::set<std::string> cgs_a;
    cgs_a.insert("cg_a");
    GlobalState global_a;
    CHECK(CommitEndingToGlobal(backend, global_a, route_a.ending_id, cgs_a,
                               route_a.read_nodes) == Status::Ok);
    CHECK(global_a.unlocked_endings.count("end_a") == 1);
    CHECK(global_a.seen_cgs.count("cg_a") == 1);
    CHECK(global_a.read_nodes.count("n_start") == 1);
    CHECK(global_a.read_nodes.count("n_end_a") == 1);

    // 线二：全局状态是全新的，合并后线一的数据不得丢失
    const RouteOutcome route_b = PlayRoute(graph, "e_b");
    CHECK(route_b.ending_id == "end_b");
    CHECK(route_b.read_nodes.count("n_end_b") == 1);

    std::set<std::string> cgs_b;
    cgs_b.insert("cg_b");
    GlobalState global_b;
    CHECK(CommitEndingToGlobal(backend, global_b, route_b.ending_id, cgs_b,
                               route_b.read_nodes) == Status::Ok);
    // 两条线的数据全部保留
    CHECK(global_b.unlocked_endings.count("end_a") == 1);
    CHECK(global_b.unlocked_endings.count("end_b") == 1);
    CHECK(global_b.seen_cgs.count("cg_a") == 1);
    CHECK(global_b.seen_cgs.count("cg_b") == 1);
    CHECK(global_b.read_nodes.count("n_start") == 1);
    CHECK(global_b.read_nodes.count("n_end_a") == 1);
    CHECK(global_b.read_nodes.count("n_end_b") == 1);

    // 持久化内容同样包含两条线的数据
    GlobalState persisted;
    CHECK(LoadGlobalState(backend, persisted) == Status::Ok);
    CHECK(persisted.unlocked_endings.size() == 2);
    CHECK(persisted.seen_cgs.size() == 2);
    CHECK(persisted.read_nodes.size() == 3);
}

// 回溯必须发出诊断事件，负载带目标步号与恢复后的节点
TEST(manager_rewind_emits_diagnostic) {
    Graph graph;
    CHECK(LoadGraph(kRewindScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    RewindStore store;
    RewindRecorder recorder;
    Session session;
    InitSession(session, graph, bus);
    CHECK(recorder.Attach(session, store) == Status::Ok);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);

    CHECK(RewindToStep(session, store, 1) == Status::Ok);

    const int index = FindEvent(collector, "rewind_applied");
    CHECK(index >= 0);
    CHECK(PayloadNumber(collector, index, "target_step_index", -1.0) == 1.0);
    CHECK(PayloadString(collector, index, "restored_node_id") == "n2");
}

// 回溯到终点前一步：目标节点是 terminal，应当直接结算结局
TEST(manager_rewind_to_terminal_step_ends_with_ending_id) {
    Graph graph;
    CHECK(LoadGraph(kRewindScript, graph) == Status::Ok);

    DiagnosticBus bus;
    DiagCollector collector;
    CHECK(bus.Subscribe(CollectDiag, &collector) == Status::Ok);

    RewindStore store;
    RewindRecorder recorder;
    Session session;
    InitSession(session, graph, bus);
    CHECK(recorder.Attach(session, store) == Status::Ok);

    StepResult result = StepUntilSuspendOrEnd(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::NeedAdvance);
    result = SubmitAdvance(session);
    CHECK(result.kind == StepResult::Kind::Ended);
    CHECK(result.ending_id == "end_demo");
    // 第三步的快照记录在进入终点之前
    CHECK(store.snapshots.count(3) == 1);

    // 回溯到终点前一步：目标节点是 terminal，直接结算结局
    StepResult rewind_result;
    CHECK(RewindToStep(session, store, 3, rewind_result) == Status::Ok);
    CHECK(rewind_result.kind == StepResult::Kind::Ended);
    CHECK(rewind_result.ending_id == "end_demo");
    CHECK(rewind_result.node_id == "n_end");
}

// 存档文本不是 JSON：必须报错，且不得改写会话
TEST(manager_load_corrupt_non_json_slot_returns_error) {
    Graph graph;
    CHECK(LoadGraph(kRewindScript, graph) == Status::Ok);

    DiagnosticBus bus;
    Session session;
    InitSession(session, graph, bus);
    MarkSessionState(session);
    const State before = session.state;

    MemorySaveBackend backend;
    backend.Save("slot_1", "this is not a save file at all");

    CHECK(LoadSlotSave(backend, 1, session) == Status::InvalidSessionState);
    // 会话不得被改写
    CHECK(SameState(session.state, before));
    CHECK(ReadFlag(session.state, "keep_flag") == true);
}

// 存档格式标记不符或缺 state 字段：必须报错，且不得改写会话
TEST(manager_load_corrupt_format_or_state_returns_error) {
    Graph graph;
    CHECK(LoadGraph(kRewindScript, graph) == Status::Ok);

    DiagnosticBus bus;
    Session session;
    InitSession(session, graph, bus);
    MarkSessionState(session);
    const State before = session.state;

    MemorySaveBackend backend;
    CHECK(CommitSlotSave(backend, 1, session) == Status::Ok);

    // 格式标记不符
    nlohmann::ordered_json doc = ParseJsonText(ReadStoredText(backend, "slot_1"));
    doc["format"] = "not-a-valid-format";
    backend.Save("slot_1", DumpJsonText(doc));
    CHECK(LoadSlotSave(backend, 1, session) == Status::InvalidSessionState);
    CHECK(SameState(session.state, before));

    // 缺 state 字段
    CHECK(CommitSlotSave(backend, 1, session) == Status::Ok);
    doc = ParseJsonText(ReadStoredText(backend, "slot_1"));
    doc.erase("state");
    backend.Save("slot_1", DumpJsonText(doc));
    CHECK(LoadSlotSave(backend, 1, session) == Status::InvalidSessionState);
    CHECK(SameState(session.state, before));
}

// 变量或 context 里出现对象、数组等非标量形状：必须报错，且不得改写会话
TEST(manager_load_corrupt_variable_shape_returns_error) {
    Graph graph;
    CHECK(LoadGraph(kRewindScript, graph) == Status::Ok);

    DiagnosticBus bus;
    Session session;
    InitSession(session, graph, bus);
    MarkSessionState(session);
    const State before = session.state;

    MemorySaveBackend backend;
    CHECK(CommitSlotSave(backend, 1, session) == Status::Ok);

    // 变量是对象
    nlohmann::ordered_json doc = ParseJsonText(ReadStoredText(backend, "slot_1"));
    doc["state"]["variables"]["broken"] = nlohmann::ordered_json::object();
    backend.Save("slot_1", DumpJsonText(doc));
    CHECK(LoadSlotSave(backend, 1, session) == Status::InvalidSessionState);
    CHECK(SameState(session.state, before));

    // 变量是数组
    CHECK(CommitSlotSave(backend, 1, session) == Status::Ok);
    doc = ParseJsonText(ReadStoredText(backend, "slot_1"));
    doc["state"]["variables"]["broken"] = nlohmann::ordered_json::array();
    backend.Save("slot_1", DumpJsonText(doc));
    CHECK(LoadSlotSave(backend, 1, session) == Status::InvalidSessionState);
    CHECK(SameState(session.state, before));

    // context 里是对象
    CHECK(CommitSlotSave(backend, 1, session) == Status::Ok);
    doc = ParseJsonText(ReadStoredText(backend, "slot_1"));
    doc["state"]["context"]["broken"] = nlohmann::ordered_json::object();
    backend.Save("slot_1", DumpJsonText(doc));
    CHECK(LoadSlotSave(backend, 1, session) == Status::InvalidSessionState);
    CHECK(SameState(session.state, before));
}

// 变量为 null 是合法标量：加载必须成功，且还原成 Null 类型
TEST(manager_load_null_variable_is_valid) {
    Graph graph;
    CHECK(LoadGraph(kRewindScript, graph) == Status::Ok);

    DiagnosticBus bus;
    Session session;
    InitSession(session, graph, bus);

    MemorySaveBackend backend;
    CHECK(CommitSlotSave(backend, 1, session) == Status::Ok);
    nlohmann::ordered_json doc = ParseJsonText(ReadStoredText(backend, "slot_1"));
    doc["state"]["variables"]["empty_var"] = nullptr;
    backend.Save("slot_1", DumpJsonText(doc));

    CHECK(LoadSlotSave(backend, 1, session) == Status::Ok);
    // null 是合法值：被还原成 Null 类型标量，而不是报错
    CHECK(HasVarOfType(session.state, "empty_var", Value::Type::Null));
}

// 快照步号与状态历史长度不符：必须报错，且不得改写快照仓库
TEST(manager_record_checkpoint_rejects_mismatched_step_index) {
    RewindStore store;
    State state;
    HistoryEntry entry;
    entry.edge_id = "e1";
    entry.to_node_id = "n2";
    state.history.push_back(entry);

    // 步号等于已消费边数：合法
    CHECK(RecordCheckpoint(store, 1, state) == Status::Ok);
    CHECK(store.snapshots.size() == 1);
    CHECK(store.snapshots.count(1) == 1);

    // 步号偏大：必须报错，仓库不得被改写
    CHECK(RecordCheckpoint(store, 5, state) == Status::InvalidSessionState);
    CHECK(store.snapshots.size() == 1);
    CHECK(store.snapshots.count(1) == 1);
    CHECK(store.snapshots.count(5) == 0);

    // 步号偏小：同样必须报错
    CHECK(RecordCheckpoint(store, 0, state) == Status::InvalidSessionState);
    CHECK(store.snapshots.size() == 1);
    CHECK(store.snapshots.count(0) == 0);
}

// 存档游标指向图中不存在的节点：加载必须报错，且不得改写会话
TEST(manager_load_slot_with_unknown_cursor_node_returns_error) {
    Graph graph;
    CHECK(LoadGraph(kRewindScript, graph) == Status::Ok);

    DiagnosticBus bus;
    Session session;
    InitSession(session, graph, bus);
    MarkSessionState(session);
    const State before = session.state;

    MemorySaveBackend backend;
    CHECK(CommitSlotSave(backend, 1, session) == Status::Ok);
    nlohmann::ordered_json doc = ParseJsonText(ReadStoredText(backend, "slot_1"));
    doc["state"]["context"]["current_node_id"] = "n_not_in_graph";
    backend.Save("slot_1", DumpJsonText(doc));

    CHECK(LoadSlotSave(backend, 1, session) == Status::NodeNotFound);
    // 会话不得被改写
    CHECK(SameState(session.state, before));
    CHECK(ReadFlag(session.state, "keep_flag") == true);
}

// 全局存档"存在但读不出来"时必须以错误上报，且绝不覆盖写入
TEST(manager_global_read_failure_does_not_overwrite) {
    AmbiguousBackend backend;
    GlobalState global;
    std::set<std::string> cgs;
    cgs.insert("cg_1");
    std::set<std::string> nodes;
    nodes.insert("n_a");

    const Status status = CommitEndingToGlobal(backend, global, "end_a", cgs, nodes);
    // 存在却读失败属于真错误，不得当作"无旧档"继续写
    CHECK(status != Status::Ok);
    CHECK(backend.save_calls == 0);
}

// 记录器 Detach 后必须停止采集，且总线订阅数归零
TEST(manager_recorder_detach_stops_recording) {
    Graph graph;
    CHECK(LoadGraph(kRewindScript, graph) == Status::Ok);
    DiagnosticBus bus;
    Session session;
    InitSession(session, graph, bus);

    RewindStore store;
    RewindRecorder recorder;
    CHECK(recorder.Attach(session, store) == Status::Ok);
    CHECK(bus.ListenerCount() == 1);
    CHECK(recorder.Detach() == Status::Ok);
    CHECK(bus.ListenerCount() == 0);

    CHECK(StepUntilSuspendOrEnd(session).kind == StepResult::Kind::NeedAdvance);
    CHECK(SubmitAdvance(session).kind == StepResult::Kind::NeedAdvance);
    // 已解除绑定：这次转移不得产生任何快照
    CHECK(store.snapshots.empty());
}
