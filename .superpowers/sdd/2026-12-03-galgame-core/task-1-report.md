# 任务 1 报告：M1 状态模型与原子变更器 + host 验证闭环

## 状态
DONE_WITH_CONCERNS

## 实现了什么
- `source/core/types.h`
  - `Status` 一次性包含全部 9 个枚举值（含后续任务使用的错误码）。
  - `Value` 四字段 tagged struct：`type/b/num/str`；默认构造为 `Null`，另有显式四参数构造。
  - `StateRef`、`Effect`、`State`；`State` 使用 `std::map`/`std::set` 保证确定性遍历，**不含** `history`（遵守控制者裁决，留给 T6）。
- `source/core/state.h` / `state.cpp`
  - `Query(State, StateRef, Value&)`：flag 缺省 false；var 缺省 `ref.default_value`；context 缺省 Null；未知 ns 返回 `InvalidStateRef`。
  - 集合无法装入标量 `Value`，新增集合专用重载 `Query(State, StateRef, std::set<std::string>&)`：缺失集合返回空集。标量重载遇到 collection 返回 `TypeMismatch`（显式报错，避免误导性结果）。
  - `Apply`：先完整拷贝 `State` 再改副本，失败时 `out` 保持入参不变。
  - `ApplyAll`：顺序应用；任一失败整体失败且 `out` 不变（全有或全无）。
  - 操作：`set_flag`（仅接受 Bool）、`set_var`、`add_var`（缺省 0，仅接受 Number）、`add_item`/`remove_item`（元素为 String，幂等）、`set_context`；未知 op 返回 `UnsupportedEffect`。
- `tests/test_harness.h`、`tests/test_main.cpp`、`tests/CMakeLists.txt`、`tests/test_state.cpp`
  - 极简注册式测试框架，断言失败打印文件/行号并返回非零退出码。
  - 9 个测试与简报名称逐字一致。

## 测试及结果
全部 9 个测试通过（MSVC 19.44，C++ 模式，禁用异常/RTTI）：

```
[PASS] state_add_remove_item
[PASS] state_add_var_accumulates
[PASS] state_add_var_on_non_number_returns_error
[PASS] state_apply_does_not_mutate_input
[PASS] state_clone_is_deep
[PASS] state_invalid_ref_returns_error
[PASS] state_query_defaults
[PASS] state_set_flag_and_var_ops
[PASS] state_unsupported_op_returns_error
9 个测试，0 个失败，0 处断言失败
```

测试覆盖：默认值、已有值优先、输入不可变、深拷贝、flag/var/context 写入、add_var 累积与缺失键起点、集合幂等增删、非数值 add_var、非法 ns、未知 op、ApplyAll 失败回滚、类型错误。

## TDD 证据

### 步骤 1：host 编译器
- `g++`、`clang++` 均不在 PATH；`winget` 不存在。
- 发现已安装 Visual Studio 2022（MSVC 14.44）于 `H:\Program Files (x86)\VStudio\2022`，`vcvars64.bat + cl` 可编译。
- 尝试 `scoop install mingw` 安装 MinGW-w64，GitHub 资源下载停滞在约 13 MB / 103 MB，已终止；未完成 g++ 安装。因此 host 验证使用 MSVC，编译选项为等价约束 `/EHs-c- /GR-`（CMake 中同时支持 GCC/Clang 的 `-fno-exceptions -fno-rtti`）。
- 默认 VS 生成器因本机 Windows SDK 缺少 `ucrtd.lib` 无法完成编译器自检；改用 `vcvars64 + Ninja` 成功配置/构建。

### RED（实现前）
先写测试与 CMake，此时 `source/core/state.cpp` / 头文件不存在：

命令：
```
cmake -G Ninja -S tests -B tests/build
```
失败输出（节选）：
```
CMake Error at CMakeLists.txt:15 (add_executable):
  Cannot find source file:
    F:/ai/game_dev/source/core/state.cpp
CMake Error at CMakeLists.txt:15 (add_executable):
  No SOURCES given to target: core_tests
CMake Generate step failed.
```
测试目标无法构建，符合“实现缺失时测试失败”的 RED 预期。

### GREEN（实现后）
命令（最终干净重建）：
```
Remove-Item -Recurse -Force tests\build
cmd /c ""H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" && cmake -G Ninja -S tests -B tests/build && cmake --build tests/build && tests\build\core_tests.exe"
```
结果：
```
-- The CXX compiler identification is MSVC 19.44.35228.0
[4/4] Linking CXX executable core_tests.exe
[PASS] ...（9 个测试全部 PASS）
9 个测试，0 个失败，0 处断言失败
EXIT=0
```
`tests/build` 已被 `.gitignore` 忽略。

## 修改的文件
提交 `e15d4e0 feat: M1 state and effect engine`：
- `source/core/types.h`（新增）
- `source/core/state.h`（新增）
- `source/core/state.cpp`（新增）
- `tests/test_harness.h`（新增）
- `tests/test_main.cpp`（新增）
- `tests/CMakeLists.txt`（新增）
- `tests/test_state.cpp`（新增）

## 自审发现（已修复）
- 原 `state_add_remove_item` 中“删除不存在的集合不会创建键”的断言写成了检查 `"absent"` 但操作对象是 `"cg"`，属于空断言；已改为真正对 `"absent"` 执行 `remove_item` 再断言。
- `Value` 最初有二/三参数默认构造，`Value(Type::String, "x")` 会被静默解析为 `bool` 参数；已改为仅保留默认构造与显式四参数构造，消除误用。
- 为 `set_flag` 非 Bool、`add_item` 非 String 增加了 `TypeMismatch` 断言，覆盖自选严格类型规则。
- 清理了 MSVC `/EHsc`、`/GR` 与禁用选项冲突产生的 D9025 警告。
- 提交后删除 `tests/build` 重新配置、编译、运行，确认不是增量构建导致的假通过。

## 疑虑 / 需要控制者裁决
1. **collection 与 Value 的接口矛盾**：规格伪代码要求 `Query(collection)` 返回集合，但简报的 `Value` 只有 Null/Bool/Number/String 四个标量类型，无法承载 `set<string>`。我的处理是新增集合专用 `Query` 重载（缺失返回空集），标量重载对 collection 返回 `TypeMismatch`。这是对简报 Interfaces 的**新增**，任务 2 的 `contains` 应使用该重载；请确认是否接受，或改由 `State.collections` 直接访问。
2. **host 编译器**：测试实际由 MSVC 运行并通过，未能在 g++/clang++ 下运行；本机 MinGW 安装因下载停滞未完成。代码是 C++11 且未使用异常/RTTI，但“用 `-fno-exceptions -fno-rtti` 的 GCC 实际编译”这一项未取得证据。
3. **严格类型规则**：`set_flag` 拒绝非 Bool（规格写作 `BOOLEAN(effect.value)`），`add_item` 要求 String。若后续需要数值 0/1 隐式转 flag，需要放宽并补测试。
4. **ApplyAll 失败语义**：实现为全有或全无（失败时 `out` 不变），比规格伪代码“逐条应用、途中抛错”更安全；请确认。
5. **Value 不是 C++11 聚合体**：因有默认构造/四参数构造，`Value{Type::Bool}` 这类少参数聚合初始化不成立；下游请使用 `Value(Type, bool, double, string)` 或逐字段赋值。`StateRef`/`Effect` 仍是聚合体。
