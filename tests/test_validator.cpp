// test_validator.cpp —— T5 M3 静态图合法性校验器测试
#include "test_harness.h"
#include "core/graph.h"
#include "core/validator.h"

#include <memory>
#include <string>
#include <vector>

namespace {

// 查找指定 code 的第一条问题；不存在时返回空指针
const ValidationIssue *FindIssue(const ValidationReport &report, const std::string &code) {
    for (size_t i = 0; i < report.issues.size(); ++i) {
        if (report.issues[i].code == code) {
            return &report.issues[i];
        }
    }
    return nullptr;
}

// 统计指定 code 的问题数量
int CountIssues(const ValidationReport &report, const std::string &code) {
    int count = 0;
    for (size_t i = 0; i < report.issues.size(); ++i) {
        if (report.issues[i].code == code) {
            ++count;
        }
    }
    return count;
}

// 查找 code 与 detail 同时匹配的第一条问题；问题顺序不应影响断言
const ValidationIssue *FindIssueByDetail(const ValidationReport &report,
                                          const std::string &code,
                                          const std::string &detail) {
    for (size_t i = 0; i < report.issues.size(); ++i) {
        if (report.issues[i].code == code && report.issues[i].detail == detail) {
            return &report.issues[i];
        }
    }
    return nullptr;
}

// 是否存在 code 与 detail 同时匹配的问题
bool HasIssueWithDetail(const ValidationReport &report, const std::string &code,
                         const std::string &detail) {
    return FindIssueByDetail(report, code, detail) != nullptr;
}

// 按 id 查找边；找不到时返回空指针
const Edge *FindEdge(const Graph &graph, const std::string &id) {
    for (size_t i = 0; i < graph.edges.size(); ++i) {
        if (graph.edges[i].id == id) {
            return &graph.edges[i];
        }
    }
    return nullptr;
}

// 造一条带未知条件种类的边；guard_id 为空表示条件不带 id
void AddUnknownGuardEdge(Graph *graph, const std::string &edge_id,
                         const std::string &guard_id, const std::string &kind) {
    Edge edge;
    edge.id = edge_id;
    edge.source_id = "n_start";
    edge.target_id = "n_end";
    edge.mode = "auto";
    edge.priority = 0;
    edge.decl_index = graph->edges.size();
    edge.guard = nullptr;
    edge.visibility_guard = nullptr;
    std::unique_ptr<Guard> guard(new Guard());
    guard->id = guard_id;
    guard->kind = kind;
    edge.guard = graph->AdoptGuard(std::move(guard));
    graph->edges.push_back(edge);
}

// 合法剧本：3 个节点全部可达，无死端，无 router，所有引用均已声明
const char *kValidDoc = R"json({
  "version": "3.1",
  "entry_node_id": "n_start",
  "declarations": {
    "flags": ["flag_a"],
    "vars": { "affinity": 0 },
    "collections": ["cg"]
  },
  "nodes": [
    {
      "id": "n_start",
      "kind": "presentation",
      "content": { "text": "你好" },
      "entry_effects": [ { "op": "set_flag", "key": "flag_a", "value": true } ]
    },
    {
      "id": "n_mid",
      "kind": "presentation",
      "content": { "text": "中间" }
    },
    {
      "id": "n_end",
      "kind": "terminal",
      "content": {},
      "ending_id": "end_true"
    }
  ],
  "edges": [
    {
      "id": "e_1",
      "source_id": "n_start",
      "target_id": "n_mid",
      "mode": "choice",
      "label": "继续"
    },
    {
      "id": "e_2",
      "source_id": "n_mid",
      "target_id": "n_end",
      "mode": "auto",
      "guard": {
        "id": "g_1",
        "kind": "cmp",
        "left": { "ns": "flag", "key": "flag_a" },
        "op": "eq",
        "right": { "value": true }
      }
    }
  ],
  "endings": [
    {
      "ending_id": "end_true",
      "priority": 0,
      "guard": {
        "id": "g_end",
        "kind": "cmp",
        "left": { "ns": "var", "key": "affinity" },
        "op": "ge",
        "right": { "value": 0 }
      }
    }
  ]
})json";

} // namespace

TEST(validator_accepts_valid_graph) {
    Graph graph;
    CHECK(LoadGraph(kValidDoc, graph) == Status::Ok);

    const size_t node_count = graph.nodes.size();
    const size_t edge_count = graph.edges.size();
    const size_t guard_count = graph.GuardCount();
    const std::string entry = graph.entry_node_id;

    // 取一条带 cmp 条件的边，逐字段记下条件内容，供校验后比对
    const Edge *edge_before = FindEdge(graph, "e_2");
    CHECK(edge_before != nullptr);
    CHECK(edge_before != nullptr && edge_before->guard != nullptr);
    std::string guard_kind;
    std::string guard_left_ns;
    std::string guard_left_key;
    if (edge_before != nullptr && edge_before->guard != nullptr) {
        guard_kind = edge_before->guard->kind;
        guard_left_ns = edge_before->guard->left.ns;
        guard_left_key = edge_before->guard->left.key;
        // 前提确实是 cmp 条件，比对才有意义
        CHECK(guard_kind == "cmp");
        CHECK(guard_left_ns == "flag");
        CHECK(guard_left_key == "flag_a");
    }

    const ValidationReport report = ValidateGraph(graph);
    // 合法图不得有任何问题，告警同样视为不合格
    CHECK(report.issues.empty());
    CHECK(!report.HasError());

    // 校验器是纯函数：不得改动图、边与条件树
    CHECK(graph.nodes.size() == node_count);
    CHECK(graph.edges.size() == edge_count);
    CHECK(graph.GuardCount() == guard_count);
    CHECK(graph.entry_node_id == entry);

    // 条件树内容逐字段不变：不只是数量相同
    const Edge *edge_after = FindEdge(graph, "e_2");
    CHECK(edge_after != nullptr);
    CHECK(edge_after != nullptr && edge_after->guard != nullptr);
    if (edge_after != nullptr && edge_after->guard != nullptr) {
        CHECK(edge_after->guard->kind == guard_kind);
        CHECK(edge_after->guard->left.ns == guard_left_ns);
        CHECK(edge_after->guard->left.key == guard_left_key);
    }
}

TEST(validator_missing_entry_node) {
    const char *doc = R"json({
      "entry_node_id": "n_ghost",
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_1", "source_id": "n_start", "target_id": "n_end", "mode": "auto" }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    const ValidationIssue *issue = FindIssue(report, "MISSING_ENTRY_NODE");
    CHECK(issue != nullptr);
    if (issue != nullptr) {
        CHECK(issue->error);
        CHECK(issue->subject == "n_ghost");
    }
    CHECK(report.HasError());
}

TEST(validator_invalid_fallback_and_edge_targets) {
    const char *doc = R"json({
      "entry_node_id": "n_a",
      "nodes": [
        {
          "id": "n_a",
          "kind": "presentation",
          "content": {},
          "fallback_target_id": "n_no_fallback"
        },
        { "id": "n_b", "kind": "terminal", "content": {} }
      ],
      "edges": [
        {
          "id": "e_bad_source",
          "source_id": "n_ghost_src",
          "target_id": "n_b",
          "mode": "auto"
        },
        {
          "id": "e_bad_target",
          "source_id": "n_a",
          "target_id": "n_ghost_tgt",
          "mode": "auto"
        }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);

    const ValidationIssue *fallback = FindIssue(report, "INVALID_FALLBACK_TARGET");
    CHECK(fallback != nullptr);
    if (fallback != nullptr) {
        CHECK(fallback->error);
        CHECK(fallback->subject == "n_a");
        CHECK(fallback->detail == "n_no_fallback");
    }

    const ValidationIssue *source = FindIssue(report, "INVALID_EDGE_SOURCE");
    CHECK(source != nullptr);
    if (source != nullptr) {
        CHECK(source->error);
        CHECK(source->subject == "e_bad_source");
        CHECK(source->detail == "n_ghost_src");
    }

    const ValidationIssue *target = FindIssue(report, "INVALID_EDGE_TARGET");
    CHECK(target != nullptr);
    if (target != nullptr) {
        CHECK(target->error);
        CHECK(target->subject == "e_bad_target");
        CHECK(target->detail == "n_ghost_tgt");
    }

    CHECK(report.HasError());
}

TEST(validator_choice_missing_label) {
    const char *doc = R"json({
      "entry_node_id": "n_start",
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        {
          "id": "e_choice",
          "source_id": "n_start",
          "target_id": "n_end",
          "mode": "choice",
          "label": ""
        },
        {
          "id": "e_auto",
          "source_id": "n_start",
          "target_id": "n_end",
          "mode": "auto",
          "label": ""
        }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    // 只有 choice 边要求非空文案，auto 边留空不算缺陷
    CHECK(CountIssues(report, "CHOICE_MISSING_LABEL") == 1);
    const ValidationIssue *issue = FindIssue(report, "CHOICE_MISSING_LABEL");
    CHECK(issue != nullptr);
    if (issue != nullptr) {
        CHECK(issue->error);
        CHECK(issue->subject == "e_choice");
    }
    CHECK(report.HasError());
}

TEST(validator_dead_end_non_terminal) {
    const char *doc = R"json({
      "entry_node_id": "n_start",
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_dead", "kind": "presentation", "content": {} },
        {
          "id": "n_with_fallback",
          "kind": "action",
          "content": {},
          "fallback_target_id": "n_end"
        },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_1", "source_id": "n_start", "target_id": "n_end", "mode": "auto" }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    // terminal 节点与带兜底的节点都不算死端
    CHECK(CountIssues(report, "DEAD_END_NON_TERMINAL") == 1);
    const ValidationIssue *issue = FindIssue(report, "DEAD_END_NON_TERMINAL");
    CHECK(issue != nullptr);
    if (issue != nullptr) {
        CHECK(issue->error);
        CHECK(issue->subject == "n_dead");
    }
    CHECK(report.HasError());
}

TEST(validator_unreachable_node_warning) {
    const char *doc = R"json({
      "entry_node_id": "n_start",
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} },
        { "id": "n_orphan", "kind": "presentation", "content": {} }
      ],
      "edges": [
        { "id": "e_1", "source_id": "n_start", "target_id": "n_end", "mode": "auto" },
        { "id": "e_2", "source_id": "n_orphan", "target_id": "n_end", "mode": "auto" }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    // 不可达只是告警，不阻断
    CHECK(report.issues.size() == 1);
    const ValidationIssue *issue = FindIssue(report, "UNREACHABLE_NODE");
    CHECK(issue != nullptr);
    if (issue != nullptr) {
        CHECK(!issue->error);
        CHECK(issue->subject == "n_orphan");
    }
    CHECK(!report.HasError());
}

// 只有条件出边的 router 缺兜底才告警，无条件 auto 边的 router 不告警
// 注意：进入两个 router 的边用 choice 模式，避免 n_start 上出现两条恒真 auto 边
// （那种形态会被 MULTIPLE_UNCONDITIONAL_AUTO 拦下，与本用例要验证的东西无关）
TEST(validator_router_without_fallback_warning) {
    const char *doc = R"json({
      "entry_node_id": "n_start",
      "declarations": { "flags": ["flag_a"] },
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_conditional", "kind": "router", "content": {} },
        { "id": "n_unconditional", "kind": "router", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_1", "source_id": "n_start", "target_id": "n_conditional", "mode": "auto" },
        {
          "id": "e_2",
          "source_id": "n_conditional",
          "target_id": "n_end",
          "mode": "auto",
          "guard": {
            "id": "g_1",
            "kind": "cmp",
            "left": { "ns": "flag", "key": "flag_a" },
            "op": "eq",
            "right": { "value": true }
          }
        },
        { "id": "e_3", "source_id": "n_unconditional", "target_id": "n_end", "mode": "auto" },
        { "id": "e_4", "source_id": "n_start", "target_id": "n_unconditional", "mode": "choice",
          "label": "去无条件路由" }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    // 只有条件出边的 router 缺兜底才告警，无条件 auto 边的 router 不告警
    CHECK(report.issues.size() == 1);
    const ValidationIssue *issue = FindIssue(report, "ROUTER_WITHOUT_FALLBACK");
    CHECK(issue != nullptr);
    if (issue != nullptr) {
        CHECK(!issue->error);
        CHECK(issue->subject == "n_conditional");
    }
    CHECK(!report.HasError());
}

TEST(validator_undeclared_flag_ref_error) {
    const char *doc = R"json({
      "entry_node_id": "n_start",
      "declarations": {
        "flags": ["flag_ok"],
        "vars": { "affinity": 0 }
      },
      "nodes": [
        {
          "id": "n_start",
          "kind": "presentation",
          "content": {},
          "entry_effects": [ { "op": "set_flag", "key": "flag_missing", "value": true } ]
        },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        {
          "id": "e_1",
          "source_id": "n_start",
          "target_id": "n_end",
          "mode": "auto",
          "guard": {
            "id": "g_ghost",
            "kind": "cmp",
            "left": { "ns": "flag", "key": "flag_ghost" },
            "op": "eq",
            "right": { "value": true }
          },
          "visibility_guard": {
            "id": "g_visibility",
            "kind": "and",
            "children": [
              {
                "id": "g_var_ok",
                "kind": "cmp",
                "left": { "ns": "var", "key": "affinity" },
                "op": "ge",
                "right": { "value": 1 }
              },
              {
                "id": "g_context",
                "kind": "not",
                "child": {
                  "id": "g_context_inner",
                  "kind": "cmp",
                  "left": { "ns": "context", "key": "ctx_free" },
                  "op": "eq",
                  "right": { "value": "x" }
                }
              }
            ]
          },
          "effects": [
            { "op": "set_flag", "key": "flag_ok", "value": true },
            { "op": "set_var", "key": "var_ghost", "value": 1 }
          ]
        }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    // 三处未声明引用：节点 entry_effects、边 guard、边 effects
    // context 命名空间由运行时写入，已声明的 flag/var 也不得误报
    CHECK(CountIssues(report, "UNDECLARED_SYMBOL") == 3);
    CHECK(HasIssueWithDetail(report, "UNDECLARED_SYMBOL", "flag/flag_missing"));
    CHECK(HasIssueWithDetail(report, "UNDECLARED_SYMBOL", "flag/flag_ghost"));
    CHECK(HasIssueWithDetail(report, "UNDECLARED_SYMBOL", "var/var_ghost"));
    CHECK(report.HasError());

    // 条件自带 id 时以条件 id 定位问题
    const ValidationIssue *guard_issue =
        FindIssueByDetail(report, "UNDECLARED_SYMBOL", "flag/flag_ghost");
    CHECK(guard_issue != nullptr);
    if (guard_issue != nullptr) {
        CHECK(guard_issue->error);
        CHECK(guard_issue->subject == "g_ghost");
    }
}

TEST(validator_version_mismatch_error) {
    const char *doc = R"json({
      "version": "3.0",
      "entry_node_id": "n_start",
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_1", "source_id": "n_start", "target_id": "n_end", "mode": "auto" }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    const ValidationIssue *issue = FindIssue(report, "VERSION_MISMATCH");
    CHECK(issue != nullptr);
    if (issue != nullptr) {
        CHECK(issue->error);
        CHECK(issue->subject == "version");
        CHECK(issue->detail == "3.0");
    }
    CHECK(report.HasError());
}

TEST(validator_undeclared_symbol_ns_variants) {
    const char *doc = R"json({
      "entry_node_id": "n_start",
      "declarations": {
        "collections": ["cg_ok"]
      },
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        {
          "id": "e_1",
          "source_id": "n_start",
          "target_id": "n_end",
          "mode": "auto",
          "guard": {
            "id": "g_collection",
            "kind": "contains",
            "collection": { "ns": "collection", "key": "cg_ghost" },
            "item": { "value": "x" }
          },
          "visibility_guard": {
            "id": "g_collection_ok",
            "kind": "contains",
            "collection": { "ns": "collection", "key": "cg_ok" },
            "item": { "value": "x" }
          }
        },
        {
          "id": "e_2",
          "source_id": "n_start",
          "target_id": "n_end",
          "mode": "auto",
          "guard": {
            "id": "g_bad_ns",
            "kind": "cmp",
            "left": { "ns": "flags", "key": "cg_ok" },
            "op": "eq",
            "right": { "value": true }
          }
        }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    // 未声明的集合键被拦截，已声明的集合键不误报
    CHECK(CountIssues(report, "UNDECLARED_SYMBOL") == 1);
    // 未知命名空间同样是非法引用
    CHECK(CountIssues(report, "INVALID_STATE_REF") == 1);
    const ValidationIssue *bad_ns = FindIssue(report, "INVALID_STATE_REF");
    CHECK(bad_ns != nullptr);
    if (bad_ns != nullptr) {
        CHECK(bad_ns->error);
        CHECK(bad_ns->detail == "flags/cg_ok");
    }
    CHECK(report.HasError());
}

TEST(validator_invalid_effect_op_error) {
    const char *doc = R"json({
      "entry_node_id": "n_start",
      "declarations": {
        "flags": ["flag_ok"]
      },
      "nodes": [
        {
          "id": "n_start",
          "kind": "presentation",
          "content": {},
          "entry_effects": [ { "op": "set_item", "key": "flag_ok", "value": true } ]
        },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        {
          "id": "e_1",
          "source_id": "n_start",
          "target_id": "n_end",
          "mode": "auto",
          "effects": [ { "op": "set_context", "key": "ctx_free", "value": 1 } ]
        }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    // 未知 op 被拦截；set_context 的键由运行时写入，不要求声明
    CHECK(CountIssues(report, "INVALID_EFFECT_OP") == 1);
    const ValidationIssue *issue = FindIssue(report, "INVALID_EFFECT_OP");
    CHECK(issue != nullptr);
    if (issue != nullptr) {
        CHECK(issue->error);
        CHECK(issue->subject == "n_start");
        CHECK(issue->detail == "set_item");
    }
    CHECK(CountIssues(report, "UNDECLARED_SYMBOL") == 0);
    CHECK(report.HasError());
}

// 全局兜底目标必须指向存在的节点：悬空引用属于结构性缺陷
TEST(validator_invalid_global_fallback_target) {
    const char *doc = R"json({
      "version": "3.1",
      "entry_node_id": "n_start",
      "global_fallback_target_id": "n_ghost",
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_1", "source_id": "n_start", "target_id": "n_end", "mode": "auto" }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);
    CHECK(graph.global_fallback_target_id == "n_ghost");

    const ValidationReport report = ValidateGraph(graph);
    // 悬空的全局兜底目标必须报错，且不产生其他问题
    CHECK(report.issues.size() == 1);
    const ValidationIssue *issue = FindIssue(report, "INVALID_GLOBAL_FALLBACK_TARGET");
    CHECK(issue != nullptr);
    if (issue != nullptr) {
        CHECK(issue->error);
        CHECK(issue->subject == "global_fallback_target_id");
        CHECK(issue->detail == "n_ghost");
    }
    CHECK(report.HasError());
}

// 未知条件种类不再静默放过：加载器只拦剧本，校验器必须兜底拦截手写条件
TEST(validator_rejects_unknown_guard_kind) {
    Graph graph;
    graph.entry_node_id = "n_start";

    Node start;
    start.id = "n_start";
    start.kind = "presentation";
    graph.nodes["n_start"] = start;

    Node end;
    end.id = "n_end";
    end.kind = "terminal";
    graph.nodes["n_end"] = end;

    AddUnknownGuardEdge(&graph, "e_named", "g_odd", "xor");
    AddUnknownGuardEdge(&graph, "e_unnamed", "", "nand");

    const ValidationReport report = ValidateGraph(graph);
    // 两处未知 kind 都被拦截，不再静默放过
    CHECK(report.issues.size() == 2);
    CHECK(CountIssues(report, "INVALID_GUARD_KIND") == 2);

    // 条件自带 id 时以条件 id 定位问题
    const ValidationIssue *named = FindIssueByDetail(report, "INVALID_GUARD_KIND", "xor");
    CHECK(named != nullptr);
    if (named != nullptr) {
        CHECK(named->error);
        CHECK(named->subject == "g_odd");
    }

    // 条件没有 id 时回退到宿主边 id
    const ValidationIssue *unnamed = FindIssueByDetail(report, "INVALID_GUARD_KIND", "nand");
    CHECK(unnamed != nullptr);
    if (unnamed != nullptr) {
        CHECK(unnamed->error);
        CHECK(unnamed->subject == "e_unnamed");
    }
    CHECK(report.HasError());
}

// ===== 阶段四：出边确定性与选项可玩性 =====

// 同一节点上多条恒真 auto 边：排序键 (-priority, decl_index) 只让声明最早的一条生效，
// 其余永远走不到。节点没有 choice 边时 auto 直接决定去向，属于阻断级缺陷
TEST(validator_multiple_unconditional_auto_error) {
    const char *doc = R"json({
      "version": "3.1",
      "entry_node_id": "n_start",
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_a", "kind": "presentation", "content": {} },
        { "id": "n_b", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_to_a", "source_id": "n_start", "target_id": "n_a", "mode": "auto" },
        { "id": "e_to_b", "source_id": "n_start", "target_id": "n_b", "mode": "auto" },
        { "id": "e_a_end", "source_id": "n_a", "target_id": "n_end", "mode": "auto" },
        { "id": "e_b_end", "source_id": "n_b", "target_id": "n_end", "mode": "auto" }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    CHECK(CountIssues(report, "MULTIPLE_UNCONDITIONAL_AUTO") == 1);
    const ValidationIssue *issue = FindIssue(report, "MULTIPLE_UNCONDITIONAL_AUTO");
    CHECK(issue != nullptr);
    if (issue != nullptr) {
        // 阻断级：静默死边属于结构性缺陷，不能只告警
        CHECK(issue->error);
        CHECK(issue->subject == "n_start");
        // detail 指明保留哪条、废掉几条，作者据此直接删边
        CHECK(issue->detail == "kept=e_to_a dead=1");
    }
    CHECK(report.HasError());
}

// 恒真条件与无条件条件等价：{"kind":"and","children":[]} 也视为恒真
TEST(validator_multiple_unconditional_auto_counts_literal_true) {
    const char *doc = R"json({
      "version": "3.1",
      "entry_node_id": "n_start",
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_a", "kind": "presentation", "content": {} },
        { "id": "n_b", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_to_a", "source_id": "n_start", "target_id": "n_a", "mode": "auto" },
        { "id": "e_to_b", "source_id": "n_start", "target_id": "n_b", "mode": "auto",
          "guard": { "id": "g_true", "kind": "and", "children": [] } },
        { "id": "e_a_end", "source_id": "n_a", "target_id": "n_end", "mode": "auto" },
        { "id": "e_b_end", "source_id": "n_b", "target_id": "n_end", "mode": "auto" }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    CHECK(CountIssues(report, "MULTIPLE_UNCONDITIONAL_AUTO") == 1);
}

// 节点有 choice 边时降为告警：它会先挂起等玩家选择，auto 扇出只在
// 全部选项都不可见时才会触发，属于冗余死边而不是当前可见的路由错误
TEST(validator_multiple_unconditional_auto_warns_when_choices_exist) {
    const char *doc = R"json({
      "version": "3.1",
      "entry_node_id": "n_start",
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_a", "kind": "presentation", "content": {} },
        { "id": "n_b", "kind": "presentation", "content": {} },
        { "id": "n_c", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_to_c", "source_id": "n_start", "target_id": "n_c", "mode": "choice",
          "label": "选择 C" },
        { "id": "e_to_a", "source_id": "n_start", "target_id": "n_a", "mode": "auto" },
        { "id": "e_to_b", "source_id": "n_start", "target_id": "n_b", "mode": "auto" },
        { "id": "e_a_end", "source_id": "n_a", "target_id": "n_end", "mode": "auto" },
        { "id": "e_b_end", "source_id": "n_b", "target_id": "n_end", "mode": "auto" },
        { "id": "e_c_end", "source_id": "n_c", "target_id": "n_end", "mode": "auto" }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    CHECK(CountIssues(report, "MULTIPLE_UNCONDITIONAL_AUTO") == 1);
    const ValidationIssue *issue = FindIssue(report, "MULTIPLE_UNCONDITIONAL_AUTO");
    CHECK(issue != nullptr);
    if (issue != nullptr) {
        CHECK(!issue->error);
        CHECK(issue->subject == "n_start");
    }
    CHECK(!report.HasError());
}

// 只有一条恒真 auto 边时不算缺陷：这是最常见的正常形态
TEST(validator_single_unconditional_auto_is_fine) {
    const char *doc = R"json({
      "version": "3.1",
      "entry_node_id": "n_start",
      "declarations": { "flags": ["flag_a"] },
      "nodes": [
        { "id": "n_start", "kind": "router", "content": {} },
        { "id": "n_a", "kind": "presentation", "content": {} },
        { "id": "n_b", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_to_a", "source_id": "n_start", "target_id": "n_a", "mode": "auto",
          "guard": { "id": "g_a", "kind": "cmp",
                     "left": { "ns": "flag", "key": "flag_a" },
                     "op": "eq", "right": { "value": true } } },
        { "id": "e_to_b", "source_id": "n_start", "target_id": "n_b", "mode": "auto" },
        { "id": "e_a_end", "source_id": "n_a", "target_id": "n_end", "mode": "auto" },
        { "id": "e_b_end", "source_id": "n_b", "target_id": "n_end", "mode": "auto" }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    CHECK(CountIssues(report, "MULTIPLE_UNCONDITIONAL_AUTO") == 0);
}

// 同一节点出现两条同名选项：菜单里会有两条一模一样的条目
// 只报告警——"故意同名、去向不同"是合法设计，由作者确认
TEST(validator_duplicate_choice_label_warning) {
    const char *doc = R"json({
      "version": "3.1",
      "entry_node_id": "n_start",
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_a", "kind": "presentation", "content": {} },
        { "id": "n_b", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_a", "source_id": "n_start", "target_id": "n_a", "mode": "choice",
          "label": "寻找筱原惠" },
        { "id": "e_b", "source_id": "n_start", "target_id": "n_b", "mode": "choice",
          "label": "寻找筱原惠" },
        { "id": "e_a_end", "source_id": "n_a", "target_id": "n_end", "mode": "auto" },
        { "id": "e_b_end", "source_id": "n_b", "target_id": "n_end", "mode": "auto" }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    CHECK(CountIssues(report, "DUPLICATE_CHOICE_LABEL") == 1);
    const ValidationIssue *issue = FindIssue(report, "DUPLICATE_CHOICE_LABEL");
    CHECK(issue != nullptr);
    if (issue != nullptr) {
        CHECK(!issue->error);
        CHECK(issue->subject == "n_start");
        CHECK(issue->detail == "寻找筱原惠 x2");
    }
    CHECK(!report.HasError());
}

// 不同节点上的同名选项互不影响
TEST(validator_duplicate_choice_label_is_per_node) {
    const char *doc = R"json({
      "version": "3.1",
      "entry_node_id": "n_start",
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_a", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_a", "source_id": "n_start", "target_id": "n_a", "mode": "choice",
          "label": "继续" },
        { "id": "e_a_end", "source_id": "n_a", "target_id": "n_end", "mode": "choice",
          "label": "继续" }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    CHECK(CountIssues(report, "DUPLICATE_CHOICE_LABEL") == 0);
}

// 完全重复的边：同源同目标同模式同优先级，且条件与效果也一致
TEST(validator_duplicate_edge_warning) {
    const char *doc = R"json({
      "version": "3.1",
      "entry_node_id": "n_start",
      "declarations": { "flags": ["flag_a"] },
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_1", "source_id": "n_start", "target_id": "n_end", "mode": "auto",
          "guard": { "id": "g_1", "kind": "cmp",
                     "left": { "ns": "flag", "key": "flag_a" },
                     "op": "eq", "right": { "value": true } } },
        { "id": "e_2", "source_id": "n_start", "target_id": "n_end", "mode": "auto",
          "guard": { "id": "g_2", "kind": "cmp",
                     "left": { "ns": "flag", "key": "flag_a" },
                     "op": "eq", "right": { "value": true } } }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    CHECK(CountIssues(report, "DUPLICATE_EDGE") == 1);
    const ValidationIssue *issue = FindIssue(report, "DUPLICATE_EDGE");
    CHECK(issue != nullptr);
    if (issue != nullptr) {
        // 功能上无害，只告警；detail 指向被保留的那条
        CHECK(!issue->error);
        CHECK(issue->subject == "e_2");
        CHECK(issue->detail == "e_1");
    }
    CHECK(!report.HasError());
}

// 条件不同就不是重复边：条件树判等必须逐字段比较，不能只看结构大小
TEST(validator_duplicate_edge_requires_equal_guards) {
    const char *doc = R"json({
      "version": "3.1",
      "entry_node_id": "n_start",
      "declarations": { "flags": ["flag_a", "flag_b"] },
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_1", "source_id": "n_start", "target_id": "n_end", "mode": "auto",
          "guard": { "id": "g_1", "kind": "cmp",
                     "left": { "ns": "flag", "key": "flag_a" },
                     "op": "eq", "right": { "value": true } } },
        { "id": "e_2", "source_id": "n_start", "target_id": "n_end", "mode": "auto",
          "guard": { "id": "g_2", "kind": "cmp",
                     "left": { "ns": "flag", "key": "flag_b" },
                     "op": "eq", "right": { "value": true } } },
        { "id": "e_3", "source_id": "n_start", "target_id": "n_end", "mode": "auto",
          "guard": { "id": "g_3", "kind": "cmp",
                     "left": { "ns": "flag", "key": "flag_a" },
                     "op": "ne", "right": { "value": true } } }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    // 三条边的条件两两不同，都不算重复
    CHECK(CountIssues(report, "DUPLICATE_EDGE") == 0);
}

// 效果不同就不是重复边：沿边应用的状态变更属于边的语义
TEST(validator_duplicate_edge_requires_equal_effects) {
    const char *doc = R"json({
      "version": "3.1",
      "entry_node_id": "n_start",
      "declarations": { "vars": { "counter": 0 } },
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_1", "source_id": "n_start", "target_id": "n_end", "mode": "auto",
          "effects": [ { "op": "add_var", "key": "counter", "value": 1 } ] },
        { "id": "e_2", "source_id": "n_start", "target_id": "n_end", "mode": "auto",
          "effects": [ { "op": "add_var", "key": "counter", "value": 2 } ] }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    CHECK(CountIssues(report, "DUPLICATE_EDGE") == 0);
}

// 可能被锁住的选项必须写 locked_hint，否则玩家看到点不动的灰条却不知为何
TEST(validator_locked_without_hint_warning) {
    const char *doc = R"json({
      "version": "3.1",
      "entry_node_id": "n_start",
      "declarations": { "flags": ["flag_a"] },
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_locked", "source_id": "n_start", "target_id": "n_end", "mode": "choice",
          "label": "寻找筱原惠",
          "guard": { "id": "g_1", "kind": "cmp",
                     "left": { "ns": "flag", "key": "flag_a" },
                     "op": "eq", "right": { "value": true } } },
        { "id": "e_hinted", "source_id": "n_start", "target_id": "n_end", "mode": "choice",
          "label": "寻找伊吹凉子", "locked_hint": "好感度不足",
          "guard": { "id": "g_2", "kind": "cmp",
                     "left": { "ns": "flag", "key": "flag_a" },
                     "op": "ne", "right": { "value": true } } },
        { "id": "e_free", "source_id": "n_start", "target_id": "n_end", "mode": "choice",
          "label": "回家" }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    // 只有"有条件且没写提示"的那条告警；恒真与无条件选项永不锁定，不需要提示
    CHECK(CountIssues(report, "LOCKED_WITHOUT_HINT") == 1);
    const ValidationIssue *issue = FindIssue(report, "LOCKED_WITHOUT_HINT");
    CHECK(issue != nullptr);
    if (issue != nullptr) {
        CHECK(!issue->error);
        CHECK(issue->subject == "e_locked");
        CHECK(issue->detail == "寻找筱原惠");
    }
    CHECK(!report.HasError());
}

// auto 边不受 locked_hint 约束：它不会出现在选项列表里
TEST(validator_locked_without_hint_ignores_auto_edges) {
    const char *doc = R"json({
      "version": "3.1",
      "entry_node_id": "n_start",
      "declarations": { "flags": ["flag_a"] },
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_auto", "source_id": "n_start", "target_id": "n_end", "mode": "auto",
          "guard": { "id": "g_1", "kind": "cmp",
                     "left": { "ns": "flag", "key": "flag_a" },
                     "op": "eq", "right": { "value": true } } }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    CHECK(CountIssues(report, "LOCKED_WITHOUT_HINT") == 0);
}

// 指回入口节点的边：运行中回到起点等于流程重开，几乎总是转换器的兜底重连造成的
TEST(validator_entry_cycle_warning) {
    const char *doc = R"json({
      "version": "3.1",
      "entry_node_id": "n_start",
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_mid", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_go", "source_id": "n_start", "target_id": "n_mid", "mode": "auto" },
        { "id": "e_back", "source_id": "n_mid", "target_id": "n_start", "mode": "auto" },
        { "id": "e_fin", "source_id": "n_mid", "target_id": "n_end", "mode": "auto",
          "priority": -1 }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    CHECK(CountIssues(report, "ENTRY_NODE_CYCLE") == 1);
    const ValidationIssue *issue = FindIssue(report, "ENTRY_NODE_CYCLE");
    CHECK(issue != nullptr);
    if (issue != nullptr) {
        // 只告警：别的分支可能通向结局，静态上不能断言一定死循环
        CHECK(!issue->error);
        CHECK(issue->subject == "e_back");
        CHECK(issue->detail == "n_mid");
    }
}

// 没有指回入口的边就不告警
TEST(validator_no_entry_cycle_on_linear_graph) {
    const char *doc = R"json({
      "version": "3.1",
      "entry_node_id": "n_start",
      "nodes": [
        { "id": "n_start", "kind": "presentation", "content": {} },
        { "id": "n_mid", "kind": "presentation", "content": {} },
        { "id": "n_end", "kind": "terminal", "content": {} }
      ],
      "edges": [
        { "id": "e_1", "source_id": "n_start", "target_id": "n_mid", "mode": "auto" },
        { "id": "e_2", "source_id": "n_mid", "target_id": "n_end", "mode": "auto" }
      ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const ValidationReport report = ValidateGraph(graph);
    CHECK(CountIssues(report, "ENTRY_NODE_CYCLE") == 0);
}
