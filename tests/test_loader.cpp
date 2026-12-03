// test_loader.cpp —— T4 剧本图加载器测试
#include "test_harness.h"
#include "core/graph.h"
#include "core/guard.h"
#include "core/state.h"

#include <json.hpp>

#include <map>
#include <string>
#include <vector>

namespace {

// 查找节点；找不到时返回空指针，避免 map::at 在禁用异常的环境里直接终止进程
const Node *FindNode(const Graph &graph, const std::string &id) {
    std::map<std::string, Node>::const_iterator it = graph.nodes.find(id);
    if (it == graph.nodes.end()) {
        return nullptr;
    }
    return &it->second;
}

// 最小剧本：1 个 presentation 节点 + 1 条 auto 边 + 声明表
const char *kMinimalDoc = R"json({
  "version": "3.1",
  "entry_node_id": "n_start",
  "global_fallback_target_id": "n_bad_end",
  "declarations": {
    "flags": ["flag_a"],
    "vars": { "affinity": 0 },
    "collections": ["cg"]
  },
  "nodes": [
    {
      "id": "n_start",
      "kind": "presentation",
      "content": { "speaker": "铃", "text": "你好" },
      "entry_effects": [ { "op": "set_flag", "key": "flag_a", "value": true } ],
      "fallback_target_id": null,
      "ending_id": null
    }
  ],
  "edges": [
    {
      "id": "e_1",
      "source_id": "n_start",
      "target_id": "n_next",
      "mode": "auto",
      "priority": 3,
      "label": "",
      "locked_hint": "",
      "guard": {
        "id": "g_1",
        "kind": "cmp",
        "left": { "ns": "flag", "key": "flag_a" },
        "op": "eq",
        "right": { "value": true }
      },
      "visibility_guard": {
        "id": "g_2",
        "kind": "and",
        "children": [
          {
            "id": "g_2a",
            "kind": "cmp",
            "left": { "ns": "var", "key": "affinity" },
            "op": "ge",
            "right": { "is_ref": true, "ref": { "ns": "var", "key": "affinity" } }
          },
          {
            "id": "g_2b",
            "kind": "not",
            "child": {
              "id": "g_2c",
              "kind": "cmp",
              "left": { "ns": "flag", "key": "flag_a" },
              "op": "ne",
              "right": { "value": false }
            }
          }
        ]
      },
      "effects": []
    }
  ],
  "endings": []
})json";

// 断言最小剧本的节点部分
void CheckMinimalNode(const Graph &graph) {
    const Node *node = FindNode(graph, "n_start");
    CHECK(node != nullptr);
    if (node == nullptr) {
        return;
    }
    CHECK(node->id == "n_start");
    CHECK(node->kind == "presentation");
    // 显式 null 的可选字段退化为空值
    CHECK(node->fallback_target_id.empty());
    CHECK(node->ending_id.empty());
    CHECK(node->entry_effects.size() == 1);
    if (node->entry_effects.size() == 1) {
        const Effect &effect = node->entry_effects[0];
        CHECK(effect.op == "set_flag");
        CHECK(effect.key == "flag_a");
        CHECK(effect.value.type == Value::Type::Bool);
        CHECK(effect.value.b == true);
    }
}

// 断言最小剧本的边与 guard 树
void CheckMinimalEdge(const Graph &graph) {
    CHECK(graph.edges.size() == 1);
    if (graph.edges.size() != 1) {
        return;
    }
    const Edge &edge = graph.edges[0];
    CHECK(edge.id == "e_1");
    CHECK(edge.source_id == "n_start");
    CHECK(edge.target_id == "n_next");
    CHECK(edge.mode == "auto");
    CHECK(edge.priority == 3);
    CHECK(edge.decl_index == 0);
    CHECK(edge.effects.empty());
    // guard 树由图托管，裸指针必须指向池内对象
    CHECK(edge.guard != nullptr);
    if (edge.guard != nullptr) {
        CHECK(edge.guard->id == "g_1");
        CHECK(edge.guard->kind == "cmp");
        CHECK(edge.guard->left.ns == "flag");
        CHECK(edge.guard->left.key == "flag_a");
        CHECK(edge.guard->cmp == CompareOp::Eq);
        CHECK(edge.guard->right.is_ref == false);
        CHECK(edge.guard->right.constant.type == Value::Type::Bool);
        CHECK(edge.guard->right.constant.b == true);
    }
    // 可见性 guard 是 and 树：子节点各自独立托管，地址互不相同
    CHECK(edge.visibility_guard != nullptr);
    if (edge.visibility_guard != nullptr) {
        const Guard *root = edge.visibility_guard;
        CHECK(root->kind == "and");
        CHECK(root->children.size() == 2);
        if (root->children.size() == 2) {
            CHECK(root->children[0]->id == "g_2a");
            CHECK(root->children[1]->id == "g_2b");
            CHECK(root->children[0] != root->children[1]);
            CHECK(root->children[0]->cmp == CompareOp::Ge);
            CHECK(root->children[0]->right.is_ref == true);
            CHECK(root->children[0]->right.ref.ns == "var");
            CHECK(root->children[0]->right.ref.key == "affinity");
            CHECK(root->children[1]->kind == "not");
            CHECK(root->children[1]->child != nullptr);
            if (root->children[1]->child != nullptr) {
                CHECK(root->children[1]->child->id == "g_2c");
                CHECK(root->children[1]->child->cmp == CompareOp::Ne);
            }
        }
    }
    // 池内共 5 个 guard 节点（g_1 / g_2 / g_2a / g_2b / g_2c）
    CHECK(graph.GuardCount() == 5);
}

// 断言最小剧本的声明表：flag/集合是键集合，变量带默认值
void CheckMinimalSymbols(const Graph &graph) {
    CHECK(graph.symbols.flags.size() == 1);
    CHECK(graph.symbols.flags.count("flag_a") == 1);
    CHECK(graph.symbols.collections.size() == 1);
    CHECK(graph.symbols.collections.count("cg") == 1);
    CHECK(graph.symbols.vars.size() == 1);
    CHECK(graph.symbols.vars.count("affinity") == 1);
    if (graph.symbols.vars.count("affinity") == 1) {
        const Value &value = graph.symbols.vars.find("affinity")->second;
        CHECK(value.type == Value::Type::Number);
        CHECK(value.num == 0.0);
    }
}

TEST(loader_parses_minimal_graph) {
    Graph graph;
    CHECK(LoadGraph(kMinimalDoc, graph) == Status::Ok);

    CHECK(graph.entry_node_id == "n_start");
    CHECK(graph.global_fallback_target_id == "n_bad_end");
    CHECK(graph.nodes.size() == 1);

    CheckMinimalNode(graph);
    CheckMinimalEdge(graph);
    CheckMinimalSymbols(graph);
}

// 断言 content 重新解析后与输入语义等价：嵌套结构、数组、未知键都原样保留
void CheckContentSemantics(const std::string &content_raw, const std::string &content_source) {
    const nlohmann::json expected = nlohmann::json::parse(content_source, nullptr, false);
    const nlohmann::json actual = nlohmann::json::parse(content_raw, nullptr, false);
    CHECK(!expected.is_discarded());
    CHECK(!actual.is_discarded());
    CHECK(actual == expected);

    CHECK(actual.is_object());
    if (actual.is_object() && actual.contains("a")) {
        const nlohmann::json &nested = actual["a"];
        CHECK(nested.is_object());
        if (nested.is_object() && nested.contains("nested")) {
            const nlohmann::json &items = nested["nested"];
            CHECK(items.is_array());
            CHECK(items.size() == 3);
            if (items.is_array() && items.size() == 3 && items[2].is_object() &&
                items[2].contains("deep")) {
                CHECK(items[2]["deep"].get<std::string>() == "值");
            }
        }
    }
    CHECK(actual.contains("unknown_key"));
    if (actual.contains("unknown_key")) {
        CHECK(actual["unknown_key"].get<bool>() == true);
    }
}

// 断言 content 的键序与输入一致：非字母序的 z 仍在 a 之前，未知键位置也不变
void CheckContentKeyOrder(const std::string &content_raw) {
    const nlohmann::ordered_json ordered =
        nlohmann::ordered_json::parse(content_raw, nullptr, false);
    CHECK(!ordered.is_discarded());
    if (!ordered.is_discarded() && ordered.is_object()) {
        std::vector<std::string> keys;
        for (nlohmann::ordered_json::const_iterator it = ordered.begin(); it != ordered.end();
             ++it) {
            keys.push_back(it.key());
        }
        CHECK(keys.size() == 4);
        if (keys.size() == 4) {
            CHECK(keys[0] == "z");
            CHECK(keys[1] == "a");
            CHECK(keys[2] == "unknown_key");
            CHECK(keys[3] == "esc");
        }
    }
    const size_t z_pos = content_raw.find("\"z\"");
    const size_t a_pos = content_raw.find("\"a\"");
    CHECK(z_pos != std::string::npos);
    CHECK(a_pos != std::string::npos);
    CHECK(z_pos < a_pos);
}

// 断言 content 内出现重复键时按解析语义合并：不报错也不丢字段
void CheckContentDuplicateKeys() {
    const std::string dup_doc =
        "{\"nodes\":[{\"id\":\"n2\",\"kind\":\"presentation\",\"content\":{\"a\":1,\"b\":2,\"a\":3}}]}";
    Graph dup_graph;
    CHECK(LoadGraph(dup_doc, dup_graph) == Status::Ok);
    const Node *dup_node = FindNode(dup_graph, "n2");
    CHECK(dup_node != nullptr);
    if (dup_node == nullptr) {
        return;
    }
    const nlohmann::json dup_actual =
        nlohmann::json::parse(dup_node->content_raw, nullptr, false);
    CHECK(!dup_actual.is_discarded());
    CHECK(dup_actual.is_object());
    CHECK(dup_actual.size() == 2);
    if (dup_actual.is_object() && dup_actual.contains("a") && dup_actual.contains("b")) {
        CHECK(dup_actual["a"].get<int>() == 3);  // 后出现的同名字段覆盖先出现的
        CHECK(dup_actual["b"].get<int>() == 2);  // 其余字段不丢
    }
}

} // namespace

TEST(loader_preserves_opaque_content_semantically) {
    // content 内含嵌套结构、数组、未知键与转义字符：语义必须等价且键序保持
    const std::string content_source =
        R"json({"z":1,"a":{"nested":[1,2,{"deep":"值"}]},"unknown_key":true,"esc":"引号\"与换行\n"})json";
    const std::string doc =
        std::string("{\"nodes\":[{\"id\":\"n1\",\"kind\":\"presentation\",\"content\":") +
        content_source + "}]}";

    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const Node *node = FindNode(graph, "n1");
    CHECK(node != nullptr);
    if (node == nullptr) {
        return;
    }
    CHECK(!node->content_raw.empty());

    CheckContentSemantics(node->content_raw, content_source);
    CheckContentKeyOrder(node->content_raw);
    CheckContentDuplicateKeys();
}

TEST(loader_returns_error_on_malformed_json) {
    Graph graph;
    CHECK(LoadGraph("{\"nodes\": [", graph) == Status::InvalidGraph);
    CHECK(LoadGraph("not json at all", graph) == Status::InvalidGraph);
    CHECK(LoadGraph("", graph) == Status::InvalidGraph);
    // 语法正确但顶层不是对象，同样不是合法的剧本图
    CHECK(LoadGraph("[1, 2, 3]", graph) == Status::InvalidGraph);
    // 失败时不得污染 out
    CHECK(graph.nodes.empty());
    CHECK(graph.edges.empty());
}

// 节点类型与边模式必须是规格枚举，越界一律拒绝
TEST(loader_rejects_invalid_enums) {
    const char *bad_kind = R"json({
  "nodes": [ { "id": "n1", "kind": "dialogue" } ]
})json";
    Graph kind_graph;
    CHECK(LoadGraph(bad_kind, kind_graph) == Status::InvalidGraph);
    CHECK(kind_graph.nodes.empty());

    const char *bad_mode = R"json({
  "nodes": [ { "id": "n1", "kind": "presentation" } ],
  "edges": [ { "id": "e1", "source_id": "n1", "target_id": "n1", "mode": "jump" } ]
})json";
    Graph mode_graph;
    CHECK(LoadGraph(bad_mode, mode_graph) == Status::InvalidGraph);
    CHECK(mode_graph.edges.empty());

    // 规格枚举内的取值正常加载
    const char *good = R"json({
  "nodes": [ { "id": "n1", "kind": "terminal" } ],
  "edges": [ { "id": "e1", "source_id": "n1", "target_id": "n1", "mode": "choice" } ]
})json";
    Graph good_graph;
    CHECK(LoadGraph(good, good_graph) == Status::Ok);
    CHECK(good_graph.edges.size() == 1);
}

TEST(loader_rejects_duplicate_ids) {
    const char *dup_nodes = R"json({
  "nodes": [
    { "id": "n1", "kind": "presentation" },
    { "id": "n1", "kind": "presentation" }
  ]
})json";
    Graph node_graph;
    CHECK(LoadGraph(dup_nodes, node_graph) == Status::InvalidGraph);
    CHECK(node_graph.nodes.empty());

    const char *dup_edges = R"json({
  "nodes": [ { "id": "n1", "kind": "presentation" } ],
  "edges": [
    { "id": "e1", "source_id": "n1", "target_id": "n1", "mode": "auto" },
    { "id": "e1", "source_id": "n1", "target_id": "n1", "mode": "auto" }
  ]
})json";
    Graph edge_graph;
    CHECK(LoadGraph(dup_edges, edge_graph) == Status::InvalidGraph);
    CHECK(edge_graph.edges.empty());

    // 对照组：id 互不相同才允许加载
    const char *unique_ids = R"json({
  "nodes": [ { "id": "n1", "kind": "presentation" } ],
  "edges": [ { "id": "e1", "source_id": "n1", "target_id": "n1", "mode": "auto" } ]
})json";
    Graph ok_graph;
    CHECK(LoadGraph(unique_ids, ok_graph) == Status::Ok);
    CHECK(ok_graph.nodes.size() == 1);
    CHECK(ok_graph.edges.size() == 1);
}

TEST(loader_rejects_non_string_version) {
    // version 必须是字符串：数值写法不是合法的剧本版本号
    const char *doc = R"json({
      "version": 3,
      "nodes": [ { "id": "n1", "kind": "presentation" } ]
    })json";
    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::InvalidGraph);
    // 失败时不得污染 out
    CHECK(graph.version.empty());
    CHECK(graph.nodes.empty());
}

TEST(loader_decl_index_follows_declaration_order) {
    // JSON 里写的 decl_index 一律忽略：核心只认声明数组的下标
    const char *doc = R"json({
  "nodes": [ { "id": "n1", "kind": "router" } ],
  "edges": [
    { "id": "e0", "source_id": "n1", "target_id": "n1", "mode": "auto", "decl_index": 99 },
    { "id": "e1", "source_id": "n1", "target_id": "n1", "mode": "auto" },
    { "id": "e2", "source_id": "n1", "target_id": "n1", "mode": "auto" }
  ],
  "endings": [
    { "ending_id": "end_a", "priority": 2, "decl_index": 42 },
    { "ending_id": "end_b" }
  ]
})json";

    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    CHECK(graph.edges.size() == 3);
    if (graph.edges.size() == 3) {
        CHECK(graph.edges[0].decl_index == 0);
        CHECK(graph.edges[1].decl_index == 1);
        CHECK(graph.edges[2].decl_index == 2);
    }
    CHECK(graph.endings.size() == 2);
    if (graph.endings.size() == 2) {
        CHECK(graph.endings[0].decl_index == 0);
        CHECK(graph.endings[1].decl_index == 1);
        CHECK(graph.endings[0].priority == 2);
        CHECK(graph.endings[1].priority == 0);
    }
}

TEST(loader_missing_optional_fields_default) {
    const char *doc = R"json({
  "nodes": [ { "id": "n1", "kind": "presentation" } ],
  "edges": [ { "id": "e1", "source_id": "n1", "target_id": "n2", "mode": "auto" } ],
  "endings": [ { "ending_id": "end_a" } ]
})json";

    Graph graph;
    CHECK(LoadGraph(doc, graph) == Status::Ok);

    const Node *node = FindNode(graph, "n1");
    CHECK(node != nullptr);
    if (node != nullptr) {
        CHECK(node->content_raw.empty());
        CHECK(node->fallback_target_id.empty());
        CHECK(node->ending_id.empty());
        CHECK(node->entry_effects.empty());
    }

    CHECK(graph.edges.size() == 1);
    if (graph.edges.size() == 1) {
        const Edge &edge = graph.edges[0];
        CHECK(edge.guard == nullptr);
        CHECK(edge.visibility_guard == nullptr);
        CHECK(edge.effects.empty());
        CHECK(edge.label.empty());
        CHECK(edge.locked_hint.empty());
        CHECK(edge.priority == 0);
        CHECK(edge.decl_index == 0);
    }

    CHECK(graph.endings.size() == 1);
    if (graph.endings.size() == 1) {
        CHECK(graph.endings[0].guard == nullptr);
        CHECK(graph.endings[0].priority == 0);
        CHECK(graph.endings[0].decl_index == 0);
    }

    // 顶层可选字段缺省为空
    CHECK(graph.entry_node_id.empty());
    CHECK(graph.global_fallback_target_id.empty());
    // 声明表缺省为空
    CHECK(graph.symbols.flags.empty());
    CHECK(graph.symbols.collections.empty());
    CHECK(graph.symbols.vars.empty());
    CHECK(graph.GuardCount() == 0);
}

// 使用处没写 default_value 时，必须取 declarations 声明的变量默认值
const char *kVarDefaultScript = R"json({
  "version": "3.1",
  "entry_node_id": "n_p",
  "declarations": { "vars": { "affinity": 5 } },
  "nodes": [
    { "id": "n_p", "kind": "presentation", "content": { "text": "P" } },
    { "id": "n_e", "kind": "terminal", "ending_id": "end_p" }
  ],
  "edges": [
    { "id": "e_1", "source_id": "n_p", "target_id": "n_e", "mode": "auto",
      "guard": { "id": "g_aff", "kind": "cmp",
                 "left": { "ns": "var", "key": "affinity" }, "op": "eq",
                 "right": { "is_ref": false, "value": 5 } } }
  ]
})json";

// declarations 的变量默认值必须回填到 guard 里的 var 引用（否则空状态下求值恒 false）
TEST(loader_backfills_var_default_from_declarations) {
    Graph graph;
    CHECK(LoadGraph(kVarDefaultScript, graph) == Status::Ok);
    CHECK(graph.symbols.vars.count("affinity") == 1);
    CHECK(graph.edges.size() == 1);
    CHECK(graph.edges[0].guard != nullptr);

    const State empty;
    bool matched = false;
    CHECK(EvaluateGuard(graph.edges[0].guard, empty, matched, nullptr) == Status::Ok);
    CHECK(matched);
}
