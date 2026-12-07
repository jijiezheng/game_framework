// manager.cpp —— M6 存档、全局鉴赏与回溯管理器实现
#include "manager.h"

#include "machine.h"

#include <json.hpp>

#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

// ordered_json 保留插入顺序，存档文本的键序稳定可复现
using json = nlohmann::ordered_json;

namespace {

// ===== 常量 =====

// 存档文本的格式标记：标记不符时拒绝加载，避免把别的数据当成存档
const char *kFormatTag = "galgame.manager.v1";

// 槽位存档键前缀与全局存档键
const char *kSlotKeyPrefix = "slot_";
const char *kGlobalKey = "global";

// ===== JSON 字段读取 =====

// 查找成员；缺失或不是对象时返回空指针
const json *FindMember(const json &obj, const char *key) {
    if (!obj.is_object()) {
        return nullptr;
    }
    json::const_iterator it = obj.find(key);
    if (it == obj.end()) {
        return nullptr;
    }
    return &(*it);
}

// ===== 标量序列化 =====

// 标量值转 JSON：按 Value 的实际类型写出，往返后类型保持一致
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

// JSON 值转标量：只接受 bool/number/string/null 四种标量形状
// null 是合法标量；对象、数组等其它形状属于损坏存档，返回 Status::InvalidSessionState
Status JsonToValue(const json &node, Value &out) {
    if (node.is_null()) {
        out = Value(Value::Type::Null, false, 0.0, std::string());
        return Status::Ok;
    }
    if (node.is_boolean()) {
        out = Value(Value::Type::Bool, node.get<bool>(), 0.0, std::string());
        return Status::Ok;
    }
    if (node.is_number()) {
        out = Value(Value::Type::Number, false, node.get<double>(), std::string());
        return Status::Ok;
    }
    if (node.is_string()) {
        out = Value(Value::Type::String, false, 0.0, node.get<std::string>());
        return Status::Ok;
    }
    return Status::InvalidSessionState;
}

// ===== 状态序列化 =====

// 标记字典转 JSON
json FlagsToJson(const std::map<std::string, bool> &flags) {
    json obj = json::object();
    for (std::map<std::string, bool>::const_iterator it = flags.begin(); it != flags.end(); ++it) {
        obj[it->first] = it->second;
    }
    return obj;
}

// 标量字典转 JSON
json ValuesToJson(const std::map<std::string, Value> &values) {
    json obj = json::object();
    for (std::map<std::string, Value>::const_iterator it = values.begin(); it != values.end(); ++it) {
        obj[it->first] = ValueToJson(it->second);
    }
    return obj;
}

// 集合字典转 JSON：集合内元素按字典序输出，保证文本稳定
json CollectionsToJson(const std::map<std::string, std::set<std::string>> &collections) {
    json obj = json::object();
    for (std::map<std::string, std::set<std::string>>::const_iterator it = collections.begin();
         it != collections.end(); ++it) {
        json items = json::array();
        for (std::set<std::string>::const_iterator item = it->second.begin();
             item != it->second.end(); ++item) {
            items.push_back(*item);
        }
        obj[it->first] = items;
    }
    return obj;
}

// 历史轨迹转 JSON
json HistoryToJson(const std::vector<HistoryEntry> &history) {
    json arr = json::array();
    for (size_t i = 0; i < history.size(); ++i) {
        json item = json::object();
        item["edge_id"] = history[i].edge_id;
        item["to_node_id"] = history[i].to_node_id;
        arr.push_back(item);
    }
    return arr;
}

// 状态转 JSON：五个字段全部写出
json StateToJson(const State &state) {
    json doc = json::object();
    doc["flags"] = FlagsToJson(state.flags);
    doc["variables"] = ValuesToJson(state.variables);
    doc["collections"] = CollectionsToJson(state.collections);
    doc["context"] = ValuesToJson(state.context);
    doc["history"] = HistoryToJson(state.history);
    return doc;
}

// ===== 状态还原 =====

// 标记字典还原：元素必须是布尔值
Status FlagsFromJson(const json &doc, std::map<std::string, bool> &out) {
    if (!doc.is_object()) {
        return Status::InvalidSessionState;
    }
    out.clear();
    for (json::const_iterator it = doc.begin(); it != doc.end(); ++it) {
        if (!it.value().is_boolean()) {
            return Status::InvalidSessionState;
        }
        out[it.key()] = it.value().get<bool>();
    }
    return Status::Ok;
}

// 标量字典还原：每个值必须是 bool/number/string/null 标量，形状非法一律报错
// 失败时 out 保持不变
Status ValuesFromJson(const json &doc, std::map<std::string, Value> &out) {
    if (!doc.is_object()) {
        return Status::InvalidSessionState;
    }
    std::map<std::string, Value> next;
    for (json::const_iterator it = doc.begin(); it != doc.end(); ++it) {
        Value value;
        const Status status = JsonToValue(it.value(), value);
        if (status != Status::Ok) {
            return status;
        }
        next[it.key()] = value;
    }
    out = next;
    return Status::Ok;
}

// 集合字典还原：元素必须是字符串
Status CollectionsFromJson(const json &doc, std::map<std::string, std::set<std::string>> &out) {
    if (!doc.is_object()) {
        return Status::InvalidSessionState;
    }
    out.clear();
    for (json::const_iterator it = doc.begin(); it != doc.end(); ++it) {
        if (!it.value().is_array()) {
            return Status::InvalidSessionState;
        }
        std::set<std::string> items;
        for (json::const_iterator e = it.value().begin(); e != it.value().end(); ++e) {
            if (!e->is_string()) {
                return Status::InvalidSessionState;
            }
            items.insert(e->get<std::string>());
        }
        out[it.key()] = items;
    }
    return Status::Ok;
}

// 历史轨迹还原：每项必须有 edge_id 与 to_node_id 两个字符串
Status HistoryFromJson(const json &doc, std::vector<HistoryEntry> &out) {
    if (!doc.is_array()) {
        return Status::InvalidSessionState;
    }
    out.clear();
    for (json::const_iterator it = doc.begin(); it != doc.end(); ++it) {
        const json *edge_id = FindMember(*it, "edge_id");
        const json *to_node_id = FindMember(*it, "to_node_id");
        if (edge_id == nullptr || to_node_id == nullptr || !edge_id->is_string() ||
            !to_node_id->is_string()) {
            return Status::InvalidSessionState;
        }
        HistoryEntry entry;
        entry.edge_id = edge_id->get<std::string>();
        entry.to_node_id = to_node_id->get<std::string>();
        out.push_back(entry);
    }
    return Status::Ok;
}

// 状态还原：五个字段逐个校验，任何一项形状不符都返回错误码
Status StateFromJson(const json &doc, State &out) {
    const json *flags = FindMember(doc, "flags");
    const json *variables = FindMember(doc, "variables");
    const json *collections = FindMember(doc, "collections");
    const json *context = FindMember(doc, "context");
    const json *history = FindMember(doc, "history");
    if (flags == nullptr || variables == nullptr || collections == nullptr || context == nullptr ||
        history == nullptr) {
        return Status::InvalidSessionState;
    }
    State next;
    Status status = FlagsFromJson(*flags, next.flags);
    if (status != Status::Ok) {
        return status;
    }
    status = ValuesFromJson(*variables, next.variables);
    if (status != Status::Ok) {
        return status;
    }
    status = CollectionsFromJson(*collections, next.collections);
    if (status != Status::Ok) {
        return status;
    }
    status = ValuesFromJson(*context, next.context);
    if (status != Status::Ok) {
        return status;
    }
    status = HistoryFromJson(*history, next.history);
    if (status != Status::Ok) {
        return status;
    }
    out = next;
    return Status::Ok;
}

// ===== 挂起态序列化 =====

// 挂起态转文本：存档用可读文本记录挂起类型
std::string SuspendKindToText(SuspendKind kind) {
    switch (kind) {
    case SuspendKind::None:
        return "none";
    case SuspendKind::NeedAdvance:
        return "need_advance";
    case SuspendKind::NeedChoice:
        return "need_choice";
    case SuspendKind::Ended:
        return "ended";
    }
    return "none";
}

// 文本转挂起态：无法识别的文本返回 false
bool SuspendKindFromText(const std::string &text, SuspendKind &out) {
    if (text == "none") {
        out = SuspendKind::None;
        return true;
    }
    if (text == "need_advance") {
        out = SuspendKind::NeedAdvance;
        return true;
    }
    if (text == "need_choice") {
        out = SuspendKind::NeedChoice;
        return true;
    }
    if (text == "ended") {
        out = SuspendKind::Ended;
        return true;
    }
    return false;
}

// ===== 全局状态序列化 =====

// 字符串集合转 JSON 数组
json StringSetToJson(const std::set<std::string> &items) {
    json arr = json::array();
    for (std::set<std::string>::const_iterator it = items.begin(); it != items.end(); ++it) {
        arr.push_back(*it);
    }
    return arr;
}

// JSON 数组转字符串集合：元素必须是字符串
Status StringSetFromJson(const json &doc, std::set<std::string> &out) {
    if (!doc.is_array()) {
        return Status::InvalidSessionState;
    }
    out.clear();
    for (json::const_iterator it = doc.begin(); it != doc.end(); ++it) {
        if (!it->is_string()) {
            return Status::InvalidSessionState;
        }
        out.insert(it->get<std::string>());
    }
    return Status::Ok;
}

// 全局状态转 JSON
json GlobalStateToJson(const GlobalState &global) {
    json doc = json::object();
    doc["format"] = kFormatTag;
    doc["unlocked_endings"] = StringSetToJson(global.unlocked_endings);
    doc["seen_cgs"] = StringSetToJson(global.seen_cgs);
    doc["read_nodes"] = StringSetToJson(global.read_nodes);
    return doc;
}

// 全局状态还原：格式标记与三个集合都要合法
Status GlobalStateFromJson(const json &doc, GlobalState &out) {
    const json *format = FindMember(doc, "format");
    if (format == nullptr || !format->is_string() ||
        format->get<std::string>() != kFormatTag) {
        return Status::InvalidSessionState;
    }
    const json *endings = FindMember(doc, "unlocked_endings");
    const json *cgs = FindMember(doc, "seen_cgs");
    const json *nodes = FindMember(doc, "read_nodes");
    if (endings == nullptr || cgs == nullptr || nodes == nullptr) {
        return Status::InvalidSessionState;
    }
    GlobalState next;
    Status status = StringSetFromJson(*endings, next.unlocked_endings);
    if (status != Status::Ok) {
        return status;
    }
    status = StringSetFromJson(*cgs, next.seen_cgs);
    if (status != Status::Ok) {
        return status;
    }
    status = StringSetFromJson(*nodes, next.read_nodes);
    if (status != Status::Ok) {
        return status;
    }
    out = next;
    return Status::Ok;
}

// ===== 辅助 =====

// 槽位编号转存档键
std::string SlotKey(int slot) {
    return std::string(kSlotKeyPrefix) + std::to_string(slot);
}

// 读取状态里的当前节点游标；缺失或类型不符返回空串
std::string ReadCursor(const State &state) {
    std::map<std::string, Value>::const_iterator it = state.context.find("current_node_id");
    if (it == state.context.end() || it->second.type != Value::Type::String) {
        return std::string();
    }
    return it->second.str;
}

// 校验存档游标：当前节点必须存在于会话的剧本图里
// 会话未绑定剧本图时无法校验，返回 Status::InvalidGraph
Status ValidateCursorNode(const Session &session, const State &state) {
    if (session.graph == nullptr) {
        return Status::InvalidGraph;
    }
    const std::string node_id = ReadCursor(state);
    // 空游标表示尚未进入任何节点，由图入口节点接管
    if (node_id.empty()) {
        return Status::Ok;
    }
    if (session.graph->nodes.find(node_id) == session.graph->nodes.end()) {
        return Status::NodeNotFound;
    }
    return Status::Ok;
}

// 发出回溯事件：负载带目标步号与恢复后的节点
void EmitRewindApplied(const Session &session, size_t target_step_index) {
    if (session.diag == nullptr) {
        return;
    }
    std::map<std::string, Value> payload;
    payload["target_step_index"] =
        Value(Value::Type::Number, false, static_cast<double>(target_step_index), std::string());
    payload["restored_node_id"] =
        Value(Value::Type::String, false, 0.0, ReadCursor(session.state));
    session.diag->Emit("rewind_applied", payload);
}

// 读取诊断负载里的字符串字段；缺失或类型不符返回空串
std::string PayloadString(const std::map<std::string, Value> &payload, const std::string &key) {
    std::map<std::string, Value>::const_iterator it = payload.find(key);
    if (it == payload.end() || it->second.type != Value::Type::String) {
        return std::string();
    }
    return it->second.str;
}

} // namespace

// ===== 已读节点收集 =====

Status ReadNodeCollector::Attach(DiagnosticBus &bus) {
    const Status status = bus.Subscribe(&ReadNodeCollector::OnDiagnostic, this);
    if (status == Status::Ok) {
        bus_ = &bus;
    }
    return status;
}

Status ReadNodeCollector::Detach() {
    if (bus_ == nullptr) {
        return Status::Ok;
    }
    DiagnosticBus *bus = bus_;
    bus_ = nullptr;
    return bus->Unsubscribe(&ReadNodeCollector::OnDiagnostic, this);
}

ReadNodeCollector::~ReadNodeCollector() {
    Detach();
}

const std::set<std::string> &ReadNodeCollector::ReadNodes() const {
    return read_nodes_;
}

void ReadNodeCollector::OnDiagnostic(const DiagnosticEvent &event, void *ctx) {
    if (event.type != "node_entered") {
        return;
    }
    const std::string node_id = PayloadString(event.payload, "node_id");
    if (node_id.empty()) {
        return;
    }
    ReadNodeCollector *self = static_cast<ReadNodeCollector *>(ctx);
    self->read_nodes_.insert(node_id);
}

// ===== 回溯检查点记录 =====

Status RewindRecorder::Attach(Session &session, RewindStore &store) {
    if (session.diag == nullptr) {
        return Status::InvalidStateRef;
    }
    const Status status = session.diag->Subscribe(&RewindRecorder::OnDiagnostic, this);
    if (status == Status::Ok) {
        bus_ = session.diag;
        session_ = &session;
        store_ = &store;
    }
    return status;
}

Status RewindRecorder::Detach() {
    if (bus_ == nullptr) {
        return Status::Ok;
    }
    DiagnosticBus *bus = bus_;
    bus_ = nullptr;
    session_ = nullptr;
    store_ = nullptr;
    return bus->Unsubscribe(&RewindRecorder::OnDiagnostic, this);
}

RewindRecorder::~RewindRecorder() {
    Detach();
}

void RewindRecorder::OnDiagnostic(const DiagnosticEvent &event, void *ctx) {
    if (event.type != "transition_taken") {
        return;
    }
    RewindRecorder *self = static_cast<RewindRecorder *>(ctx);
    // 采集时点：边 effects 已应用、游标已指向目标、目标节点尚未进入
    const size_t step_index = self->session_->state.history.size();
    RecordCheckpoint(*self->store_, step_index, self->session_->state);
}

// ===== 回溯 =====

Status RecordCheckpoint(RewindStore &store, size_t step_index, const State &state) {
    // 步号必须等于已消费边数，否则快照与状态对不上
    if (step_index != state.history.size()) {
        return Status::InvalidSessionState;
    }
    // 时间线被重写：比当前步更晚的快照已经失效，必须丢弃
    std::map<size_t, State>::iterator it = store.snapshots.begin();
    while (it != store.snapshots.end()) {
        if (it->first > step_index) {
            it = store.snapshots.erase(it);
        } else {
            ++it;
        }
    }
    // State 是值类型，按值赋值即深拷贝
    store.snapshots[step_index] = state;
    return Status::Ok;
}

Status RewindToStep(Session &session, const RewindStore &store, size_t target_step_index,
                    StepResult &out_result) {
    std::map<size_t, State>::const_iterator it = store.snapshots.find(target_step_index);
    if (it == store.snapshots.end()) {
        return Status::RewindTargetNotFound;
    }
    // 目标步必须落在当前历史之内：被截断的旧未来不再可回溯
    if (target_step_index > session.state.history.size()) {
        return Status::RewindTargetNotFound;
    }
    // 恢复快照：更早节点的 entry_effects 已经在快照里，不会被重放
    session.state = it->second;
    session.silent_steps = 0;
    session.suspend_kind = SuspendKind::None;
    // 历史截断到目标步：更晚的轨迹不再属于当前时间线
    if (session.state.history.size() > target_step_index) {
        session.state.history.resize(target_step_index);
    }
    EmitRewindApplied(session, target_step_index);
    // 目标节点尚未进入：统一推进一次，恰好应用一次目标节点的 entry_effects
    out_result = StepUntilSuspendOrEnd(session);
    return out_result.status;
}

Status RewindToStep(Session &session, const RewindStore &store, size_t target_step_index) {
    StepResult ignored;
    return RewindToStep(session, store, target_step_index, ignored);
}

// ===== 槽位存档 =====

Status CommitSlotSave(SaveBackend &backend, int slot, const Session &session,
                      const std::string &saved_at) {
    if (slot < 0) {
        return Status::InvalidStateRef;
    }
    json doc = json::object();
    doc["format"] = kFormatTag;
    doc["slot"] = slot;
    // 展示用时间元数据：空串也写，保持字段存在；core 只透传，不生成时间。
    doc["saved_at"] = saved_at;
    doc["silent_steps"] = session.silent_steps;
    doc["suspend_kind"] = SuspendKindToText(session.suspend_kind);
    doc["state"] = StateToJson(session.state);
    // 用 replace 错误处理：非法 UTF-8 不会让存档失败
    return backend.Save(SlotKey(slot), doc.dump(-1, ' ', false, json::error_handler_t::replace));
}

Status SlotSaveTimestamp(SaveBackend &backend, int slot, std::string &out_stamp) {
    out_stamp.clear();
    if (slot < 0) {
        return Status::InvalidStateRef;
    }
    std::string data;
    const Status load_status = backend.Load(SlotKey(slot), data);
    if (load_status != Status::Ok) {
        return load_status;
    }
    const json doc = json::parse(data, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        return Status::InvalidSessionState;
    }
    const json *format = FindMember(doc, "format");
    if (format == nullptr || !format->is_string() ||
        format->get<std::string>() != kFormatTag) {
        return Status::InvalidSessionState;
    }
    // 旧存档没有 saved_at：视为无时间元数据，不判为损坏。
    const json *stamp = FindMember(doc, "saved_at");
    if (stamp != nullptr && stamp->is_string()) {
        out_stamp = stamp->get<std::string>();
    }
    return Status::Ok;
}

Status LoadSlotSave(SaveBackend &backend, int slot, Session &session) {
    if (slot < 0) {
        return Status::InvalidStateRef;
    }
    std::string data;
    const Status load_status = backend.Load(SlotKey(slot), data);
    if (load_status != Status::Ok) {
        return load_status;
    }
    const json doc = json::parse(data, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        return Status::InvalidSessionState;
    }
    const json *format = FindMember(doc, "format");
    if (format == nullptr || !format->is_string() ||
        format->get<std::string>() != kFormatTag) {
        return Status::InvalidSessionState;
    }
    const json *silent_steps = FindMember(doc, "silent_steps");
    const json *suspend_kind = FindMember(doc, "suspend_kind");
    const json *state = FindMember(doc, "state");
    if (silent_steps == nullptr || !silent_steps->is_number_integer() || suspend_kind == nullptr ||
        !suspend_kind->is_string() || state == nullptr) {
        return Status::InvalidSessionState;
    }
    SuspendKind kind = SuspendKind::None;
    if (!SuspendKindFromText(suspend_kind->get<std::string>(), kind)) {
        return Status::InvalidSessionState;
    }
    State restored;
    const Status status = StateFromJson(*state, restored);
    if (status != Status::Ok) {
        return status;
    }
    // 游标必须对应当前剧本：否则存档错误要等到下一次推进才暴露
    const Status cursor_status = ValidateCursorNode(session, restored);
    if (cursor_status != Status::Ok) {
        return cursor_status;
    }
    session.state = restored;
    session.silent_steps = static_cast<int>(silent_steps->get<int64_t>());
    session.suspend_kind = kind;
    return Status::Ok;
}

// ===== 全局状态 =====

namespace {

// 读取已持久化的全局状态，并区分"确实没有旧档"与"有档但读不出来"
// 后者必须报错：读-改-写若把读失败当成无数据，会用新数据覆盖旧档，静默丢进度
Status ReadPersistedGlobal(SaveBackend &backend, GlobalState &persisted) {
    const Status load_status = LoadGlobalState(backend, persisted);
    if (load_status == Status::Ok) {
        return Status::Ok;
    }
    if (load_status != Status::NodeNotFound) {
        return load_status;
    }
    bool exists = false;
    const Status exists_status = backend.Exists(kGlobalKey, exists);
    if (exists_status != Status::Ok) {
        return exists_status;
    }
    if (exists) {
        return Status::InvalidSessionState;
    }
    return Status::Ok;
}

} // namespace

Status LoadGlobalState(SaveBackend &backend, GlobalState &out) {
    std::string data;
    const Status load_status = backend.Load(kGlobalKey, data);
    if (load_status != Status::Ok) {
        return load_status;
    }
    const json doc = json::parse(data, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        return Status::InvalidSessionState;
    }
    return GlobalStateFromJson(doc, out);
}

Status CommitEndingToGlobal(SaveBackend &backend, GlobalState &global, const std::string &ending_id,
                            const std::set<std::string> &seen_cgs_from_presentation,
                            const std::set<std::string> &read_nodes_from_core) {
    // 与后端里已持久化的全局数据做并集：跨线数据不得丢失
    GlobalState persisted;
    const Status read_status = ReadPersistedGlobal(backend, persisted);
    if (read_status != Status::Ok) {
        return read_status;
    }
    global.unlocked_endings.insert(persisted.unlocked_endings.begin(),
                                   persisted.unlocked_endings.end());
    global.seen_cgs.insert(persisted.seen_cgs.begin(), persisted.seen_cgs.end());
    global.read_nodes.insert(persisted.read_nodes.begin(), persisted.read_nodes.end());
    if (!ending_id.empty()) {
        global.unlocked_endings.insert(ending_id);
    }
    global.seen_cgs.insert(seen_cgs_from_presentation.begin(), seen_cgs_from_presentation.end());
    global.read_nodes.insert(read_nodes_from_core.begin(), read_nodes_from_core.end());
    const json doc = GlobalStateToJson(global);
    return backend.Save(kGlobalKey, doc.dump(-1, ' ', false, json::error_handler_t::replace));
}
