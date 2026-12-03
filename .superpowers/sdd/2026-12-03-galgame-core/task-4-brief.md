## 任务 4：图数据结构与剧本加载器

**文件：**
- 创建：`source/core/graph.h`、`source/core/graph.cpp`
- 创建：`tests/test_loader.cpp`；修改：`tests/CMakeLists.txt`

**Interfaces：**

```cpp
struct Node { std::string id, kind, content_raw, fallback_target_id, ending_id;
              std::vector<Effect> entry_effects; };
struct Edge { std::string id, source_id, target_id, mode, label, locked_hint;
              int priority; size_t decl_index;
              const Guard* guard; const Guard* visibility_guard; std::vector<Effect> effects; };
struct EndingRule { std::string ending_id; int priority; size_t decl_index; const Guard* guard; };
struct Graph { std::map<std::string,Node> nodes; std::vector<Edge> edges;
               std::string entry_node_id, global_fallback_target_id;
               std::vector<EndingRule> endings; SymbolTable symbols; };
Status LoadGraph(const std::string& json_text, Graph& out);   // 不抛异常，使用 json::parse(...,false)
```

`SymbolTable`：`std::set<std::string> flags, collections; std::map<std::string,Value> vars;`。`content` 原样保存为序列化字符串，核心不解析。

- [ ] **步骤 1：编写失败的测试** `tests/test_loader.cpp`

```cpp
TEST(loader_parses_minimal_graph) // 1 个 presentation 节点 + 1 条 auto 边 + declarations 可加载
TEST(loader_preserves_opaque_content_verbatim) { // content 对象序列化字符串与输入逐字节一致（核心不解析）
TEST(loader_returns_error_on_malformed_json) { // 非法 JSON 返回 Status::InvalidGraph
TEST(loader_rejects_duplicate_ids) { // 重复 node.id / edge.id 返回 Status::InvalidGraph（审查重点）
TEST(loader_decl_index_follows_declaration_order) { // edges/endings 的 decl_index == 数组下标
TEST(loader_missing_optional_fields_default) { // 缺 fallback_target_id/guard/effects 时使用空值
```

- [ ] **步骤 2：运行测试验证失败**：预期编译失败（`graph.h` 缺失）。

- [ ] **步骤 3：实现**

用 `json::parse(content, nullptr, false)`；`is_discarded()` → `InvalidGraph`。`Guard` 用 `std::unique_ptr` 持有后把裸指针存入 `Edge`（`Graph` 内 `std::vector<std::unique_ptr<Guard>> guard_pool_` 保活；实现时把该成员加入 `Graph` 定义）。重复 id 必须先扫一遍再建 map。`decl_index` 用数组下标赋值。

- [ ] **步骤 4：运行测试验证通过**：预期 6 个新测试 PASS。

- [ ] **步骤 5：Commit**：`git commit -m "feat: graph data and script loader"`（非 git 则记录跳过）。

---

