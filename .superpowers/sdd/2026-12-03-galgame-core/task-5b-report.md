# 任务 5b 报告：校验器补强（全局兜底 + 未知 guard kind）

分支：`feature/galgame-core`　提交：`7c3b768 feat: validator global fallback and guard kind checks`

## 实现了什么

按简报 5 条要求逐条落实，未越界重构：

1. **全局兜底目标校验**（要求 1）
   - `source/core/validator.cpp` 新增 `CheckGlobalFallback()`，在 `ValidateGraph` 的第一段（入口与引用完整性）调用。
   - 判定：`graph.global_fallback_target_id` 非空且不在 `graph.nodes` 中 → ERROR，code `INVALID_GLOBAL_FALLBACK_TARGET`，subject = `global_fallback_target_id`（字段名），detail = 悬空的目标 id。
   - **口径说明（对简报表述的解释）**：简报写 "subject 用 `global_fallback_target_id`，detail 用该目标 id"。若 subject 也取目标 id 的值，则 subject 与 detail 完全同值、报告无信息量；本实现按"subject = 字段名、detail = 字段值"理解，与既有 `VERSION_MISMATCH`（subject=`"version"`、detail=版本值）的文档级字段口径一致。
2. **未知 guard kind 不再静默跳过**（要求 2）
   - `CheckGuardRefs` 末尾由"静默返回"改为 `report->AddError("INVALID_GUARD_KIND", subject, guard->kind)`。
   - subject 沿用既有定位规则：条件自带 id 用条件 id，否则用宿主（边/结局）id；detail = 该 kind 字符串。
   - `source/core/validator.h` 的 `ValidateGraph` 接口注释新增契约行：本函数只校验 `LoadGraph` 产出的图，但对手写 Guard 也会给出 `INVALID_GUARD_KIND`，不静默放过。
3. **纯函数测试补强**（要求 3）
   - `tests/test_validator.cpp` 的 `validator_accepts_valid_graph` 在校验前后取同一条 `cmp` 条件的边（`e_2`），逐字段比较 `kind`、`left.ns`、`left.key`；同时先断言校验前的具体值确为 `cmp`/`flag`/`flag_a`，避免"两边都错"的空洞比对；不再只比 `GuardCount()`。
4. **加载器版本类型测试**（要求 4）
   - `tests/test_loader.cpp` 新增 `loader_rejects_non_string_version`：`"version": 3`（数值）→ `LoadGraph` 返回 `Status::InvalidGraph`，且失败时不污染 `out`（`version`/`nodes` 仍为空）。
5. **注释措辞**（要求 5）
   - `validator.cpp` 中 `// 第三段：分流确定性与静默环路提示` → `// 第三段：router 的分流确定性`（当前实现没有环路检测）。已全仓检索，核心代码中不再有"环路"字样。

未改动：`source/core/graph.cpp`（简报注明"仅在需要时"）、`source/core/types.h`（`Status` 枚举 9 值冻结，未新增）、既有全部判定口径。

## 测试及结果

### 验证命令（简报指定）

```
cmd /d /c '"H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake -G Ninja -S tests -B tests/build && cmake --build tests/build && tests\build\core_tests.exe"'
```

基线（改动前）：`52 个测试，0 个失败，0 处断言失败`
最终（改动后）：`55 个测试，0 个失败，0 处断言失败`（新增 3 个用例：2 个 validator + 1 个 loader）
另有一次 `cmake --build tests/build --clean-first` 全量重编：**无 warning、无 error**。

### RED 证据（用最终版测试代码 + 回退实现跑出）

步骤：`git checkout -- source/core/validator.cpp` 只回退实现（保留最终版测试），重新编译运行。

```
  [ASSERT] F:\ai\game_dev\tests\test_validator.cpp:653: report.issues.size() == 1
  [ASSERT] F:\ai\game_dev\tests\test_validator.cpp:655: issue != nullptr
  [ASSERT] F:\ai\game_dev\tests\test_validator.cpp:661: report.HasError()
[FAIL] validator_invalid_global_fallback_target (3 处断言失败)
  [ASSERT] F:\ai\game_dev\tests\test_validator.cpp:684: report.issues.size() == 2
  [ASSERT] F:\ai\game_dev\tests\test_validator.cpp:685: CountIssues(report, "INVALID_GUARD_KIND") == 2
  [ASSERT] F:\ai\game_dev\tests\test_validator.cpp:689: named != nullptr
  [ASSERT] F:\ai\game_dev\tests\test_validator.cpp:697: unnamed != nullptr
  [ASSERT] F:\ai\game_dev\tests\test_validator.cpp:702: report.HasError()
[FAIL] validator_rejects_unknown_guard_kind (5 处断言失败)
...
55 个测试，2 个失败，8 处断言失败
```

失败原因分别为：全局兜底目标未被校验（无 `INVALID_GLOBAL_FALLBACK_TARGET`）、未知 kind 被静默放过（无 `INVALID_GUARD_KIND`）。
另有两个用例属"表征式补强"，实现前即通过，不构成 RED：`loader_rejects_non_string_version`（加载器本就以 `ReadStringField` 拒绝非字符串）、`validator_accepts_valid_graph` 的字段级比对（纯函数特性本就成立）。简报要求 3、4 是测试补强而非行为变更，故如此。

### GREEN 证据

恢复实现后重新编译运行：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_validator.cpp.obj
[2/2] Linking CXX executable core_tests.exe
55 个测试，0 个失败，0 处断言失败
```

新增/受影响用例全 PASS：`validator_invalid_global_fallback_target`、`validator_rejects_unknown_guard_kind`、`validator_accepts_valid_graph`、`loader_rejects_non_string_version`；其余 51 个既有用例全部保持 PASS（既有行为未变）。

## 修改的文件

- `source/core/validator.cpp`（+17/-2）：新增 `CheckGlobalFallback`、`INVALID_GUARD_KIND` 上报、第三段注释措辞。
- `source/core/validator.h`（+3）：`ValidateGraph` 接口注释新增契约说明。
- `tests/test_validator.cpp`（+129）：新增 `FindEdge`、`AddUnknownGuardEdge` 辅助函数，2 个新用例，`validator_accepts_valid_graph` 的字段级纯函数断言。
- `tests/test_loader.cpp`（+13）：新增 `loader_rejects_non_string_version`。

## 自审发现（已修）

1. **手写 `Edge` 未初始化导致访问冲突**：RED 首跑时测试进程以 `0xC0000005` 崩溃且无输出。原因是 `Edge::visibility_guard` 是裸指针且无默认初始化，手工构造的边留下垃圾指针，被 `CheckGuardRefs` 解引用。修法：构造边时显式置 `guard`/`visibility_guard` 为 `nullptr`、显式给 `priority`/`decl_index` 赋值；同时把造边逻辑抽成 `AddUnknownGuardEdge` 辅助函数，测试体从 64 行降到 39 行（满足单函数 ≤ 50 行）。
2. **既有实现无行为变化已验证**：`INVALID_GUARD_KIND` 只可能出现在手写图上——加载器 `ParseGuardBody` 对未知 kind（含空串）直接返回 `Status::UnknownGuardKind`，`LoadGraph` 因此不会产出未知 kind 的图，既有判定口径不受影响；全套件 52→55 且旧用例全绿佐证。
3. **约束自检**：改动文件内无 `throw/try/catch/dynamic_cast/typeid`，无 `<SDL2/*>`、`<switch.h>`；新增注释全中文；`Status` 枚举未动；`source/core/` 未新增 include。

## 疑虑

1. **要求 1 的 subject 口径**（唯一实质性歧义）：见上文"口径说明"。若控制者原意是 subject 也用目标 id 的值（即 subject == detail），改一行即可（`"global_fallback_target_id"` → `graph.global_fallback_target_id`），但会导致报告两字段同值；我按与 `VERSION_MISMATCH` 一致的"subject=字段名、detail=字段值"实现，并让测试锁定该口径。
2. **与并行提交的关系**：本次工作中上游新增了提交 `c3260b2 docs: 裁定结构性失败上报口径并补图级兜底存在性检查`（仅改规格文档）。其规格文字"图级兜底同样要求目标存在，否则兜底链断裂，直接以 system_dead_end 收尾"与本任务的校验器方向一致；机器侧 `PickFallbackTarget` 在目标不存在时本就返回 false 并以系统死局收尾，故本次不需要改机器代码。该提交在本任务提交之前进入分支历史，我的提交在其之上。
3. **简报中的用例数量（40）与实际基线（52）不符**：以仓库实际基线为准（52 → 55）。
4. `source/core/graph.cpp` 未改动（简报注明"仅在需要时"），本次无必要。
