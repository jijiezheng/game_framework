// graph.h —— T4 图数据结构与剧本加载器：把 v3.1 剧本 JSON 转成核心可用的 Graph
#pragma once
#include "types.h"
#include <cstddef>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

// 符号表：剧本 declarations 声明的合法键空间
// flags/collections 是集合键，vars 是变量键及其默认值；context 命名空间由运行时写入，不在此声明
struct SymbolTable {
    std::set<std::string> flags;
    std::set<std::string> collections;
    std::map<std::string, Value> vars;
};

// 节点：content_raw 是 content 的透传文本，语义等价且键序与输入一致，核心不解析其结构
struct Node {
    std::string id;
    std::string kind;         // presentation / router / action / terminal
    std::string content_raw;  // content 的透传文本（不透明）
    std::string fallback_target_id;
    std::string ending_id;
    std::vector<Effect> entry_effects;
};

// 边：guard 与 visibility_guard 是指向 Graph 内 Guard 池的非拥有指针
struct Edge {
    std::string id;
    std::string source_id;
    std::string target_id;
    std::string mode;         // choice / auto
    std::string label;
    std::string locked_hint;
    int priority;
    size_t decl_index;        // 声明数组下标，与 priority 共同决定出边排序
    const Guard *guard;
    const Guard *visibility_guard;
    std::vector<Effect> effects;
};

// 结局规则：guard 是指向 Graph 内 Guard 池的非拥有指针
struct EndingRule {
    std::string ending_id;
    int priority;
    size_t decl_index;        // 声明数组下标
    const Guard *guard;
};

// 图：剧本图的核心表示
struct Graph {
    std::string version;                // 剧本版本号，由 JSON 的 version 字段读入
    std::map<std::string, Node> nodes;
    std::vector<Edge> edges;
    std::string entry_node_id;
    std::string global_fallback_target_id;
    std::vector<EndingRule> endings;
    SymbolTable symbols;

    // 把一个 Guard 树节点的所有权交给图，返回可长期持有的裸指针
    // 地址在图存活期间保持稳定，Edge/EndingRule 中的指针均指向池内对象
    Guard *AdoptGuard(std::unique_ptr<Guard> guard);

    // 图内已托管的 Guard 树节点数量
    size_t GuardCount() const;

    Graph() = default;
    // 拷贝会让 Edge/EndingRule 中的裸指针指向原图的 Guard 池，禁止拷贝
    Graph(const Graph &) = delete;
    Graph &operator=(const Graph &) = delete;
    Graph(Graph &&) = default;
    Graph &operator=(Graph &&) = default;

  private:
    // Guard 树所有者：唯一持有 Guard 内存，保证非拥有指针的地址稳定
    std::vector<std::unique_ptr<Guard>> guard_pool_;
};

// 从剧本 JSON 文本加载图；失败时 out 保持不变
//
// 剧本格式（v3.1）：
//   { "version": "3.1", "entry_node_id": "...", "global_fallback_target_id": "...",
//     "declarations": { "flags": ["..."], "vars": { "k": 0 }, "collections": ["..."] },
//     "nodes":  [ { "id": "...", "kind": "presentation", "content": <任意>,
//                   "entry_effects": [ {"op":"...","key":"...","value":<任意>} ],
//                   "fallback_target_id": null, "ending_id": null } ],
//     "edges":  [ { "id": "...", "source_id": "...", "target_id": "...",
//                   "mode": "auto", "priority": 0, "label": "...", "locked_hint": "...",
//                   "guard": null, "visibility_guard": null, "effects": [] } ],
//     "endings":[ { "ending_id": "...", "priority": 0, "guard": null } ] }
//
// 加载规则：
//   1. content 透传为序列化文本：语义等价且键序与输入一致，核心不解析；
//   2. decl_index 一律取声明数组下标，JSON 里写的 decl_index 被忽略；
//   3. 缺失或显式 null 的可选字段取空值（空串/0/空容器/空指针）；
//   4. 重复 node.id / edge.id 返回 InvalidGraph，不允许静默覆盖；
//   5. JSON 类型不符、无法表示的比较运算符返回 InvalidGraph，未知 guard kind 返回 UnknownGuardKind；
//   6. node.kind 与 edge.mode 必须取规格冻结的枚举值，其余语义（如键是否已声明）由校验器负责。
Status LoadGraph(const std::string &json_text, Graph &out);
