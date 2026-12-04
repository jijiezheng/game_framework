# Task 1 报告：Stage 骨架、加载与视图状态

## 基本信息

- 分支：`m2-presentation-stage`，BASE `db7c02f`
- 提交：`d5c22e2 feat: add platform-agnostic Stage with content view state`
- 测试命令（每个 shell 显式导出 INCLUDE / LIB / MSYS_NO_PATHCONV 后执行）：

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

## Step 2：RED 原始输出

新增 `tests/test_stage.cpp` 并在 `tests/test_main.cpp` 的 `test_presentation.cpp` include 之后追加 `#include "test_stage.cpp"` 后运行，编译因 `stage.h` 不存在而失败：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
FAILED: [code=2] CMakeFiles/core_tests.dir/test_main.cpp.obj 
"H:\Program Files (x86)\VStudio\2022\VC\Tools\MSVC\14.44.35207\bin\Hostx64\x64\cl.exe"  /nologo /TP  -IF:\ai\game_dev\tests\..\source -IF:\ai\game_dev\tests\..\include /DWIN32 /D_WINDOWS   /Zi /Ob0 /Od /RTC1 -MDd /W4 /utf-8 /EHs-c- /GR- /showIncludes /FoCMakeFiles\core_tests.dir\test_main.cpp.obj /FdCMakeFiles\core_tests.dir\ /FS -c F:\ai\game_dev\tests\test_main.cpp
F:\ai\game_dev\tests\test_stage.cpp(13): fatal error C1083: 无法打开包括文件: “presentation/stage.h”: No such file or directory
ninja: build stopped: subcommand failed.
```

（终端以 GBK 输出，原始字节中中文提示为乱码，上面按可读写法转录。）

## Step 4：GREEN 原始输出

实现 `source/presentation/stage.h` 后重跑同一命令，编译、链接通过，新增 5 个用例全部 PASS：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
[2/2] Linking CXX executable core_tests.exe
...
[PASS] stage_bad_content_is_safe
[PASS] stage_empty_text_has_one_page
[PASS] stage_load_exposes_first_page
[PASS] stage_wrap_uses_callback_and_keeps_newlines
[PASS] stage_zero_width_measure_terminates
...
133 个测试，0 个失败，0 处断言失败
```

基线 128 → 133，0 失败，0 处断言失败；退出码 0。

## 文件清单

| 文件 | 状态 | 说明 |
| --- | --- | --- |
| `source/presentation/stage.h` | 新增（311 行） | 平台无关 Stage：全部 Interface Contract 类型/访问器、load/折行/cue 装载、advanceTime/handle/finished/error |
| `tests/test_stage.cpp` | 新增（141 行） | `MakeStageGraph`、`FixedMeasure`、`ZeroMeasure`、`RecordPlay`、`NoPlay` 与 5 个用例 |
| `tests/test_main.cpp` | 修改（+2 行） | 在 `#include "test_presentation.cpp"` 之后追加 `#include "test_stage.cpp"` |

未改动 `tests/CMakeLists.txt`（沿用仓库既有 include 合并方式）、未改动任何 core 文件。

## 实现要点

- `load`：重置 Session（graph 指向外部图、diag=nullptr、状态/挂起态/步数清零），调用 `StepUntilSuspendOrEnd`；Error 时写 `核心返回错误: <StatusName> node=<id>`，保持 `kind()==Error` 并返回 false，Stage 其它字段仍完整可用（任务 2 可在 Error 态调用 `handle(Dismiss)`）。
- 成功路径：`parseContent(content_raw)` → `mCues.configure(...)` → `onEnter()`；按 `kind()` 选 `choice_body_lines` / `body_lines` 作为页大小；折行后 `mPage=0`、`mChoiceIndex=0`、`mFinished=false`。
- 折行：自带 UTF-8 前导字节扫描，不 include `textutil.h`；逐字符前缀调用 `MeasureTextFn`，超宽且当前行非空则断行，`\n` 强制断行，`measure` 返回 0 时逐字符成行以保证终止，末尾保留非空行。
- `handle`：实现 Error/Ended 的 `Dismiss`、NeedAdvance 的翻页/末页提交/跳末页、NeedChoice 的光标移动/翻页/末页提交；忽略的输入返回 false 且状态不变。
- `StageLayout` 在契约的无形参默认构造之外增加 3 参数构造，使 brief 指定的 `StageLayout{100, 2, 2}` 在 C++11 下可以 brace-init；契约已有签名未变。

## 自审发现

1. 完整性：逐项核对 Interface Contract，`StageInput`、`MeasureTextFn`、`StageLayout`、`Stage` 构造/全部访问器签名与返回类型一致；`ChoiceView`、`ContentView` 直接复用 core/content 定义，未另造类型。
2. 依赖边界：`stage.h` 只 include core 与 presentation/content.h、cue.h 及标准库；没有 SDL/ttf/textutil 依赖；测宽只经回调，符合预检裁定。
3. 测试有效性：5 个用例直接断言 brief 要求的全部条目；`stage_load_exposes_first_page` 额外用 `RecordPlay` 验证 `configure+onEnter` 真被接上（immediate cue 播放一次），`stage_wrap_uses_callback_and_keeps_newlines` 额外逐行断言 `<=10` 字符与每行实际内容，`stage_zero_width_measure_terminates` 直接验证不死循环。测试不靠注入非法 JSON，`stage_bad_content_is_safe` 用合法对象但未知字段。
4. 不过度构建：`handle` 的完整分支仅复刻既有 `VnView::update` 的成熟语义，未新增配置项/抽象层/兼容 shim；未改 core。
5. 状态重置：`load` 中 `mCues`、`mContent`、`mDisplay`、`mError`、`mFinished`、分页与游标均已清空，重复 load 不残留上一次节点状态。
6. 未覆盖项（按 brief 刻意不在任务 1 测试）：Error 态 `handle(Dismiss)` 由任务 2 覆盖；多字节 UTF-8 折行也未写入任务 1 用例（brief 指定测试文本全 ASCII），但实现已含边界扫描。

## 问题

- 无阻塞问题。
- 注意：`load` 把 `Session.graph` 指向外部 `Graph`，调用方需保证 Graph 生命周期长于 Stage（已在 stage.h 头注释与接口契约中说明）。

---

## 修复轮次 1：锁定选项提交返回值

### Finding 与裁定

审查发现 `stage.h:167-168`：锁定选项（`!view.selectable`）分支返回 `false`。计划分派规则（plan:178）要求「锁定项直接返回 true 但不提交」。任务 2 用例（plan:189）只断言状态不变、不断言返回值，因此该偏差可被现有测试放过；任务 3 的 VnView 若按返回值判断是否继续消费输入会走错分支。控制器裁定按计划措辞修正，且仅改此处，不回退提前实现的 `handle` / `advanceTime`。

### 改动

仅改 `source/presentation/stage.h` 中锁定选项分支的一行：

```diff
                 const ChoiceView &view = mStep.choices[mChoiceIndex];
                 if (!view.selectable) {
-                    return false;
+                    return true;
                 }
```

语义：输入被消费（返回 true），但仍不调用 `SubmitPlayerChoice`，状态与选项游标均不变。其余分支、其它文件未改动。

### 覆盖测试与命令

覆盖被修改代码的全量 host 套件（含 5 个 `tests/test_stage.cpp` 用例）。环境导出与先前报告相同，每个 shell 显式设置：

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe" | tail -n 10
```

编译与测试输出：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
[2/2] Linking CXX executable core_tests.exe
[PASS] validator_multiple_unconditional_auto_warns_when_choices_exist
[PASS] validator_no_entry_cycle_on_linear_graph
[PASS] validator_rejects_unknown_guard_kind
[PASS] validator_router_without_fallback_warning
[PASS] validator_single_unconditional_auto_is_fine
[PASS] validator_undeclared_flag_ref_error
[PASS] validator_undeclared_symbol_ns_variants
[PASS] validator_unreachable_node_warning
[PASS] validator_version_mismatch_error
133 个测试，0 个失败，0 处断言失败
```

单独确认 5 个 Stage 用例仍全部通过（命令：`"F:/ai/game_dev/tests/build/core_tests.exe" | awk '/stage_|个测试/'`）：

```
[PASS] stage_bad_content_is_safe
[PASS] stage_empty_text_has_one_page
[PASS] stage_load_exposes_first_page
[PASS] stage_wrap_uses_callback_and_keeps_newlines
[PASS] stage_zero_width_measure_terminates
133 个测试，0 个失败，0 处断言失败
```

退出码 0；修复后无新增问题。
