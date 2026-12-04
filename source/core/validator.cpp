// validator.cpp —— M3 静态图合法性校验器实现
#include "validator.h"

#include <map>
#include <queue>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace {

// 核心期望的剧本版本号，与剧本 JSON 契约的 version 字段一致
const char kExpectedVersion[] = "3.1";

// 命名空间是否属于核心已知的四个键空间
bool IsKnownNamespace(const std::string &ns) {
    return ns == "flag" || ns == "var" || ns == "collection" || ns == "context";
}

// 键是否已在符号表中声明；context 由运行时写入，不在声明表内
bool IsDeclaredSymbol(const SymbolTable &symbols, const std::string &ns,
                      const std::string &key) {
    if (ns == "flag") {
        return symbols.flags.count(key) == 1;
    }
    if (ns == "var") {
        return symbols.vars.count(key) == 1;
    }
    if (ns == "collection") {
        return symbols.collections.count(key) == 1;
    }
    return false;
}

// 状态引用拼成 "ns/key"，便于报告定位
std::string FormatRef(const std::string &ns, const std::string &key) {
    return ns + "/" + key;
}

// 效果 op 对应的键空间；返回空串表示 op 非法
std::string EffectNamespace(const std::string &op) {
    if (op == "set_flag") {
        return "flag";
    }
    if (op == "set_var" || op == "add_var") {
        return "var";
    }
    if (op == "add_item" || op == "remove_item") {
        return "collection";
    }
    if (op == "set_context") {
        return "context";
    }
    return std::string();
}

// 检查单个状态引用：命名空间合法性与键声明
void CheckStateRef(const StateRef &ref, const std::string &subject,
                   const SymbolTable &symbols, ValidationReport *report) {
    if (ref.ns == "context") {
        return;  // context 由运行时写入，不需要在 declarations 中声明
    }
    if (!IsKnownNamespace(ref.ns)) {
        report->AddError("INVALID_STATE_REF", subject, FormatRef(ref.ns, ref.key));
        return;
    }
    if (!IsDeclaredSymbol(symbols, ref.ns, ref.key)) {
        report->AddError("UNDECLARED_SYMBOL", subject, FormatRef(ref.ns, ref.key));
    }
}

// 检查操作数：只有引用形态才需要查符号表
void CheckOperand(const Operand &operand, const std::string &subject,
                  const SymbolTable &symbols, ValidationReport *report) {
    if (!operand.is_ref) {
        return;
    }
    CheckStateRef(operand.ref, subject, symbols, report);
}

// 递归检查条件树里的全部状态引用
void CheckGuardRefs(const Guard *guard, const std::string &owner,
                    const SymbolTable &symbols, ValidationReport *report) {
    if (guard == nullptr) {
        return;
    }
    // 条件自带 id 时用它定位，否则回退到宿主（边/节点/结局）id
    const std::string subject = guard->id.empty() ? owner : guard->id;
    if (guard->kind == "and" || guard->kind == "or") {
        for (size_t i = 0; i < guard->children.size(); ++i) {
            CheckGuardRefs(guard->children[i], subject, symbols, report);
        }
        return;
    }
    if (guard->kind == "not") {
        CheckGuardRefs(guard->child, subject, symbols, report);
        return;
    }
    if (guard->kind == "cmp") {
        CheckStateRef(guard->left, subject, symbols, report);
        CheckOperand(guard->right, subject, symbols, report);
        return;
    }
    if (guard->kind == "contains") {
        CheckStateRef(guard->collection, subject, symbols, report);
        CheckOperand(guard->item, subject, symbols, report);
        return;
    }
    // 未知 kind 不再静默放过：加载器只拦剧本，手写条件必须由校验器兜底
    report->AddError("INVALID_GUARD_KIND", subject, guard->kind);
}

// 检查一组效果的 op 合法性与键声明
void CheckEffects(const std::vector<Effect> &effects, const std::string &owner,
                  const SymbolTable &symbols, ValidationReport *report) {
    for (size_t i = 0; i < effects.size(); ++i) {
        const Effect &effect = effects[i];
        const std::string ns = EffectNamespace(effect.op);
        if (ns.empty()) {
            report->AddError("INVALID_EFFECT_OP", owner, effect.op);
            continue;
        }
        if (ns == "context") {
            continue;  // context 由运行时写入
        }
        if (!IsDeclaredSymbol(symbols, ns, effect.key)) {
            report->AddError("UNDECLARED_SYMBOL", owner, FormatRef(ns, effect.key));
        }
    }
}

// 取出某节点的出边
std::vector<const Edge *> OutgoingEdges(const Graph &graph, const std::string &node_id) {
    std::vector<const Edge *> outgoing;
    for (size_t i = 0; i < graph.edges.size(); ++i) {
        if (graph.edges[i].source_id == node_id) {
            outgoing.push_back(&graph.edges[i]);
        }
    }
    return outgoing;
}

// 条件树是否恒真：空条件、and 的全部子条件恒真、or 的任一子条件恒真
bool IsLiteralTrue(const Guard *guard) {
    if (guard == nullptr) {
        return true;
    }
    if (guard->kind == "and") {
        for (size_t i = 0; i < guard->children.size(); ++i) {
            if (!IsLiteralTrue(guard->children[i])) {
                return false;
            }
        }
        return true;
    }
    if (guard->kind == "or") {
        for (size_t i = 0; i < guard->children.size(); ++i) {
            if (IsLiteralTrue(guard->children[i])) {
                return true;
            }
        }
        return false;
    }
    return false;
}

// ===== 语义判等：识别"完全重复的边"需要比较条件树与效果 =====

// 标量值判等：先比类型，再比该类型对应的字段
bool ValuesEqual(const Value &a, const Value &b) {
    if (a.type != b.type) {
        return false;
    }
    if (a.type == Value::Type::Bool) {
        return a.b == b.b;
    }
    if (a.type == Value::Type::Number) {
        return a.num == b.num;
    }
    if (a.type == Value::Type::String) {
        return a.str == b.str;
    }
    return true;  // Null
}

// 状态引用判等：命名空间、键与默认值都相同才算同一个引用
bool StateRefsEqual(const StateRef &a, const StateRef &b) {
    return a.ns == b.ns && a.key == b.key && ValuesEqual(a.default_value, b.default_value);
}

// 操作数判等：引用形态比引用，常量形态比常量
bool OperandsEqual(const Operand &a, const Operand &b) {
    if (a.is_ref != b.is_ref) {
        return false;
    }
    if (a.is_ref) {
        return StateRefsEqual(a.ref, b.ref);
    }
    return ValuesEqual(a.constant, b.constant);
}

// 条件树判等：结构、种类、运算符与操作数全部相同才算等价
// 未知 kind 一律判为不等，宁可漏报也不误判成重复边
bool GuardsEqual(const Guard *a, const Guard *b) {
    if (a == nullptr || b == nullptr) {
        return a == b;  // 同为无条件真
    }
    if (a->kind != b->kind) {
        return false;
    }
    if (a->kind == "and" || a->kind == "or") {
        if (a->children.size() != b->children.size()) {
            return false;
        }
        for (size_t i = 0; i < a->children.size(); ++i) {
            if (!GuardsEqual(a->children[i], b->children[i])) {
                return false;
            }
        }
        return true;
    }
    if (a->kind == "not") {
        return GuardsEqual(a->child, b->child);
    }
    if (a->kind == "cmp") {
        return StateRefsEqual(a->left, b->left) && a->cmp == b->cmp &&
               OperandsEqual(a->right, b->right);
    }
    if (a->kind == "contains") {
        return StateRefsEqual(a->collection, b->collection) && OperandsEqual(a->item, b->item);
    }
    return false;
}

// 效果列表判等：逐条比 op、键与值
bool EffectsEqual(const std::vector<Effect> &a, const std::vector<Effect> &b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].op != b[i].op || a[i].key != b[i].key ||
            !ValuesEqual(a[i].value, b[i].value)) {
            return false;
        }
    }
    return true;
}

// 两条边在"同源同目标同模式同优先级"前提下是否语义完全一致
bool EdgesSemanticallyEqual(const Edge &a, const Edge &b) {
    return a.label == b.label && a.locked_hint == b.locked_hint &&
           GuardsEqual(a.guard, b.guard) && GuardsEqual(a.visibility_guard, b.visibility_guard) &&
           EffectsEqual(a.effects, b.effects);
}

// BFS 求可达节点集合：沿出边与节点兜底目标展开
std::set<std::string> BfsReachable(const Graph &graph) {
    std::set<std::string> visited;
    if (graph.entry_node_id.empty() || graph.nodes.count(graph.entry_node_id) == 0) {
        return visited;
    }
    std::queue<std::string> pending;
    pending.push(graph.entry_node_id);
    visited.insert(graph.entry_node_id);
    while (!pending.empty()) {
        const std::string current = pending.front();
        pending.pop();
        const std::vector<const Edge *> outgoing = OutgoingEdges(graph, current);
        for (size_t i = 0; i < outgoing.size(); ++i) {
            const std::string &target = outgoing[i]->target_id;
            if (graph.nodes.count(target) == 0) {
                continue;  // 断链目标不是合法节点，不进入可达集
            }
            if (visited.insert(target).second) {
                pending.push(target);
            }
        }
        const std::map<std::string, Node>::const_iterator it = graph.nodes.find(current);
        if (it != graph.nodes.end() && !it->second.fallback_target_id.empty()) {
            const std::string &fallback = it->second.fallback_target_id;
            if (graph.nodes.count(fallback) == 1 && visited.insert(fallback).second) {
                pending.push(fallback);
            }
        }
    }
    return visited;
}

// 阶段一：入口节点、节点兜底目标与节点效果
void CheckEntryAndNodes(const Graph &graph, ValidationReport *report) {
    if (graph.entry_node_id.empty() || graph.nodes.count(graph.entry_node_id) == 0) {
        report->AddError("MISSING_ENTRY_NODE", graph.entry_node_id);
    }
    for (std::map<std::string, Node>::const_iterator it = graph.nodes.begin();
         it != graph.nodes.end(); ++it) {
        const Node &node = it->second;
        if (!node.fallback_target_id.empty() &&
            graph.nodes.count(node.fallback_target_id) == 0) {
            report->AddError("INVALID_FALLBACK_TARGET", node.id,
                             node.fallback_target_id);
        }
        CheckEffects(node.entry_effects, node.id, graph.symbols, report);
    }
}

// 阶段一：图级兜底目标必须指向存在的节点
void CheckGlobalFallback(const Graph &graph, ValidationReport *report) {
    if (graph.global_fallback_target_id.empty()) {
        return;
    }
    if (graph.nodes.count(graph.global_fallback_target_id) == 0) {
        report->AddError("INVALID_GLOBAL_FALLBACK_TARGET", "global_fallback_target_id",
                         graph.global_fallback_target_id);
    }
}

// 阶段一：边的两端节点、选项文案、条件与效果
void CheckEdges(const Graph &graph, ValidationReport *report) {
    for (size_t i = 0; i < graph.edges.size(); ++i) {
        const Edge &edge = graph.edges[i];
        if (graph.nodes.count(edge.source_id) == 0) {
            report->AddError("INVALID_EDGE_SOURCE", edge.id, edge.source_id);
        }
        if (graph.nodes.count(edge.target_id) == 0) {
            report->AddError("INVALID_EDGE_TARGET", edge.id, edge.target_id);
        }
        if (edge.mode == "choice" && edge.label.empty()) {
            report->AddError("CHOICE_MISSING_LABEL", edge.id);
        }
        CheckGuardRefs(edge.guard, edge.id, graph.symbols, report);
        CheckGuardRefs(edge.visibility_guard, edge.id, graph.symbols, report);
        CheckEffects(edge.effects, edge.id, graph.symbols, report);
    }
}

// 阶段一：结局规则里的条件引用
void CheckEndingRules(const Graph &graph, ValidationReport *report) {
    for (size_t i = 0; i < graph.endings.size(); ++i) {
        const EndingRule &rule = graph.endings[i];
        CheckGuardRefs(rule.guard, rule.ending_id, graph.symbols, report);
    }
}

// 阶段二：可达性与非终结节点出口
void CheckReachability(const Graph &graph, ValidationReport *report) {
    const std::set<std::string> reachable = BfsReachable(graph);
    for (std::map<std::string, Node>::const_iterator it = graph.nodes.begin();
         it != graph.nodes.end(); ++it) {
        const Node &node = it->second;
        if (reachable.count(node.id) == 0) {
            report->AddWarning("UNREACHABLE_NODE", node.id);
        }
        const std::vector<const Edge *> outgoing = OutgoingEdges(graph, node.id);
        if (node.kind != "terminal" && outgoing.empty() &&
            node.fallback_target_id.empty()) {
            report->AddError("DEAD_END_NON_TERMINAL", node.id);
        }
    }
}

// 阶段三：router 的分流确定性
void CheckRouters(const Graph &graph, ValidationReport *report) {
    for (std::map<std::string, Node>::const_iterator it = graph.nodes.begin();
         it != graph.nodes.end(); ++it) {
        const Node &node = it->second;
        if (node.kind != "router") {
            continue;
        }
        const std::vector<const Edge *> outgoing = OutgoingEdges(graph, node.id);
        bool has_unconditional = false;
        for (size_t i = 0; i < outgoing.size(); ++i) {
            const Edge *edge = outgoing[i];
            if (edge->mode != "auto") {
                continue;  // 只有 auto 边参与自动分流
            }
            if (IsLiteralTrue(edge->guard)) {
                has_unconditional = true;
                break;
            }
        }
        if (!has_unconditional && node.fallback_target_id.empty()) {
            report->AddWarning("ROUTER_WITHOUT_FALLBACK", node.id);
        }
    }
}

// 阶段四：同一节点上"恒真"的 auto 边只能有一条
// 排序键是 (-priority, decl_index)，多条恒真 auto 边里只有声明最早的一条会被消费，
// 其余永远走不到——这是静默失效，运行时不报错，只能在静态校验阶段拦住。
//
// 严重度按"这些边是否真的参与决策"区分：
// - 节点没有任何 choice 边：auto 直接决定去向，多条恒真边是实打实的路由错误
// - 节点有 choice 边：会先挂起等玩家选择，auto 扇出只在全部选项都不可见时才触发，
//   属于冗余死边，降为告警
void CheckAutoDeterminism(const Graph &graph, ValidationReport *report) {
    for (std::map<std::string, Node>::const_iterator it = graph.nodes.begin();
         it != graph.nodes.end(); ++it) {
        const std::vector<const Edge *> outgoing = OutgoingEdges(graph, it->second.id);
        std::vector<const Edge *> unconditional;
        bool has_choice = false;
        for (size_t i = 0; i < outgoing.size(); ++i) {
            const Edge *edge = outgoing[i];
            if (edge->mode == "choice") {
                has_choice = true;
                continue;
            }
            if (edge->mode == "auto" && IsLiteralTrue(edge->guard)) {
                unconditional.push_back(edge);
            }
        }
        if (unconditional.size() < 2) {
            continue;
        }
        // detail 写明胜出者与死边数量，方便作者直接定位要删哪几条
        const std::string detail = "kept=" + unconditional[0]->id + " dead=" +
                                   std::to_string(unconditional.size() - 1);
        if (has_choice) {
            report->AddWarning("MULTIPLE_UNCONDITIONAL_AUTO", it->second.id, detail);
        } else {
            report->AddError("MULTIPLE_UNCONDITIONAL_AUTO", it->second.id, detail);
        }
    }
}

// 阶段四：同一节点上的选项文案不应重复
// 重复文案会让菜单出现两条一模一样的选项。理论上"故意同名但去向不同"是合法设计，
// 所以只报告警，由作者确认是有意为之还是转换器把一个选项拆成了两条边
void CheckChoiceLabels(const Graph &graph, ValidationReport *report) {
    for (std::map<std::string, Node>::const_iterator it = graph.nodes.begin();
         it != graph.nodes.end(); ++it) {
        const std::vector<const Edge *> outgoing = OutgoingEdges(graph, it->second.id);
        std::map<std::string, int> counts;
        for (size_t i = 0; i < outgoing.size(); ++i) {
            const Edge *edge = outgoing[i];
            // 空文案已由 CHOICE_MISSING_LABEL 单独报错，这里不重复计
            if (edge->mode == "choice" && !edge->label.empty()) {
                counts[edge->label] += 1;
            }
        }
        for (std::map<std::string, int>::const_iterator c = counts.begin();
             c != counts.end(); ++c) {
            if (c->second > 1) {
                report->AddWarning("DUPLICATE_CHOICE_LABEL", it->second.id,
                                   c->first + " x" + std::to_string(c->second));
            }
        }
    }
}

// 阶段四：完全重复的边
// 功能上先声明者胜出、不影响正确性，但会虚增边数、拖慢加载，并让"为什么走这条"难以追查
void CheckDuplicateEdges(const Graph &graph, ValidationReport *report) {
    // 先按 (source, target, mode, priority) 分桶，桶内再比条件与效果，避免 O(E²) 全量两两比较
    typedef std::tuple<std::string, std::string, std::string, int> BucketKey;
    std::map<BucketKey, std::vector<size_t> > buckets;
    for (size_t i = 0; i < graph.edges.size(); ++i) {
        const Edge &edge = graph.edges[i];
        buckets[BucketKey(edge.source_id, edge.target_id, edge.mode, edge.priority)].push_back(i);
    }
    for (std::map<BucketKey, std::vector<size_t> >::const_iterator b = buckets.begin();
         b != buckets.end(); ++b) {
        const std::vector<size_t> &group = b->second;
        if (group.size() < 2) {
            continue;
        }
        for (size_t i = 1; i < group.size(); ++i) {
            for (size_t j = 0; j < i; ++j) {
                if (EdgesSemanticallyEqual(graph.edges[group[j]], graph.edges[group[i]])) {
                    // detail 指向保留的那条，作者只需删掉 subject
                    report->AddWarning("DUPLICATE_EDGE", graph.edges[group[i]].id,
                                       graph.edges[group[j]].id);
                    break;
                }
            }
        }
    }
}

// 阶段四：被锁住的选项必须给出锁定原因
// guard 可能为假时该选项对玩家可见但不可选，没有 locked_hint 就只剩一个点不动的灰条
void CheckLockedHints(const Graph &graph, ValidationReport *report) {
    for (size_t i = 0; i < graph.edges.size(); ++i) {
        const Edge &edge = graph.edges[i];
        if (edge.mode != "choice") {
            continue;
        }
        if (IsLiteralTrue(edge.guard)) {
            continue;  // 永不锁定，不需要提示
        }
        if (edge.locked_hint.empty()) {
            report->AddWarning("LOCKED_WITHOUT_HINT", edge.id, edge.label);
        }
    }
}

// 阶段四：指回入口节点的边
// entry_node_id 是流程起点，运行中回到起点意味着流程重开。转换器常用"把无出口的
// 节点重连到入口"来兜底，这会在入口处形成死循环，玩家永远走不到结局。
// 静态上无法断言一定走不到结局（别的分支可能通），所以只告警，detail 给出回边的来源。
void CheckEntryCycle(const Graph &graph, ValidationReport *report) {
    if (graph.entry_node_id.empty()) {
        return;
    }
    for (size_t i = 0; i < graph.edges.size(); ++i) {
        const Edge &edge = graph.edges[i];
        if (edge.target_id == graph.entry_node_id) {
            report->AddWarning("ENTRY_NODE_CYCLE", edge.id, edge.source_id);
        }
    }
}

} // namespace

bool ValidationReport::HasError() const {
    for (size_t i = 0; i < issues.size(); ++i) {
        if (issues[i].error) {
            return true;
        }
    }
    return false;
}

void ValidationReport::AddError(const std::string &code, const std::string &subject,
                                const std::string &detail) {
    ValidationIssue issue;
    issue.code = code;
    issue.subject = subject;
    issue.detail = detail;
    issue.error = true;
    issues.push_back(issue);
}

void ValidationReport::AddWarning(const std::string &code, const std::string &subject,
                                  const std::string &detail) {
    ValidationIssue issue;
    issue.code = code;
    issue.subject = subject;
    issue.detail = detail;
    issue.error = false;
    issues.push_back(issue);
}

ValidationReport ValidateGraph(const Graph &graph) {
    ValidationReport report;
    // 文档级检查：剧本版本号必须与核心契约一致
    if (!graph.version.empty() && graph.version != kExpectedVersion) {
        report.AddError("VERSION_MISMATCH", "version", graph.version);
    }
    // 第一段：入口与引用完整性
    CheckEntryAndNodes(graph, &report);
    CheckGlobalFallback(graph, &report);
    CheckEdges(graph, &report);
    CheckEndingRules(graph, &report);
    // 第二段：可达性与非终结节点出口
    CheckReachability(graph, &report);
    // 第三段：router 的分流确定性
    CheckRouters(graph, &report);
    // 第四段：出边确定性与选项可玩性（结构合法但玩家会直接看到/踩到的问题）
    CheckAutoDeterminism(graph, &report);
    CheckChoiceLabels(graph, &report);
    CheckDuplicateEdges(graph, &report);
    CheckLockedHints(graph, &report);
    CheckEntryCycle(graph, &report);
    return report;
}
