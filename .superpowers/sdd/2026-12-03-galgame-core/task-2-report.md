# 任务 2 报告：M2 纯函数条件求值器

## 状态
DONE

## 实现了什么

- `source/core/types.h`：追加 `Operand`、`CompareOp`、`Guard` 三个类型，字段与简报逐字一致。
  - `Operand` 默认 `is_ref = false`；`Guard` 默认 `child = nullptr`、`cmp = CompareOp::Eq`，避免未初始化读取。
- `source/core/guard.h` / `guard.cpp`：实现 `Status EvaluateGuard(const Guard*, const State&, bool&, DiagnosticBus*)`。
  - `nullptr` guard → `out = true`，`Status::Ok`，不发诊断（按规格伪代码在 emit 前返回）。
  - `and`/`or` 按 children 顺序求值并短路；短路与正常完成分别 emit `guard_evaluated`，短路时带 `reason`（`and_short_circuit` / `or_short_circuit`）。
  - `not` 递归求值 `child`（空指针按无条件真处理，取反后为假）。
  - `cmp`：左侧 `Query` 标量重载；右侧 `Operand` 常量直接使用，引用走 `Query` 标量重载；emit 含 `guard_id/lhs/op/rhs/result`。
  - `contains`：集合侧使用集合专用 `Query` 重载（不触碰 `State.collections`）；item 常量或引用解析；非字符串 item 判定为 false；emit 含 `guard_id/result`。
  - 未知 kind → `Status::UnknownGuardKind`；子节点/引用错误原样向上传播；所有失败路径不写 `out`。
  - `diag == nullptr` 时不构造 payload、不 emit。
- `tests/test_guard.cpp`：9 个测试，名称与简报逐字一致。
- `tests/CMakeLists.txt`：加入 `test_guard.cpp` 与 `source/core/guard.cpp`。

## 设计决定（简报未逐字覆盖处）

| 情形 | 决定 | 依据 |
| --- | --- | --- |
| 同类型 Bool 比较 | 仅 `Eq/Ne`，其余 false | 控制者修复轮裁决 |
| 跨类型 / Null 比较 | 固定 false | 简报「其余固定 false」 |
| 字符串 Lt/Le/Gt/Ge | false | 简报「字符串仅 Eq/Ne」 |
| contains 的非字符串 item | false（不报错） | 字符串集合中不可能存在非字符串元素，属确定语义而非吞错 |
| 求值失败时 `out` | 保持调用方原值 | 与 T1 `Apply` 失败不写 out 的风格一致，已在 guard.h 注释声明 |
| 空 children 的 and / or | true / false（布尔恒等式） | 递归求值的自然结果 |
| 诊断 payload 的 `op` | 字符串 `"eq"..."ge"` | `DiagnosticEvent::payload` 只能存 `Value` |

## TDD 证据

### RED（步骤 2）

先只把 `test_guard.cpp` 加入 CMake，运行：

```
cmd /d /c '"H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake -G Ninja -S tests -B tests/build && cmake --build tests/build'
```

输出（关键行）：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_guard.cpp.obj
FAILED: [code=2] CMakeFiles/core_tests.dir/test_guard.cpp.obj
F:\ai\game_dev\tests\test_guard.cpp(4): fatal error C1083: 无法打开包含文件: "core/guard.h": No such file or directory
```

预期中的编译失败，确认测试先于实现存在。

### 首次实现的失败运行（测试夹具问题，非实现缺陷）

实现后第一次运行：18 PASS / 3 FAIL（5 处断言）。失败用例为 `guard_eval_is_pure`、`guard_not_inverts`、`guard_unknown_kind_returns_error`。原因是我最初用 `cmp(flag, Eq, Bool(true))` 构造夹具，而按裁决 Bool 比较固定为 false，导致夹具语义不成立；另有一处嵌套用例的 `var` 未初始化导致 and 短路。已将夹具改为数值比较并补齐状态。这次失败也证明断言确实会因行为变化而失败。

### GREEN（步骤 4）

```
cmd /d /c '"H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake --build tests/build && tests\build\core_tests.exe'
```

输出结尾：

```
[PASS] guard_and_or_short_circuit
[PASS] guard_bad_ref_propagates_error
[PASS] guard_cmp_numeric_and_string
[PASS] guard_cmp_type_mismatch_is_deterministic
[PASS] guard_contains_collection
[PASS] guard_eval_is_pure
[PASS] guard_not_inverts
[PASS] guard_null_is_true
[PASS] guard_unknown_kind_returns_error
...
21 个测试，0 个失败，0 处断言失败
```

9 个新测试全部 PASS，M1/M5 的 12 个测试仍 PASS。构建无警告（`/W4 /EHs-c- /GR-`）。

## 修改文件

- `source/core/types.h`（+29 行）
- `source/core/guard.h`（新建）
- `source/core/guard.cpp`（新建，209 行）
- `tests/test_guard.cpp`（新建，390 行）
- `tests/CMakeLists.txt`（+2 行）

提交：`cbdf84b feat: M2 pure guard evaluator`

## 自审

- 完整性：简报 5 个步骤全部完成；9 个测试名逐字一致；接口签名逐字一致。
- 纪律：未改动范围外代码；未新增 `Status` 枚举值；无异常/RTTI/动态转换；`source/core` 无 SDL/switch 头；注释全中文；所有函数 ≤ 50 行。
- 测试真实性：短路用「未知 kind 子节点 + 诊断计数」双重断言；纯度测试逐字段比较求值前后 `State` 并连续 3 次求值；类型不匹配重复 3 次断言确定性；错误传播覆盖左引用、右引用、非 collection 命名空间。
- 输出干净：测试无多余打印；构建无警告。

## 疑虑（非阻塞）

1. **Bool 无法参与 cmp**：按「其余固定 false」，`cmp(flag, Eq, Bool(true))` 恒为 false，框架目前无法用 guard 直接判断 flag 状态。规格 5.1 明确声明了 flags 且 T5/T6 会消费 guard；若这不是预期，需要在后续任务前裁决是否允许 Bool 的 `Eq/Ne`（我未擅自扩展规则，也未用测试固化 Bool 为 false 的行为）。
2. **C++11 下 `std::vector<Guard>` 内嵌自身**：C++11 标准要求 vector 的元素类型在实例化时完整（C++17 才放宽），MSVC 可正常编译，GCC/Clang 未验证。这是简报指定结构，若未来跨编译器需改为指针/`unique_ptr`。
3. `Guard::child` 为裸指针，生命周期由调用方（T5/T6/加载器）保证；求值器只读不拥有。

## 报告路径

`F:\ai\game_dev\.superpowers\sdd\2026-12-03-galgame-core\task-2-report.md`

## 修复报告（控制者裁决后）

### 修复 1：Bool 参与 cmp

- `source/core/guard.cpp` 的 `CompareValues` 增加同类型 Bool 的 `Eq`/`Ne` 分支；Bool 与 Number/String 跨类型仍固定 false，Null 仍固定 false。
- `tests/test_guard.cpp` 新增 `guard_cmp_bool_flag`：
  - flag 为 true 时 `cmp(flag, Eq, Bool(true))` 为真；
  - `cmp(flag, Ne, Bool(true))` 为假；
  - 未设置的 flag 默认为 false；
  - Bool 与 Number 跨类型比较固定 false。
- 上文设计表中「Bool 固定 false」条目已拆分为「同类型 Bool 仅 Eq/Ne」与「跨类型/Null 固定 false」。

RED 验证（临时把 Bool 分支条件改为 `if (false && ...)` 后构建运行）：

```
[ASSERT] F:\ai\game_dev\tests\test_guard.cpp:291: out == true
[FAIL] guard_cmp_bool_flag (1 处断言失败)
```

恢复分支后该用例 PASS，证明新测试确实依赖 Bool 比较规则。

### 修复 2：children 改为非拥有指针

- `source/core/types.h`：`std::vector<Guard> children` → `std::vector<const Guard *> children`，注释明确「非拥有指针，生命周期由持有者保证」。
- `source/core/guard.cpp`：`EvaluateAnd` / `EvaluateOr` 改为直接 `EvaluateGuard(guard.children[i], ...)` 解引用指针；空指针子节点仍按无条件真处理。
- `tests/test_guard.cpp`：`BinaryGuard` 改为接收 `const Guard *` 并 `push_back` 指针，全部调用点改传 `&guard`；子节点均为测试函数内局部对象，生命周期覆盖整次求值。
- `Guard::child` 保持 `Guard *` 裸指针不变，求值器只读不拥有。

### 覆盖测试

完整套件共 22 个测试，全部 PASS。重点覆盖：

- `guard_cmp_bool_flag`（新增，Bool Eq/Ne 与跨类型 false）
- `guard_and_or_short_circuit`（children 指针化后的短路与诊断计数）
- `guard_not_inverts`（child 指针语义未变）
- `guard_eval_is_pure`（指针化后纯度与 3 次一致性）
- `guard_cmp_type_mismatch_is_deterministic`（跨类型仍固定 false）
- `guard_cmp_numeric_and_string`、`guard_contains_collection`、`guard_unknown_kind_returns_error`、`guard_bad_ref_propagates_error`、`guard_null_is_true`

### 命令与结果

```
cmd /d /c '"H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake --build tests/build && tests\build\core_tests.exe'
```

构建 7 个目标全部成功、无警告；输出结尾：

```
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
...
22 个测试，0 个失败，0 处断言失败
```

### 修复提交

`bfbb086 fix: guard bool comparison and C++11 child storage`（3 文件，+56/−15）

