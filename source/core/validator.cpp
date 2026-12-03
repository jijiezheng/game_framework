// validator.cpp —— M3 静态图合法性校验器实现
#include "validator.h"

#include <map>
#include <queue>
#include <set>
#include <string>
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
    return report;
}
