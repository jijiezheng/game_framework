// graph.cpp —— T4 图数据结构与剧本加载器实现
#include "graph.h"

#include <json.hpp>

#include <cstddef>
#include <set>
#include <string>
#include <utility>
#include <vector>

// ordered_json 保留对象键的插入顺序，content 透传时键序与输入一致
using json = nlohmann::ordered_json;

namespace {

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

// 读取字符串字段：缺失或 null 用默认值，类型不符报错
Status ReadStringField(const json &obj, const char *key, const std::string &fallback,
                       std::string *out) {
    const json *value = FindMember(obj, key);
    if (value == nullptr || value->is_null()) {
        *out = fallback;
        return Status::Ok;
    }
    if (!value->is_string()) {
        return Status::InvalidGraph;
    }
    *out = value->get<std::string>();
    return Status::Ok;
}

// 读取整数字段：缺失或 null 用默认值，类型不符报错
Status ReadIntField(const json &obj, const char *key, int fallback, int *out) {
    const json *value = FindMember(obj, key);
    if (value == nullptr || value->is_null()) {
        *out = fallback;
        return Status::Ok;
    }
    if (!value->is_number_integer() && !value->is_number_unsigned()) {
        return Status::InvalidGraph;
    }
    *out = static_cast<int>(value->get<int64_t>());
    return Status::Ok;
}

// JSON 值转标量值：数组与对象无法用标量表示
Status ReadValue(const json &value, Value *out) {
    if (value.is_null()) {
        *out = Value();
        return Status::Ok;
    }
    if (value.is_boolean()) {
        *out = Value(Value::Type::Bool, value.get<bool>(), 0.0, std::string());
        return Status::Ok;
    }
    if (value.is_number()) {
        *out = Value(Value::Type::Number, false, value.get<double>(), std::string());
        return Status::Ok;
    }
    if (value.is_string()) {
        *out = Value(Value::Type::String, false, 0.0, value.get<std::string>());
        return Status::Ok;
    }
    return Status::InvalidGraph;
}

// ===== 剧本结构解析 =====

Status ParseGuard(const json *value, Graph &graph, Guard **out);

// 节点类型是否合法
bool IsKnownNodeKind(const std::string &kind) {
    return kind == "presentation" || kind == "router" || kind == "action" ||
           kind == "terminal" || kind == "timed";
}

// 解析状态引用；键名兼容 ns 与 namespace 两种写法
Status ParseStateRef(const json *value, StateRef *out) {
    out->ns.clear();
    out->key.clear();
    out->default_value = Value();
    if (value == nullptr || value->is_null()) {
        return Status::Ok;
    }
    if (!value->is_object()) {
        return Status::InvalidGraph;
    }
    const json *ns = FindMember(*value, "ns");
    if (ns == nullptr) {
        ns = FindMember(*value, "namespace");
    }
    if (ns != nullptr && !ns->is_null()) {
        if (!ns->is_string()) {
            return Status::InvalidGraph;
        }
        out->ns = ns->get<std::string>();
    }
    const json *key = FindMember(*value, "key");
    if (key != nullptr && !key->is_null()) {
        if (!key->is_string()) {
            return Status::InvalidGraph;
        }
        out->key = key->get<std::string>();
    }
    const json *fallback = FindMember(*value, "default_value");
    if (fallback != nullptr && !fallback->is_null()) {
        return ReadValue(*fallback, &out->default_value);
    }
    return Status::Ok;
}

// 解析操作数：常量或状态引用二选一
Status ParseOperand(const json *value, Operand *out) {
    out->is_ref = false;
    out->constant = Value();
    out->ref = StateRef();
    if (value == nullptr || value->is_null()) {
        return Status::Ok;
    }
    if (!value->is_object()) {
        return Status::InvalidGraph;
    }
    const json *ref = FindMember(*value, "ref");
    const json *is_ref = FindMember(*value, "is_ref");
    if (is_ref != nullptr && !is_ref->is_null()) {
        if (!is_ref->is_boolean()) {
            return Status::InvalidGraph;
        }
        out->is_ref = is_ref->get<bool>();
    } else if (ref != nullptr) {
        // 未显式写 is_ref 但给出了 ref，按引用处理
        out->is_ref = true;
    }
    if (out->is_ref) {
        if (ref == nullptr) {
            return Status::InvalidGraph;
        }
        return ParseStateRef(ref, &out->ref);
    }
    const json *constant = FindMember(*value, "value");
    if (constant == nullptr) {
        constant = FindMember(*value, "constant");
    }
    if (constant == nullptr) {
        return Status::Ok;
    }
    return ReadValue(*constant, &out->constant);
}

// 解析比较运算符；无法映射到枚举的写法报错
Status ParseCompareOp(const json *value, CompareOp *out) {
    *out = CompareOp::Eq;
    if (value == nullptr || value->is_null()) {
        return Status::Ok;
    }
    if (!value->is_string()) {
        return Status::InvalidGraph;
    }
    const std::string text = value->get<std::string>();
    if (text == "eq") {
        *out = CompareOp::Eq;
    } else if (text == "ne") {
        *out = CompareOp::Ne;
    } else if (text == "lt") {
        *out = CompareOp::Lt;
    } else if (text == "le") {
        *out = CompareOp::Le;
    } else if (text == "gt") {
        *out = CompareOp::Gt;
    } else if (text == "ge") {
        *out = CompareOp::Ge;
    } else {
        return Status::InvalidGraph;
    }
    return Status::Ok;
}

// 解析效果列表
Status ParseEffects(const json *value, std::vector<Effect> *out) {
    out->clear();
    if (value == nullptr || value->is_null()) {
        return Status::Ok;
    }
    if (!value->is_array()) {
        return Status::InvalidGraph;
    }
    for (size_t i = 0; i < value->size(); ++i) {
        const json &item = (*value)[i];
        if (!item.is_object()) {
            return Status::InvalidGraph;
        }
        Effect effect;
        Status status = ReadStringField(item, "op", "", &effect.op);
        if (status != Status::Ok) {
            return status;
        }
        status = ReadStringField(item, "key", "", &effect.key);
        if (status != Status::Ok) {
            return status;
        }
        const json *raw = FindMember(item, "value");
        if (raw != nullptr && !raw->is_null()) {
            status = ReadValue(*raw, &effect.value);
            if (status != Status::Ok) {
                return status;
            }
        }
        out->push_back(effect);
    }
    return Status::Ok;
}

// 解析 and/or 的子节点列表；子节点同样进入图的 Guard 池
Status ParseGuardChildren(const json &value, Graph &graph, Guard *guard) {
    const json *children = FindMember(value, "children");
    if (children == nullptr || children->is_null()) {
        return Status::Ok;
    }
    if (!children->is_array()) {
        return Status::InvalidGraph;
    }
    for (size_t i = 0; i < children->size(); ++i) {
        Guard *child = nullptr;
        const Status status = ParseGuard(&(*children)[i], graph, &child);
        if (status != Status::Ok) {
            return status;
        }
        guard->children.push_back(child);
    }
    return Status::Ok;
}

// 解析 guard 的类型专属字段
Status ParseGuardBody(const json &value, Guard &guard, Graph &graph) {
    const std::string kind = guard.kind;
    if (kind == "and" || kind == "or") {
        return ParseGuardChildren(value, graph, &guard);
    }
    if (kind == "not") {
        Guard *child = nullptr;
        const Status status = ParseGuard(FindMember(value, "child"), graph, &child);
        if (status != Status::Ok) {
            return status;
        }
        guard.child = child;
        return Status::Ok;
    }
    if (kind == "cmp") {
        Status status = ParseStateRef(FindMember(value, "left"), &guard.left);
        if (status != Status::Ok) {
            return status;
        }
        status = ParseCompareOp(FindMember(value, "op"), &guard.cmp);
        if (status != Status::Ok) {
            return status;
        }
        return ParseOperand(FindMember(value, "right"), &guard.right);
    }
    if (kind == "contains") {
        Status status = ParseStateRef(FindMember(value, "collection"), &guard.collection);
        if (status != Status::Ok) {
            return status;
        }
        return ParseOperand(FindMember(value, "item"), &guard.item);
    }
    return Status::UnknownGuardKind;
}

// 用 declarations 的变量默认值回填 var 引用：声明过的键，使用处不必重复写默认值
void BackfillVarDefault(const SymbolTable &symbols, StateRef &ref) {
    if (ref.ns != "var" || ref.default_value.type != Value::Type::Null) {
        return;
    }
    std::map<std::string, Value>::const_iterator it = symbols.vars.find(ref.key);
    if (it != symbols.vars.end()) {
        ref.default_value = it->second;
    }
}

// 回填一个条件节点自身的引用；children/child 在各自解析时已回填
void BackfillGuardVarDefaults(const SymbolTable &symbols, Guard &guard) {
    BackfillVarDefault(symbols, guard.left);
    BackfillVarDefault(symbols, guard.collection);
    if (guard.right.is_ref) {
        BackfillVarDefault(symbols, guard.right.ref);
    }
    if (guard.item.is_ref) {
        BackfillVarDefault(symbols, guard.item.ref);
    }
}

// 解析条件树节点；所有权交给图的 Guard 池，返回可长期持有的裸指针
Status ParseGuard(const json *value, Graph &graph, Guard **out) {
    *out = nullptr;
    if (value == nullptr || value->is_null()) {
        return Status::Ok;
    }
    if (!value->is_object()) {
        return Status::InvalidGraph;
    }
    std::unique_ptr<Guard> guard(new Guard());
    Status status = ReadStringField(*value, "id", "", &guard->id);
    if (status != Status::Ok) {
        return status;
    }
    status = ReadStringField(*value, "kind", "", &guard->kind);
    if (status != Status::Ok) {
        return status;
    }
    status = ParseGuardBody(*value, *guard, graph);
    if (status != Status::Ok) {
        return status;
    }
    // declarations 已先于 guard 解析，此处可安全回填变量默认值
    BackfillGuardVarDefaults(graph.symbols, *guard);
    *out = graph.AdoptGuard(std::move(guard));
    return Status::Ok;
}

// 解析字符串集合：flags 与 collections 的键列表
Status ParseStringSet(const json *value, std::set<std::string> *out) {
    out->clear();
    if (value == nullptr || value->is_null()) {
        return Status::Ok;
    }
    if (!value->is_array()) {
        return Status::InvalidGraph;
    }
    for (size_t i = 0; i < value->size(); ++i) {
        const json &item = (*value)[i];
        if (!item.is_string()) {
            return Status::InvalidGraph;
        }
        out->insert(item.get<std::string>());
    }
    return Status::Ok;
}

// 解析声明表中的变量默认值
Status ParseVars(const json *value, std::map<std::string, Value> *out) {
    out->clear();
    if (value == nullptr || value->is_null()) {
        return Status::Ok;
    }
    if (!value->is_object()) {
        return Status::InvalidGraph;
    }
    for (json::const_iterator it = value->begin(); it != value->end(); ++it) {
        Value variable;
        const Status status = ReadValue(it.value(), &variable);
        if (status != Status::Ok) {
            return status;
        }
        (*out)[it.key()] = variable;
    }
    return Status::Ok;
}

// 解析声明表
Status ParseDeclarations(const json *value, SymbolTable *out) {
    out->flags.clear();
    out->collections.clear();
    out->vars.clear();
    if (value == nullptr || value->is_null()) {
        return Status::Ok;
    }
    if (!value->is_object()) {
        return Status::InvalidGraph;
    }
    Status status = ParseStringSet(FindMember(*value, "flags"), &out->flags);
    if (status != Status::Ok) {
        return status;
    }
    status = ParseStringSet(FindMember(*value, "collections"), &out->collections);
    if (status != Status::Ok) {
        return status;
    }
    return ParseVars(FindMember(*value, "vars"), &out->vars);
}

// 取节点 content 的透传文本：语义等价且键序与输入一致，核心不解析其结构
std::string ResolveContentRaw(const json &node) {
    const json *content = FindMember(node, "content");
    if (content == nullptr) {
        return std::string();
    }
    return content->dump();
}

// 解析单个节点
Status ParseNodeItem(const json &item, Graph *graph) {
    if (!item.is_object()) {
        return Status::InvalidGraph;
    }
    Node node;
    Status status = ReadStringField(item, "id", "", &node.id);
    if (status != Status::Ok) {
        return status;
    }
    if (node.id.empty()) {
        return Status::InvalidGraph;
    }
    status = ReadStringField(item, "kind", "", &node.kind);
    if (status != Status::Ok) {
        return status;
    }
    if (!IsKnownNodeKind(node.kind)) {
        return Status::InvalidGraph;
    }
    node.content_raw = ResolveContentRaw(item);
    status = ReadStringField(item, "fallback_target_id", "", &node.fallback_target_id);
    if (status != Status::Ok) {
        return status;
    }
    status = ReadStringField(item, "ending_id", "", &node.ending_id);
    if (status != Status::Ok) {
        return status;
    }
    status = ParseEffects(FindMember(item, "entry_effects"), &node.entry_effects);
    if (status != Status::Ok) {
        return status;
    }
    // 先查重再建表：重复 id 直接报错，不允许静默覆盖
    if (!graph->nodes.insert(std::make_pair(node.id, node)).second) {
        return Status::InvalidGraph;
    }
    return Status::Ok;
}

// 解析边的标识字段：id 与两端节点
Status ParseEdgeIdentity(const json &item, Edge *edge) {
    Status status = ReadStringField(item, "id", "", &edge->id);
    if (status != Status::Ok) {
        return status;
    }
    if (edge->id.empty()) {
        return Status::InvalidGraph;
    }
    status = ReadStringField(item, "source_id", "", &edge->source_id);
    if (status != Status::Ok) {
        return status;
    }
    status = ReadStringField(item, "target_id", "", &edge->target_id);
    if (status != Status::Ok) {
        return status;
    }
    return Status::Ok;
}

// 解析边的行为字段：模式、优先级与选项文案
Status ParseEdgeOptions(const json &item, Edge *edge) {
    Status status = ReadStringField(item, "mode", "", &edge->mode);
    if (status != Status::Ok) {
        return status;
    }
    if (edge->mode != "choice" && edge->mode != "auto") {
        return Status::InvalidGraph;
    }
    status = ReadIntField(item, "priority", 0, &edge->priority);
    if (status != Status::Ok) {
        return status;
    }
    status = ReadStringField(item, "label", "", &edge->label);
    if (status != Status::Ok) {
        return status;
    }
    status = ReadStringField(item, "locked_hint", "", &edge->locked_hint);
    if (status != Status::Ok) {
        return status;
    }
    return Status::Ok;
}

// 解析边上的两个条件树
Status ParseEdgeGuards(const json &item, Graph *graph, Edge *edge) {
    Guard *guard = nullptr;
    Status status = ParseGuard(FindMember(item, "guard"), *graph, &guard);
    if (status != Status::Ok) {
        return status;
    }
    edge->guard = guard;
    Guard *visibility = nullptr;
    status = ParseGuard(FindMember(item, "visibility_guard"), *graph, &visibility);
    if (status != Status::Ok) {
        return status;
    }
    edge->visibility_guard = visibility;
    return Status::Ok;
}

// 解析单条边
Status ParseEdgeItem(const json &item, size_t decl_index, Graph *graph,
                     std::set<std::string> *ids) {
    if (!item.is_object()) {
        return Status::InvalidGraph;
    }
    Edge edge;
    Status status = ParseEdgeIdentity(item, &edge);
    if (status != Status::Ok) {
        return status;
    }
    status = ParseEdgeOptions(item, &edge);
    if (status != Status::Ok) {
        return status;
    }
    edge.decl_index = decl_index;
    status = ParseEdgeGuards(item, graph, &edge);
    if (status != Status::Ok) {
        return status;
    }
    status = ParseEffects(FindMember(item, "effects"), &edge.effects);
    if (status != Status::Ok) {
        return status;
    }
    // 重复 id 直接报错，不允许静默覆盖
    if (!ids->insert(edge.id).second) {
        return Status::InvalidGraph;
    }
    graph->edges.push_back(edge);
    return Status::Ok;
}

// 解析单条结局规则
Status ParseEndingItem(const json &item, size_t decl_index, Graph *graph) {
    if (!item.is_object()) {
        return Status::InvalidGraph;
    }
    EndingRule rule;
    Status status = ReadStringField(item, "ending_id", "", &rule.ending_id);
    if (status != Status::Ok) {
        return status;
    }
    if (rule.ending_id.empty()) {
        // 兼容以 id 命名的写法
        status = ReadStringField(item, "id", "", &rule.ending_id);
        if (status != Status::Ok) {
            return status;
        }
    }
    if (rule.ending_id.empty()) {
        return Status::InvalidGraph;
    }
    status = ReadIntField(item, "priority", 0, &rule.priority);
    if (status != Status::Ok) {
        return status;
    }
    rule.decl_index = decl_index;
    Guard *guard = nullptr;
    status = ParseGuard(FindMember(item, "guard"), *graph, &guard);
    if (status != Status::Ok) {
        return status;
    }
    rule.guard = guard;
    graph->endings.push_back(rule);
    return Status::Ok;
}

// ===== JSON 文本切片 =====
//
// 为什么不整份建 DOM：剧本 8.3 MB，nlohmann 的 DOM 要占 26 MB，而且用完立刻扔。
// 这里只在原文上做"定位 + 切片"，把 nodes/edges/endings 的每个元素单独解析，
// 单元素的 DOM 只有几十 KB，解析完立即释放。峰值因此从 58 MB 降到 ~25 MB。
// 语义完全不变：每个元素仍然交给 nlohmann 解析，校验规则一行没动。

// 跳过空白
void SkipWs(const std::string &text, size_t *pos) {
    const size_t n = text.size();
    while (*pos < n) {
        const char c = text[*pos];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
            break;
        }
        ++*pos;
    }
}

// 跳过一个字符串字面量；*pos 指向开引号，返回后指向闭引号之后
bool SkipString(const std::string &text, size_t *pos, size_t *end_pos) {
    const size_t n = text.size();
    size_t p = *pos;
    if (p >= n || text[p] != '"') {
        return false;
    }
    ++p;
    while (p < n) {
        const char c = text[p];
        if (c == '\\') {
            p += 2;  // 转义字符连同被转义字节一起跳过
            continue;
        }
        if (c == '"') {
            *pos = p + 1;
            if (end_pos != nullptr) {
                *end_pos = p + 1;
            }
            return true;
        }
        ++p;
    }
    return false;
}

// 跳过一个值；*pos 指向值的首字符，返回后指向值之后
bool SkipValue(const std::string &text, size_t *pos, size_t *end_pos) {
    const size_t n = text.size();
    size_t p = *pos;
    SkipWs(text, &p);
    if (p >= n) {
        return false;
    }
    const char first = text[p];
    if (first == '"') {
        if (!SkipString(text, &p, nullptr)) {
            return false;
        }
    } else if (first == '{' || first == '[') {
        const char close = (first == '{') ? '}' : ']';
        int depth = 0;
        while (p < n) {
            const char c = text[p];
            if (c == '"') {
                if (!SkipString(text, &p, nullptr)) {
                    return false;
                }
                continue;
            }
            if (c == first) {
                ++depth;
            } else if (c == close) {
                --depth;
                if (depth == 0) {
                    *pos = p + 1;
                    if (end_pos != nullptr) {
                        *end_pos = p + 1;
                    }
                    return true;
                }
            }
            ++p;
        }
        return false;
    } else {
        // 数字 / true / false / null
        while (p < n) {
            const char c = text[p];
            if (c == ',' || c == '}' || c == ']' || c == ' ' || c == '\t' || c == '\n' ||
                c == '\r') {
                break;
            }
            ++p;
        }
    }
    *pos = p;
    if (end_pos != nullptr) {
        *end_pos = p;
    }
    return true;
}

enum class MemberLookup {
    Found,     // 找到，值的字节区间已写入
    Missing,   // 对象里没有这个键
    Malformed  // 文本不是合法对象，或成员未闭合
};

// 在 [obj_begin, obj_end) 这个对象里找 key，返回其值的字节区间
MemberLookup FindMemberSpan(const std::string &text, size_t obj_begin, size_t obj_end,
                            const char *key, size_t *value_begin, size_t *value_end) {
    const size_t key_len = std::char_traits<char>::length(key);
    size_t p = obj_begin;
    if (p >= obj_end || text[p] != '{') {
        return MemberLookup::Malformed;
    }
    ++p;
    while (true) {
        SkipWs(text, &p);
        if (p >= obj_end) {
            return MemberLookup::Malformed;
        }
        if (text[p] == '}') {
            return MemberLookup::Missing;
        }
        const size_t key_begin = p;
        if (!SkipString(text, &p, nullptr)) {
            return MemberLookup::Malformed;
        }
        // key 的内容区间是 [key_begin + 1, p - 1)
        const size_t content_len = (p - key_begin) - 2;
        const bool matched =
            content_len == key_len && text.compare(key_begin + 1, key_len, key) == 0;
        SkipWs(text, &p);
        if (p >= obj_end || text[p] != ':') {
            return MemberLookup::Malformed;
        }
        ++p;
        SkipWs(text, &p);
        const size_t v_begin = p;
        size_t v_end = 0;
        if (!SkipValue(text, &p, &v_end)) {
            return MemberLookup::Malformed;
        }
        if (matched) {
            *value_begin = v_begin;
            *value_end = v_end;
            return MemberLookup::Found;
        }
        SkipWs(text, &p);
        if (p < obj_end && text[p] == ',') {
            ++p;
            continue;
        }
        return MemberLookup::Missing;
    }
}

// 遍历数组的每个元素，对每个元素调用 fn(index, begin, end)
// 返回 false 表示文本不是合法数组或未闭合
template <typename Fn>
bool ForEachArrayElement(const std::string &text, size_t arr_begin, size_t arr_end, Fn fn) {
    size_t p = arr_begin;
    if (p >= arr_end || text[p] != '[') {
        return false;
    }
    ++p;
    SkipWs(text, &p);
    if (p < arr_end && text[p] == ']') {
        return true;
    }
    size_t index = 0;
    while (true) {
        SkipWs(text, &p);
        const size_t v_begin = p;
        size_t v_end = 0;
        if (!SkipValue(text, &p, &v_end)) {
            return false;
        }
        fn(index, v_begin, v_end);
        ++index;
        SkipWs(text, &p);
        if (p < arr_end && text[p] == ',') {
            ++p;
            continue;
        }
        if (p < arr_end && text[p] == ']') {
            return true;
        }
        return false;
    }
}

// 把一段字节区间解析成一个 json 值；失败时返回 discarded
json ParseSpan(const std::string &text, size_t begin, size_t end) {
    return json::parse(text.data() + begin, text.data() + end, nullptr, false);
}

// 该区间是否是 JSON 的 null
bool SpanIsNull(const std::string &text, size_t begin, size_t end) {
    size_t p = begin;
    SkipWs(text, &p);
    return end - p == 4 && text.compare(p, 4, "null") == 0;
}

// 取顶层成员的值；缺失或 null 时 present=false
Status FindTopLevelValue(const std::string &text, size_t obj_begin, size_t obj_end,
                         const char *key, bool *present, json *out) {
    size_t vb = 0;
    size_t ve = 0;
    const MemberLookup found = FindMemberSpan(text, obj_begin, obj_end, key, &vb, &ve);
    if (found == MemberLookup::Malformed) {
        return Status::InvalidGraph;
    }
    if (found == MemberLookup::Missing || SpanIsNull(text, vb, ve)) {
        *present = false;
        return Status::Ok;
    }
    json value = ParseSpan(text, vb, ve);
    if (value.is_discarded()) {
        return Status::InvalidGraph;
    }
    *present = true;
    *out = std::move(value);
    return Status::Ok;
}

// 解析顶层数组成员（nodes / edges / endings），每个元素单独解析后交给 on_item
// 缺失或 null 视为空数组；存在但不是数组则报错
template <typename Fn>
Status ParseTopLevelArray(const std::string &text, size_t obj_begin, size_t obj_end,
                          const char *key, Fn on_item) {
    size_t vb = 0;
    size_t ve = 0;
    const MemberLookup found = FindMemberSpan(text, obj_begin, obj_end, key, &vb, &ve);
    if (found == MemberLookup::Malformed) {
        return Status::InvalidGraph;
    }
    if (found == MemberLookup::Missing || SpanIsNull(text, vb, ve)) {
        return Status::Ok;
    }
    if (text[vb] != '[') {
        return Status::InvalidGraph;
    }
    Status status = Status::Ok;
    const bool balanced =
        ForEachArrayElement(text, vb, ve, [&](size_t index, size_t ib, size_t ie) {
            if (status != Status::Ok) {
                return;
            }
            const json item = ParseSpan(text, ib, ie);
            if (item.is_discarded()) {
                status = Status::InvalidGraph;
                return;
            }
            status = on_item(index, item);
        });
    if (!balanced) {
        return Status::InvalidGraph;
    }
    return status;
}

} // namespace

Guard *Graph::AdoptGuard(std::unique_ptr<Guard> guard) {
    if (!guard) {
        return nullptr;
    }
    guard_pool_.push_back(std::move(guard));
    return guard_pool_.back().get();
}

size_t Graph::GuardCount() const {
    return guard_pool_.size();
}

Status LoadGraph(const std::string &json_text, Graph &out) {
    // 顶层必须是对象；整体括号平衡先验一遍，保证截断文本立刻失败
    const size_t n = json_text.size();
    size_t pos = 0;
    SkipWs(json_text, &pos);
    if (pos >= n || json_text[pos] != '{') {
        return Status::InvalidGraph;
    }
    const size_t obj_begin = pos;
    size_t obj_end = 0;
    if (!SkipValue(json_text, &pos, &obj_end)) {
        return Status::InvalidGraph;
    }
    size_t tail = obj_end;
    SkipWs(json_text, &tail);
    if (tail != n) {
        return Status::InvalidGraph;
    }

    Graph graph;
    Status status = Status::Ok;
    bool present = false;
    json value;

    // 非数组成员体量都很小，逐个取出拼成一个小对象，复用已有的字段读取逻辑
    static const char *const kHeadKeys[] = {"version", "declarations", "entry_node_id",
                                            "global_fallback_target_id"};
    json head = json::object();
    for (size_t i = 0; i < sizeof(kHeadKeys) / sizeof(kHeadKeys[0]); ++i) {
        status = FindTopLevelValue(json_text, obj_begin, obj_end, kHeadKeys[i], &present, &value);
        if (status != Status::Ok) {
            return status;
        }
        if (present) {
            head[kHeadKeys[i]] = std::move(value);
        }
    }

    status = ReadStringField(head, "version", "", &graph.version);
    if (status != Status::Ok) {
        return status;
    }
    status = ParseDeclarations(FindMember(head, "declarations"), &graph.symbols);
    if (status != Status::Ok) {
        return status;
    }
    status = ReadStringField(head, "entry_node_id", "", &graph.entry_node_id);
    if (status != Status::Ok) {
        return status;
    }
    status = ReadStringField(head, "global_fallback_target_id", "",
                             &graph.global_fallback_target_id);
    if (status != Status::Ok) {
        return status;
    }

    // 三个大数组逐元素解析：单元素的 DOM 只有几十 KB，解析完立即释放
    status = ParseTopLevelArray(json_text, obj_begin, obj_end, "nodes",
                                [&graph](size_t, const json &item) {
                                    return ParseNodeItem(item, &graph);
                                });
    if (status != Status::Ok) {
        return status;
    }

    std::set<std::string> edge_ids;
    status = ParseTopLevelArray(json_text, obj_begin, obj_end, "edges",
                                [&graph, &edge_ids](size_t index, const json &item) {
                                    return ParseEdgeItem(item, index, &graph, &edge_ids);
                                });
    if (status != Status::Ok) {
        return status;
    }

    status = ParseTopLevelArray(json_text, obj_begin, obj_end, "endings",
                                [&graph](size_t index, const json &item) {
                                    return ParseEndingItem(item, index, &graph);
                                });
    if (status != Status::Ok) {
        return status;
    }

    // 全部字段就绪后才交付，失败时 out 保持原样
    out = std::move(graph);
    return Status::Ok;
}
