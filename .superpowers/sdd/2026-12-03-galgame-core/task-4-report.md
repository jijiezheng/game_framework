# 任务 4 报告：图数据结构与剧本加载器

- 状态：**DONE_WITH_CONCERNS**（功能完成、测试全绿；存在需要控制者确认的设计决策，见「疑虑」）
- 提交：`a3d8675 feat: graph data and script loader`（分支 `feature/galgame-core`）
- 基线：`4ee8902 docs: 同步 Guard children 非拥有指针接口裁决`

---

## 1. 实现了什么

### 1.1 `source/core/graph.h`（新建）

按简报逐字给出接口，并按控制者裁决追加 Guard 池：

| 构件 | 内容 |
| --- | --- |
| `SymbolTable` | `std::set<std::string> flags, collections; std::map<std::string,Value> vars;` |
| `Node` | `id, kind, content_raw, fallback_target_id, ending_id, entry_effects` |
| `Edge` | `id, source_id, target_id, mode, label, locked_hint, priority, decl_index, guard, visibility_guard, effects` |
| `EndingRule` | `ending_id, priority, decl_index, guard` |
| `Graph` | `nodes, edges, entry_node_id, global_fallback_target_id, endings, symbols` + **私有 `std::vector<std::unique_ptr<Guard>> guard_pool_`** |
| `LoadGraph` | `Status LoadGraph(const std::string& json_text, Graph& out)` |

关键决定：

- **Guard 树所有权**：`guard_pool_` 为 `Graph` 的**私有**成员（`std::vector<std::unique_ptr<Guard>>`，禁止拷贝/扩容搬移 Guard 本体），对外只暴露
  - `Guard *AdoptGuard(std::unique_ptr<Guard>)`：把节点所有权交给图，返回可长期持有的裸指针；
  - `size_t GuardCount() const`：池内节点数。
  `Edge::guard` / `Edge::visibility_guard` / `EndingRule::guard` 全部指向池内对象，**地址在图存活期间稳定**。
- **拷贝被禁用**：`Graph(const Graph&) = delete`（拷贝会让 `Edge` 中的裸指针指向原图的池，编译期报错优于运行期悬垂）；移动可用，且移动只搬移 `unique_ptr`，Guard 本体地址不变，裸指针依然有效。
- 头文件注释中写明了完整剧本 JSON 契约与 6 条加载规则，供 T5/T6/T8 与剧本作者使用。

### 1.2 `source/core/graph.cpp`（新建）

- **JSON 解析**：`json::parse(text, nullptr, false)` + `is_discarded()` 判定，**全程不使用异常**；所有取值先 `is_string()/is_number()/is_boolean()` 判型再 `get<T>()`，杜绝 nlohmann 的抛异常路径。
- **`content` 逐字节透传**：内置一个只读原文扫描器（`SkipSpace/SkipString/SkipValue/SkipObject/SkipArray/FindMemberRange/CollectElementRanges/FindDocumentRange`），在**输入原文**中定位每个节点 `content` 值的字节区间并存入 `Node.content_raw`。扫描结果会再用 nlohmann 复解析并与 `dump()` 结果比对，一致才采用原文；不一致（病态输入，如转义键名）时退回 `content.dump()`，绝不返回错误内容。
- **重复 id**：节点用 `map::insert` 返回值判定、边用 `std::set` 判定，重复即 `Status::InvalidGraph`（先查重后建表，不允许静默覆盖）。
- **`decl_index`**：一律取声明数组下标，JSON 里写的 `decl_index` 被**忽略**。
- **Guard 树**：递归解析 `and/or/not/cmp/contains`，子节点先入池再挂到父节点；未知 kind 返回 `Status::UnknownGuardKind`。
- **可选字段缺省**：缺失或显式 `null` 一律取空值（空串 / 0 / 空容器 / 空指针）。
- **失败语义**：`LoadGraph` 先在局部 `Graph` 上构建，全部成功才 `out = std::move(graph)`；**失败时 `out` 保持原样**。

### 1.3 `tests/test_loader.cpp`（新建）+ `tests/CMakeLists.txt`（修改）

6 个用例（名称与简报逐字一致）：

| 用例 | 覆盖的业务规则 |
| --- | --- |
| `loader_parses_minimal_graph` | 1 个 presentation 节点 + 1 条 auto 边 + declarations 可加载；entry/global_fallback；entry_effects 的 op/key/value 类型；`decl_index==0`；guard 树结构（cmp / and / not 嵌套）与池归属（`GuardCount()==5`、子节点指针互不相同） |
| `loader_preserves_opaque_content_verbatim` | `content_raw` 与**输入原文**逐字节一致（测试用带换行与空格的非规范写法，重新序列化必然对不上） |
| `loader_returns_error_on_malformed_json` | 截断 JSON / 非 JSON / 空串 / 顶层非对象 → `InvalidGraph`；失败不污染 `out` |
| `loader_rejects_duplicate_ids` | 重复 `node.id`、重复 `edge.id` → `InvalidGraph`；对照组（id 互异）正常加载 |
| `loader_decl_index_follows_declaration_order` | `edges/endings` 的 `decl_index == 数组下标`，JSON 里的 `decl_index`（99 / 42）被忽略 |
| `loader_missing_optional_fields_default` | 缺 `fallback_target_id/ending_id/entry_effects/guard/visibility_guard/effects/label/locked_hint/priority` 与顶层可选字段时全部取空值 |

`tests/CMakeLists.txt`：新增 `test_loader.cpp` 与 `../source/core/graph.cpp`，并把 `../include` 加入 `target_include_directories`（`graph.cpp` 需要 `json.hpp`）。

---

## 2. 测试与结果

构建/运行命令（MSVC 19.44 / Ninja）：

```
cmd /d /c '"H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake -G Ninja -S tests -B tests/build && cmake --build tests/build && tests\build\core_tests.exe'
```

最终结果（完整套件，提交前跑的同一命令）：

```
[PASS] diag_no_subscribers_no_crash
[PASS] diag_reentrant_emit_stops_at_depth_limit
[PASS] diag_subscribers_receive_events
[PASS] guard_and_or_short_circuit
[PASS] guard_bad_ref_propagates_error
[PASS] guard_cmp_bool_flag
[PASS] guard_cmp_numeric_and_string
[PASS] guard_cmp_type_mismatch_is_deterministic
[PASS] guard_contains_collection
[PASS] guard_eval_is_pure
[PASS] guard_not_inverts
[PASS] guard_null_is_true
[PASS] guard_unknown_kind_returns_error
[PASS] loader_decl_index_follows_declaration_order
[PASS] loader_missing_optional_fields_default
[PASS] loader_parses_minimal_graph
[PASS] loader_preserves_opaque_content_verbatim
[PASS] loader_rejects_duplicate_ids
[PASS] loader_returns_error_on_malformed_json
[PASS] state_add_remove_item
[PASS] state_add_var_accumulates
[PASS] state_add_var_on_non_number_returns_error
[PASS] state_apply_does_not_mutate_input
[PASS] state_clone_is_deep
[PASS] state_invalid_ref_returns_error
[PASS] state_query_defaults
[PASS] state_set_flag_and_var_ops
[PASS] state_unsupported_op_returns_error
28 个测试，0 个失败，0 处断言失败
```

- 新增用例 6/6 PASS，原有 22 个用例无回归。
- `cmake --build tests/build --clean-first` 全量重编：**0 warning / 0 error**（MSVC `/W4 /EHs-c- /GR-`）。

---

## 3. TDD 证据

### 3.1 RED（先写测试，确认失败）

先创建 `tests/test_loader.cpp` 并加入 `tests/CMakeLists.txt`（此时 `graph.h` 尚不存在），运行构建：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_loader.cpp.obj
FAILED: [code=2] CMakeFiles/core_tests.dir/test_loader.cpp.obj
F:\ai\game_dev\tests\test_loader.cpp(3): fatal error C1083: 无法打开包括文件: "core/graph.h": No such file or directory
ninja: build stopped: subcommand failed.
```

与简报预期一致：**编译失败（`graph.h` 缺失）**。

### 3.2 GREEN（实现后确认通过）

实现 `graph.h` / `graph.cpp` 后重新构建并运行：

```
ninja: no work to do.
... 28 个测试，0 个失败，0 处断言失败
```

期间出现过一次真实失败并被定位修复：`loader_preserves_opaque_content_verbatim` 首次失败（`LoadGraph` 返回 `InvalidGraph`），排查后确认是**我写的测试 JSON 少了一个 `}`**（节点对象未闭合），加载器判定正确；修正测试数据后转绿。

### 3.3 变异测试（证明断言能因业务规则变化而失败）

每次只改一处实现、跑测试、确认对应用例转红、随即还原：

| 变异 | 结果 |
| --- | --- |
| `ResolveContentRaw` 退化为返回 `content.dump()`（重新序列化） | `loader_preserves_opaque_content_verbatim` FAIL（1 处断言） |
| `Edge::decl_index` 改用 JSON 里写的值 | `loader_decl_index_follows_declaration_order` FAIL（3 处断言） |
| 边的重复 id 检查改为放行 | `loader_rejects_duplicate_ids` FAIL（2 处断言） |
| 节点的重复 id 检查改为放行 | `loader_rejects_duplicate_ids` FAIL（2 处断言） |

四次变异后均已还原，最终提交版本为全绿状态。

---

## 4. 修改文件

| 文件 | 类型 | 说明 |
| --- | --- | --- |
| `source/core/graph.h` | 新建 | 图数据结构、`SymbolTable`、Guard 池、`LoadGraph` 声明与剧本 JSON 契约文档 |
| `source/core/graph.cpp` | 新建 | 原文扫描器 + JSON 字段读取 + 剧本结构解析 + `LoadGraph` 实现（892 行） |
| `tests/test_loader.cpp` | 新建 | 6 个加载器用例 |
| `tests/CMakeLists.txt` | 修改 | 加入 `test_loader.cpp`、`source/core/graph.cpp` 与 `include/` 头文件路径 |

未触碰范围外代码（`types.h` / `state.*` / `guard.*` / `diag.*` / `source/vn.*` 均未修改）。

---

## 5. 自审发现（已修复 / 已确认）

1. **测试数据少一个 `}`**：RED→GREEN 阶段真实暴露，已修正测试 JSON；加载器行为无误。
2. **`Guard::child` 是 `Guard*`（非 const）而 `children` 是 `vector<const Guard*>`**：`ParseGuard` 改为返回 `Guard*`，由调用点隐式转换给 `const Guard*` 字段，避免了 `const_cast`。
3. **注释与实现不符**：`ParseStringSet` 上方的注释误写为「解析声明表」，已改为「解析字符串集合：flags 与 collections 的键列表」。
4. **`Graph` 拷贝语义**：拷贝会让 `Edge` 中的裸指针指向原图的 Guard 池 → 显式 `delete` 拷贝构造/赋值，只保留移动；并在头文件写明原因。
5. **`out` 污染**：初版曾在失败路径上部分写入 `out`；改为「局部构建 + 全部成功后 `std::move` 交付」，失败时 `out` 原样不动（已由 `loader_returns_error_on_malformed_json` 断言）。
6. **nlohmann 抛异常路径**：所有 `get<T>()` 前先判型；`json::parse` 一律用 `allow_exceptions=false`。已核对 `include/json.hpp:7176`：`allow_exceptions=false` 时走 `errored=true` 分支，不调用 `JSON_THROW`，MSVC 与 GCC（Switch `-fno-exceptions`）下都不会 abort。
7. **约束核查**：`source/core/` 无 `throw/try/catch/dynamic_cast/typeid`，无 `<SDL2/*>`、`<switch.h>`；所有注释为中文；最长函数 48 行（限值 50）；C++11 语法（无 `auto` 泛化推断歧义、无 C++14/17 特性）。
8. **临时调试文件**：`H:\tmp\opencode\dbg_*.cpp|exe` 已删除，仓库内无残留。

---

## 6. 疑虑（需控制者确认或知悉）

1. **剧本 JSON 的 guard / effect / 状态引用编码由我定稿（规格未给出）**。规格 §5.1 只写了 `"guard": null`，没有给出条件树与效果的 JSON 形状。我按「C++ 字段名 → snake_case」定了一套并写进 `graph.h` 注释：
   - 状态引用：`{"ns":"flag","key":"flag_a","default_value":false}`（同时兼容规格概念版的 `"namespace"` 写法）；
   - 操作数：`{"is_ref":false,"value":true}` 或 `{"is_ref":true,"ref":{...}}`（常量键同时兼容 `"constant"`；只给 `ref` 未写 `is_ref` 时按引用处理）；
   - 比较运算符：`"eq"/"ne"/"lt"/"le"/"gt"/"ge"`（与 `guard.cpp` 的诊断名一致）；
   - 效果：`{"op":"set_flag","key":"flag_a","value":true}`；
   - guard：`{"id":"...","kind":"and|or|not|cmp|contains","children":[...] / "child":{...} / "left","op","right" / "collection","item"}`；
   - 结局：`{"ending_id":"..."}`（同时兼容规格示例里的 `"id"` 写法）。
   **T5/T6 只消费 C++ `Graph`，不依赖这套编码；但剧本作者与 T8 的示例剧本依赖它，若控制者另有约定需改 `graph.cpp` 的 `ParseStateRef/ParseOperand/ParseCompareOp/ParseGuard`。**
2. **加载器的严格程度可能影响 T5 的测试夹具**：
   - `node.kind` 必须是 `presentation/router/action/terminal`，`edge.mode` 必须是 `choice/auto`，否则 `InvalidGraph`（防止枚举写错后元素静默失效）；
   - `node.id` / `edge.id` / `ending_id` 必须非空；
   - `effect.op`、状态引用 `ns` **不做**校验（分别由 `state.cpp` 的 `UnsupportedEffect` 与 `Query` 的 `InvalidStateRef` 在运行时报错，避免与状态引擎重复定义枚举）；
   - 未知 guard kind 返回 `Status::UnknownGuardKind`（不是 `InvalidGraph`），因为条件树形状依赖 kind，无法构造时只能报未知种类。
   若 T5/T6 的测试 JSON 省略了 `mode` / `kind`，加载会失败——请在后续任务的剧本夹具中始终写全这两个字段，或让控制者裁定放宽。
3. **`graph.cpp` 规模 892 行**，其中约 330 行是「原文扫描器」。这是为满足「`content` 与输入逐字节一致」而写的——`dump()` 会规范化空白与键序，无法逐字节还原。若控制者认为该要求可以放宽为「与输入语义等价」，可删掉扫描器、改用 `content.dump()`，文件可缩到约 550 行；我按裁决保留了逐字节语义。
4. **`Graph` 不可拷贝**：T5/T6/T7 若需要复制整张图（例如做对照图），必须改为移动或深拷贝辅助函数。
5. **Switch 侧尚未纳入构建**：`Makefile` 的 `SOURCES := source` 只编译 `source/*.cpp`，不含 `source/core/*.cpp`；`graph.cpp` 进入 Switch 构建（以及 GCC `-fno-exceptions` 的交叉编译证据）留给 T8。

---

# 修复报告（控制者裁定：疑虑 3 必须处理）

- 修复提交：`7994268 refactor: 用 ordered_json 简化 content 透传`
- 裁定内容：`content` 的透传要求由「逐字节一致」放宽为「**语义等价 + 键序保持**」，改用 `nlohmann::ordered_json` 解析整份文档，删除原文扫描器。
- 修复前基线：`a3d8675`（其间控制者提交了 `b19318e docs: 冻结剧本 JSON 编码约定并放宽 content 透传语义`，见「与新冻结规格的一致性核查」）。

## F1. 改了什么

### F1.1 `source/core/graph.cpp`（906 → 623 行）

1. **删除全部原文扫描器**：`RawRange`、`SkipSpace`、`SkipString`、`SkipValue`、`SkipObject`、`SkipArray`、`KeyMatches`、`FindMemberRange`、`CollectElementRanges`、`FindDocumentRange`、`CollectContentSpans` 及其调用路径全部移除（已用关键字扫描确认零残留）。
2. **整份文档改用 `nlohmann::ordered_json`**：`using json = nlohmann::ordered_json;`。`ordered_json` 的对象是「有序映射」，按插入顺序保存键，序列化时保持输入键序。
3. **`ResolveContentRaw` 简化**：签名由 `(text, spans, index, node)` 改为 `(node)`，实现只剩 `content->dump()`；无 `content` 成员时仍返回空串。
4. **`ParseNodes` 去掉 `text` 参数**（不再需要原文），其余解析逻辑一字未改。
5. **顺带修复一处既有的函数超长违规**：原 `ParseEdges` 实测 **73 行**（超过「单函数 ≤50 行」约束；我在上一轮自审用的长度统计脚本有 bug，漏报了它，本轮用逐字符括号配平重新统计后才发现）。现拆为 `ParseEdgeIdentity` / `ParseEdgeOptions` / `ParseEdgeGuards` 三个小函数，`ParseEdges` 本体降到 28 行，**行为完全不变**（同样的字段、同样的校验、同样的错误码）。

### F1.2 `source/core/graph.h`（100 → 89 行）

- `Node::content_raw` 注释由「content 的原文（不透明透传）」改为「**content 的透传文本（不透明）**」，并在结构体上方写明「**语义等价且键序与输入一致**」。
- 加载规则第 1 条由「content 原样保存为原文文本（逐字节保持输入写法）」改为「**content 透传为序列化文本：语义等价且键序与输入一致**」。
- 全文已无「逐字节」字样（已用关键字扫描确认）。

### F1.3 `tests/test_loader.cpp`（379 → 425 行）

1. **重命名**：`loader_preserves_opaque_content_verbatim` → **`loader_preserves_opaque_content_semantically`**。
2. **断言改为裁决要求的三组**：
   - **语义等价**：把 `content_raw` 重新解析（`nlohmann::json`）后与输入中的 content 对象 `==` 相等；并单独断言嵌套对象、数组（长度 3、末项含 `"deep":"值"`）、未知键 `unknown_key`（布尔 true）、转义字符串 `esc` 都原样保留。
   - **键序保持**：content 选用非字母序的 `{"z":1,"a":{...},"unknown_key":true,"esc":...}`；用 `nlohmann::ordered_json` 重新解析后按键序取出，断言顺序为 `z / a / unknown_key / esc`；并额外断言原文中 `"z"` 的位置早于 `"a"`。
   - **重复键边界**：content 为 `{"a":1,"b":2,"a":3}` 时加载不报错，重新解析后成员数为 2，`a==3`（后出现者覆盖先出现者）、`b==2`（其余字段不丢）。
3. **顺带拆分超长测试函数**：原 `loader_parses_minimal_graph`（84 行）与 `loader_preserves_opaque_content_semantically`（85 行）都超过项目既有测试函数的上限（`test_guard.cpp` 最长 48 行）。现拆出 `CheckMinimalNode` / `CheckMinimalEdge` / `CheckMinimalSymbols` / `CheckContentSemantics` / `CheckContentKeyOrder` / `CheckContentDuplicateKeys` 六个匿名命名空间辅助函数，两个用例本体分别降到 13 行与 18 行。
4. **新增用例 `loader_rejects_invalid_enums`**：显式锁住裁决要求「保持不变」的两条行为——节点 `kind` 与边 `mode` 必须是规格枚举值（越界返回 `InvalidGraph` 且不污染 `out`），枚举内的取值正常加载。

### F1.4 未改动的行为（逐条核对，全部保持）

| 裁决要求保持不变的行为 | 实现位置 | 状态 |
| --- | --- | --- |
| 重复 `node.id` / `edge.id` 返回 `InvalidGraph` | `ParseNodes` 的 `map::insert` 返回值判定、`ParseEdges` 的 `std::set` 判定 | 未变（`loader_rejects_duplicate_ids` PASS） |
| `decl_index` 取数组下标、忽略 JSON 里的值 | `ParseEdges` / `ParseEndings` 中 `decl_index = i` | 未变（`loader_decl_index_follows_declaration_order` PASS） |
| `node.kind` / `edge.mode` 必须是规格枚举 | `IsKnownNodeKind` + `ParseEdgeOptions` 的 mode 判定 | 未变（`loader_rejects_invalid_enums` PASS） |
| `node.id` / `edge.id` / `ending_id` 必须非空 | `ParseNodes` / `ParseEdgeIdentity` / `ParseEndings` | 未变 |
| 未知 guard kind 返回 `Status::UnknownGuardKind` | `ParseGuardBody` 末尾 | 未变 |
| `effect.op` 与状态引用 `ns` 不在加载期校验 | `ParseEffects` / `ParseStateRef` | 未变 |
| 失败时 `out` 保持原样 | `LoadGraph` 末尾才 `out = std::move(graph)` | 未变 |

## F2. 覆盖用的测试名

- 直接覆盖被改动代码：`loader_preserves_opaque_content_semantically`（content 透传语义与键序）、`loader_parses_minimal_graph`（content 透传 + guard 树 + 声明表，断言已拆到辅助函数）、`loader_rejects_duplicate_ids`（重复 id 行为未变）。
- 其余同套件用例：`loader_decl_index_follows_declaration_order`、`loader_missing_optional_fields_default`、`loader_returns_error_on_malformed_json`、`loader_rejects_invalid_enums`（新增）。
- 变异测试：`using json = nlohmann::json`（退化为按键排序）→ `loader_preserves_opaque_content_semantically` FAIL（4 处断言：`keys[0]=="z"`、`keys[1]=="a"`、`keys[3]=="esc"`、`z_pos < a_pos`），随即还原。

## F3. 跑过的命令与输出

### F3.1 全量重编（0 warning / 0 error）

```
cmd /d /c '"H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake -G Ninja -S tests -B tests/build && cmake --build tests/build --clean-first'
```

```
[1/10] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
[2/10] Building CXX object CMakeFiles\core_tests.dir\F_\ai\game_dev\source\core\diag.cpp.obj
[3/10] Building CXX object CMakeFiles\core_tests.dir\test_guard.cpp.obj
[4/10] Building CXX object CMakeFiles\core_tests.dir\test_state.cpp.obj
[5/10] Building CXX object CMakeFiles\core_tests.dir\F_\ai\game_dev\source\core\state.cpp.obj
[6/10] Building CXX object CMakeFiles\core_tests.dir\F_\ai\game_dev\source\core\guard.cpp.obj
[7/10] Building CXX object CMakeFiles\core_tests.dir\test_diag.cpp.obj
[8/10] Building CXX object CMakeFiles\core_tests.dir\F_\ai\game_dev\source\core\graph.cpp.obj
[9/10] Building CXX object CMakeFiles\core_tests.dir\test_loader.cpp.obj
[10/10] Linking CXX executable core_tests.exe
```

（无 warning、无 error 行。）

### F3.2 聚焦用例（改动相关）

```
cmd /d /c 'tests\build\core_tests.exe'
```

```
[PASS] loader_decl_index_follows_declaration_order
[PASS] loader_missing_optional_fields_default
[PASS] loader_parses_minimal_graph
[PASS] loader_preserves_opaque_content_semantically
[PASS] loader_rejects_duplicate_ids
[PASS] loader_rejects_invalid_enums
[PASS] loader_returns_error_on_malformed_json
```

### F3.3 完整套件

```
cmd /d /c '"H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake -G Ninja -S tests -B tests/build && cmake --build tests/build && tests\build\core_tests.exe'
```

```
[PASS] diag_no_subscribers_no_crash
[PASS] diag_reentrant_emit_stops_at_depth_limit
[PASS] diag_subscribers_receive_events
[PASS] guard_and_or_short_circuit
[PASS] guard_bad_ref_propagates_error
[PASS] guard_cmp_bool_flag
[PASS] guard_cmp_numeric_and_string
[PASS] guard_cmp_type_mismatch_is_deterministic
[PASS] guard_contains_collection
[PASS] guard_eval_is_pure
[PASS] guard_not_inverts
[PASS] guard_null_is_true
[PASS] guard_unknown_kind_returns_error
[PASS] loader_decl_index_follows_declaration_order
[PASS] loader_missing_optional_fields_default
[PASS] loader_parses_minimal_graph
[PASS] loader_preserves_opaque_content_semantically
[PASS] loader_rejects_duplicate_ids
[PASS] loader_rejects_invalid_enums
[PASS] loader_returns_error_on_malformed_json
[PASS] state_add_remove_item
[PASS] state_add_var_accumulates
[PASS] state_add_var_on_non_number_returns_error
[PASS] state_apply_does_not_mutate_input
[PASS] state_clone_is_deep
[PASS] state_invalid_ref_returns_error
[PASS] state_query_defaults
[PASS] state_set_flag_and_var_ops
[PASS] state_unsupported_op_returns_error
29 个测试，0 个失败，0 处断言失败
```

（29 = 原 22 + 6 改名后的加载器用例 + 1 个新增枚举用例；原有 22 个用例无回归。）

## F4. 修复后的自审核查

| 项 | 结果 |
| --- | --- |
| 原文扫描器残留 | 关键字扫描（`SkipSpace/SkipString/SkipValue/SkipObject/SkipArray/FindMemberRange/CollectElementRanges/FindDocumentRange/CollectContentSpans/RawRange/KeyMatches`）零命中 |
| 「逐字节」字样残留 | `graph.cpp` / `graph.h` / `test_loader.cpp` 零命中 |
| 单函数长度 | `graph.cpp` 最长 47 行（`ParseNodes`），`test_loader.cpp` 最长 30 行，均 ≤50 |
| 异常 / RTTI / 平台头 | `source/core/` 无 `throw/try/catch/dynamic_cast/typeid`，无 `SDL2` / `switch.h` |
| 注释语言 | 全部中文 |
| 编译告警 | 全量重编 0 warning |
| 文件规模 | `graph.cpp` 906 → **623 行**；`graph.h` 100 → **89 行**；`test_loader.cpp` 379 → 425 行（增加了更细的断言与拆分后的辅助函数） |

## F5. 与新冻结规格的一致性核查（附带确认，无需改码）

控制者在本轮提交的 `b19318e` 新增了规格 §5.1.1「剧本 JSON 编码约定（已冻结，剧本作者与加载器必须一致）」。逐条比对，**我的实现与冻结约定完全一致**：

| 冻结条目 | 本实现 | 一致 |
| --- | --- | --- |
| 状态引用 `{"ns","key","default_value"}`（兼容 `"namespace"`） | `ParseStateRef` | ✓ |
| 操作数常量 `{"is_ref":false,"value"}` / 引用 `{"is_ref":true,"ref"}`（兼容 `"constant"`；只给 `ref` 按引用处理） | `ParseOperand` | ✓ |
| 比较运算符 `"eq|ne|lt|le|gt|ge"` | `ParseCompareOp` | ✓ |
| 效果 `{"op","key","value"}` | `ParseEffects` | ✓ |
| 条件树 `{"id","kind"}` + `children` / `child` / `left+op+right` / `collection+item` | `ParseGuardBody` | ✓ |
| 结局规则 `{"ending_id","priority","guard"}`（兼容 `"id"`） | `ParseEndings` | ✓ |
| 节点 kind 与边 mode **必填且必须是枚举值** | `IsKnownNodeKind` + `ParseEdgeOptions` | ✓ |
| content 透传：语义等价、键序保持 | `ordered_json` + `content->dump()` | ✓ |

因此上一轮「疑虑 1（JSON 编码由我定稿）」与「疑虑 2（枚举严格度）」已由该次冻结裁定关闭，**无需再改代码**；后续 T5/T6/T8 可直接以 §5.1.1 为准。

## F6. 剩余疑虑

1. **`content` 的空白与转义会被规范化**：例如输入的 `"a": 1`（带空格）与 `"a":1` 透传后都是 `"a":1`；字符串里的 `\"`、`\n` 转义形式保持不变但空白布局不再保留。这是「语义等价 + 键序保持」的必然结果，若表现层需要原始排版，须由剧本作者另行约定。
2. **`content` 内的重复键按 JSON 语义合并**（后者覆盖前者，保留首次出现的位置）：这是 JSON 解析器的通行语义，已由 `loader_preserves_opaque_content_semantically` 固化；若剧本需要保留重复键，必须换用数组表示。
3. **`Graph` 不可拷贝**、**Switch 侧尚未纳入构建**两条旧疑虑不变，仍留给 T6/T7 与 T8。
