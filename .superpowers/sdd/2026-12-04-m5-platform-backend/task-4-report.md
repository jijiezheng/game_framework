# Task 4 报告：VnView 输入解耦与音频回调注入

## 实现内容

- `source/vnview.h`：移除 `<switch.h>`，改依赖 `platform/platform_backend.h` 与 `presentation/reading_pace.h`；新增 brief 规定的 9 参构造（renderer/font 为 `void*`），保留原 4 参重载；`update` 改为 `void update(platform::InputMask down, float dt)`；新增成员 `presentation::ReadingPace mPace`。
- `source/vnview.cpp`：9 参构造把句柄 `static_cast` 为 SDL 类型，把注入的 PlaySe/PlayBgm 回调与上下文原样转给 `Stage`，并用注入的 `ReadingSettings` 构造 `mPace`；4 参构造委托到 9 参并注入原有 `printf` 日志回调 + 默认设置。`update` 用 `platform::kInputConfirm/Cancel/Up/Down` 替代 libnx 按钮，`mPace.observeInput(down != platform::kInputNone)`、`ms = std::max(0, static_cast<int>(dt * 1000.0f))`，`advanceTime(mPace.scaledDeltaMs(ms))`；仅 `NeedAdvance` 且未 finished 时用原始 `ms` 调 `shouldAutoAdvance`，与确认键合并为一次 `Advance`。
- `source/shellview.h/.cpp`：构造函数改收 `void *ren, void *font`，初始化列表 `static_cast<SDL_Renderer*>/<TTF_Font*>`；`font == nullptr` 只清屏的既有保护与 `render` 逻辑未动。
- `tests/test_vnview_contract.cpp`（新增）+ `tests/test_main.cpp`（追加 include）：两个平台无关契约用例，不构造 SDL 对象、不新增 CMake target。

## 测试与结果

| 阶段 | 命令 | 结果 |
| --- | --- | --- |
| RED | `cmake --build tests/build -j 4` | C1083：`test_vnview_contract.cpp: No such file or directory`；BUILD_EXIT=2 |
| 测试文件补齐后（实现前） | 同上 + `core_tests.exe` | 编译通过；189/189 全绿（详见 Concerns 1） |
| GREEN | `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe` | BUILD_EXIT=0，TEST_EXIT=0；`189 个测试，0 个失败，0 处断言失败` |
| 平台头隔离 | `grep -REn "switch.h\|HidNpadButton\|PadState" source/vnview.h source/vnview.cpp` | 无输出 |
| Switch 工具链编译（增量） | `make -j4`（devkitPro bash） | `vnview.cpp` / `shellview.cpp` 编译通过且无 warning；`main.cpp:302` 仍传 `PadState*`，报 conversion error（预期，Task 5 接线后消失） |

GREEN 中新用例输出：
```
[PASS] vnview_injected_callbacks_shape
[PASS] vnview_reading_pace_settings_default
189 个测试，0 个失败，0 处断言失败
```

## TDD 证据

### RED
命令（同一 PowerShell 会话先初始化 MSVC/Windows SDK；裸 bash 无 `INCLUDE` 会因 `<cstdio>` 失败）：
```
. 'C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1'; cmake --build tests/build -j 4
```
输出：
```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
FAILED: [code=2] CMakeFiles\core_tests.dir\test_main.cpp.obj
F:\ai\game_dev\tests\test_main.cpp(18): fatal error C1083: 无法打开包括文件: "test_vnview_contract.cpp": No such file or directory
ninja: build stopped: subcommand failed.
BUILD_EXIT=2
```
预期原因：先把测试 include 接入 `test_main.cpp` 而测试文件尚未写入，编译必然失败；证明测试入口确实先于实现落地。brief Step 2 期望的“读取设置类型/回调签名未定义”无法复现，见 Concerns 1。

### GREEN
命令：
```
. 'C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1'; cmake --build tests/build -j 4; ./tests/build/core_tests.exe
```
输出摘要：`test_main.cpp` 编译链接成功；两个 `vnview_*` 用例 PASS；`189 个测试，0 个失败，0 处断言失败`；FINAL_EXIT=0。构建中的 C4530 为既有 `test_file_save_backend.cpp` 的 STL 警告，非本次引入。

## 变更文件

- `source/vnview.h`、`source/vnview.cpp`
- `source/shellview.h`、`source/shellview.cpp`
- `tests/test_vnview_contract.cpp`（新增）、`tests/test_main.cpp`

提交：`8280f87 feat: decouple VnView input and inject audio callbacks`（6 files changed, 130 insertions(+), 25 deletions(-)）。未改 `tests/CMakeLists.txt`；未触碰 `source/core/`、`source/presentation/`、`source/shell/`。

## 自审结论

- 完整性：brief Step 3 逐条对应；9 参签名、旧 4 参、语义输入映射、raw ms 自动翻页、`ReadingPace` 成员、void* 句柄与 null-font 保护均已实现。
- 质量/纪律：C++11 委托构造 + `static_cast`，无异常/RTTI、无新平台头依赖；成员声明顺序与初始化列表一致，Switch 编译无 warning；`std::max` 挡住负 dt。
- 测试卫生：两个用例仅依赖 header-only 的 presentation 头，静态变量记录回调参数，不构造 SDL/libnx 对象，无文件副作用；命名沿用 `vnview_` 前缀。
- 边界：自动翻页与确认同帧只触发一次 `Advance`；`NeedChoice` 不调用 `shouldAutoAdvance`；终态只接受确认键 Dismiss。

## Concerns

1. brief Step 2 预期“读设置类型/回调签名未定义”的 RED 不成立：Task 1–3 已落地 `ReadingSettings` / `PlaySeFn` / `PlayBgmFn`，测试文件写全后立刻编译通过（实现前即 189/189）。因此这两个用例是契约锁，而非驱动本次实现失败的测试；本次真实 RED 为测试文件尚未创建的 C1083。
2. Switch 全量 `make` 目前因 `main.cpp:302` 仍调用 `view.update(pad, dt)` 失败；按计划由 Task 5 改为 9 参构造 + `update(InputMask, float)` 后恢复，本任务未越界修改 `main.cpp`。
3. brief 提到“`configure` 用注入的 `ReadingSettings` 初始化 `mPace`”，但 `VnView` 并无 `configure` 方法；实际在 9 参构造初始化列表用 `mPace(reading_settings)` 完成，游戏过程中不重新配置。
4. `assetsInit/assetsShutdown/logStep` 残留按要求未清理，留给 Task 5。
