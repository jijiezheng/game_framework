// test_validator.cpp —— T5 M3 静态图合法性校验器测试
#include "test_harness.h"
#include "core/graph.h"
#include "core/validator.h"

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

    const ValidationReport report = ValidateGraph(graph);
    // 合法图不得有任何问题，告警同样视为不合格
    CHECK(report.issues.empty());
    CHECK(!report.HasError());

    // 校验器是纯函数：不得改动图、边与条件树
    CHECK(graph.nodes.size() == node_count);
    CHECK(graph.edges.size() == edge_count);
    CHECK(graph.GuardCount() == guard_count);
    CHECK(graph.entry_node_id == entry);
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
        { "id": "e_4", "source_id": "n_start", "target_id": "n_unconditional", "mode": "auto" }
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
