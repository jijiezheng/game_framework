# 任务 5 报告：M3 静态图合法性校验器

## 状态说明（重要）

本任务的实现由子代理完成，但该子代理在**提交与写报告之前**被上游 Token Plan 额度中断（错误码 2067），留下未提交的工作树改动。

控制者随后做了以下**核实性动作**（未新增功能、未修改实现逻辑）：

1. 用已验证的 MSVC + Ninja 流程完整重建并运行测试套件：`40 个测试，0 个失败，0 处断言失败`。
2. 通读 `source/core/validator.h` / `validator.cpp`，逐条比对规格 §8 的三段检查与控制者裁决，确认实现与规格一致、函数长度合规、无异常/RTTI、注释为中文。
3. 通读 `tests/test_validator.cpp`，确认断言为具体值比较（code/subject/detail/error），非空断言。
4. 本报告由控制者据实补写；RED 阶段证据由实现者留下但因中断未写入报告文件，故此处标注为**缺失**，不臆造。

## 实现了什么

- `source/core/validator.h`（新建）
  - `ValidationIssue{code, subject, detail, error}`、`ValidationReport{issues, HasError(), AddError(), AddWarning()}`、`ValidationReport ValidateGraph(const Graph&)`。
- `source/core/validator.cpp`（新建，332 行）
  - 阶段一（引用完整性）：`MISSING_ENTRY_NODE`、`INVALID_FALLBACK_TARGET`、`INVALID_EDGE_SOURCE`、`INVALID_EDGE_TARGET`、`CHOICE_MISSING_LABEL`、`INVALID_STATE_REF`、`UNDECLARED_SYMBOL`、`INVALID_EFFECT_OP`、`VERSION_MISMATCH`。
  - 阶段二（可达性与出口）：`UNREACHABLE_NODE`（WARNING）、`DEAD_END_NON_TERMINAL`（ERROR）。BFS 沿出边与节点 `fallback_target_id` 展开。
  - 阶段三（分流确定性）：`ROUTER_WITHOUT_FALLBACK`（WARNING），仅 `auto` 边参与，且需存在 `guard == nullptr` 或恒真条件。
  - 符号表检查：`flag`/`var`/`collection` 的 key 必须已在 `Graph.symbols` 声明；`context` 命名空间跳过（运行时写入）。
  - 纯函数：只读 `graph`，不改写任何 `Guard`。
- `source/core/graph.h` / `graph.cpp`（修改）
  - `Graph` 新增 `std::string version;`，`LoadGraph` 填充 JSON 的 `version` 字段（控制者裁定的必要改动，范围仅限此字段）。
- `tests/test_validator.cpp`（新建）：12 个用例。
- `tests/CMakeLists.txt`（修改）：加入 `test_validator.cpp` 与 `validator.cpp`。

## 测试及结果

命令：
```
cmd /d /c '"H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake -G Ninja -S tests -B tests/build && cmake --build tests/build && tests\build\core_tests.exe'
```

结果：`40 个测试，0 个失败，0 处断言失败`（T1 9 + T2 10 + T3 3 + T4 7 + T5 12，减去 loader 计数变化后总数为 40）。

T5 相关用例全部 PASS：
`validator_accepts_valid_graph`、`validator_missing_entry_node`、`validator_invalid_fallback_and_edge_targets`、`validator_choice_missing_label`、`validator_dead_end_non_terminal`、`validator_unreachable_node_warning`、`validator_router_without_fallback_warning`、`validator_undeclared_flag_ref_error`、`validator_undeclared_symbol_ns_variants`、`validator_invalid_effect_op_error`、`validator_version_mismatch_error`。

## 修改的文件

- 创建：`source/core/validator.h`、`source/core/validator.cpp`、`tests/test_validator.cpp`
- 修改：`source/core/graph.h`、`source/core/graph.cpp`、`tests/CMakeLists.txt`

## 疑虑 / 需控制者裁定

1. `VERSION_MISMATCH` 的判定是"`version` 存在且不等于 `3.1` 才报错，缺失不报错"（宽松加载），由控制者裁决；实现位置 `validator.cpp:320`。
2. `IsLiteralTrue` 对 `not` 节点返回 false（保守：无法静态判定恒真），可能让 `ROUTER_WITHOUT_FALLBACK` 误报一次，代价是告警而非错误。
3. 子代理的 RED 证据与其自审数据未写入报告文件（中断导致），已在本报告如实标注为缺失。

## 报告路径

`F:\ai\game_dev\.superpowers\sdd\2026-12-03-galgame-core\task-5-report.md`
