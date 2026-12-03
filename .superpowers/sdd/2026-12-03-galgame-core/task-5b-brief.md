# 任务 5b：校验器补强（控制者自建任务）

> 来源：任务 5 审查的次要项中价值高、成本低者。工作目录 F:\ai\game_dev，分支 feature/galgame-core。

## 目标

在不改变既有判定口径的前提下，补齐 5 处缺口，让校验器成为真正可靠的"结构性缺陷拦截层"。

## 文件

- 修改：`source/core/validator.h`（接口注释收窄契约）
- 修改：`source/core/validator.cpp`
- 修改：`source/core/graph.cpp`（仅在需要时，无需改逻辑）
- 修改：`tests/test_validator.cpp`
- 修改：`tests/test_loader.cpp`

## 具体要求

1. **全局兜底目标校验**：若 `graph.global_fallback_target_id` 非空且不在 `graph.nodes` 中，报 ERROR，code 为 `INVALID_GLOBAL_FALLBACK_TARGET`，subject 用 `global_fallback_target_id`，detail 用该目标 id。
2. **未知 guard kind 不再静默跳过**：`CheckGuardRefs` 遇到 `kind` 不属于 `and/or/not/cmp/contains` 时报 ERROR `INVALID_GUARD_KIND`（subject 用条件 id 或宿主 id，detail 用该 kind）。同时在 `validator.h` 的 `ValidateGraph` 接口注释里写明：本函数只校验 `LoadGraph` 产出的图，但对手写 Guard 也会给出 `INVALID_GUARD_KIND`，不静默放过。
3. **纯函数测试补强**：在"校验前后不改写 Guard"的断言上，补一条具体比较——取图中一条带 `cmp` 的 guard，比较校验前后其 `kind`、`left.ns`、`left.key` 完全相同（不要只比数量）。
4. **加载器版本类型测试**：在 `tests/test_loader.cpp` 补一条断言——剧本含 `"version": 3`（数值）时，`LoadGraph` 返回 `Status::InvalidGraph`。
5. **注释措辞**：`validator.cpp` 中"第三段：分流确定性与静默环路提示"改为与实际实现一致的表述（当前没有环路检测）。

## 约束

- C++11；`source/core/` 不得 include `<SDL2/*>` 或 `<switch.h>`；禁用 `throw/try/catch/dynamic_cast/typeid`。
- 代码注释全部中文；单个函数不超过 50 行。
- `Status` 枚举不得新增（`INVALID_GLOBAL_FALLBACK_TARGET` 与 `INVALID_GUARD_KIND` 是校验器的 code 字符串，不是 `Status`）。
- 新增测试必须能因业务规则变化而失败（断言具体 code/subject/detail）。
- 不得改动任务 1–5 的既有行为；不得重构范围外代码。

## 验证命令

```
cmd /d /c '"H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake -G Ninja -S tests -B tests/build && cmake --build tests/build && tests\build\core_tests.exe"
```

预期：完整套件全绿（现有 40 个 + 新增用例），编译无告警。

## 提交

`git commit -m "feat: validator global fallback and guard kind checks"`
