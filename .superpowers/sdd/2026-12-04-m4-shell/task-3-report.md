# Task 3 报告：平台无关 Shell 状态机与包索引

## 实现内容

新增两个 header-only 头文件，全部位于 `namespace shell`，未新增 CMake 源文件、未触碰 CMake target。

### `source/shell/pack_index.h`
- `PackIndex { roots, font }`。
- `LoadPackIndex(raw, out, error)`：用 `json::parse(raw, nullptr, false)` 无异常解析；只接受顶层对象、`index_version` 为整数且等于 1、`packs` 为数组且元素全为字符串；`font` 为可选字符串。失败只写 `error`，`out` 保持不变；成功清空 `error`。
- `ChooseShellFont`：索引字体 > 首个非空包字体 > 回退字体。
- `PackIdFromRoot`：逐字符把非 `[A-Za-z0-9_]` 折叠为 `_`，不依赖 locale，结果稳定。

### `source/shell/shell.h`
- `PackDescriptor`、`ShellMode`、`ShellInput`、`ShellActionKind`、`ShellAction`、`ShellSettings`、`ShellView` 全部按 brief 逐字定义；`ShellAction.kind` 默认 `None`、`slot` 默认 `-1`；设置默认值 `1 / 80 / 80 / false`。
- `Shell` 持有 `SaveBackend&`，但按 brief「boot 只负责设置初值」不做设置文件读写；后端与 `GlobalState` 仅为后续扩展任务的契约而持有。
- 状态机：
  - `boot`：先整体重置 view；0 包 → `Fatal` + 非空 error 并返回 false；1 包 → `Title` 并设 `pack_title`；≥2 包 → `PackSelect`，`items` 为各包标题。
  - `Title` 菜单固定顺序 `新游戏 / 读取 / 鉴赏 / 设置 / 制作人员 / 退出`；`Up/Down` 在非空列表上循环（6 个标题 Down 六次回到首项，Up 一次到末项）。
  - `Confirm`：包选择页选中包后进入 Title；新游戏 → `StartGame` + `pack_root` 并进入 `Game`；读取 → `LoadGame` 页（3 槽，游标归零）；鉴赏/设置/制作人员 → 对应子模式；退出 → `Quit`。
  - `LoadGame` 页：`Confirm` 仅在槽位已占用时返回 `LoadGame` + `slot` + `pack_root` 并进入 `Game`，空槽返回 `None` 且停留本页。
  - `Cancel`：子模式回 `Title`，`Title` 下不改变模式。
  - `Game` 模式所有输入返回 `None`；`notifyGameReturned()` 仅在 `Game` 时回到 `Title`。
  - `Left/Right` 预留为 no-op（设置项调节属于后续扩展任务）。
- 平台无关：无 SDL/libnx/switch.h/assets.h 依赖；通过 `core/manager.h`、`manifest/manifest.h` 复用既有 `SaveBackend` / `GlobalState` / `CreditLine`，未重定义。

## 测试与结果

`tests/test_shell.cpp` 内实现测试专用内存 `SaveBackend`（缺键返回 `Status::NodeNotFound`），未使用 Task 2 的文件后端；新增 8 个用例，由 `tests/test_main.cpp` 直接 include：

- `shell_boot_branches`（0/1/2 包分流、设置默认值、Fatal error）
- `shell_title_navigation_and_actions`（Down 六次回首项、Up 回绕、StartGame/Quit、Title 下 Cancel、Game 下输入 None）
- `shell_submenu_cancel_returns_title`（鉴赏/设置/制作人员 → Cancel 回 Title）
- `shell_load_game_action_carries_slot`（第 2 槽占用 → slot==1；空槽 Confirm → None）
- `shell_pack_index_bad_version_fails`
- `shell_pack_index_missing_packs_fails`（含 `packs` 缺失）
- `shell_font_fallback_order`（含合法索引成功解析的顺带覆盖）
- `shell_pack_id_from_root_is_stable`

| 阶段 | 命令 | 结果 |
| --- | --- | --- |
| 基线（改动前） | `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe` | 158 个用例，0 失败，0 断言失败 |
| RED | `cmake --build tests/build -j 4` | 编译失败：`test_shell.cpp(5): fatal error C1083: 无法打开包括文件: "shell/pack_index.h"`，`BUILD_EXIT=2` |
| GREEN | `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe` | 8 个新用例全部 PASS；166 个用例，0 失败，0 断言失败；`PASS_LINES=166`、`FAIL_LINES=0`、`EXIT=0` |

8 个新用例输出节选：
```
[PASS] shell_boot_branches
[PASS] shell_font_fallback_order
[PASS] shell_load_game_action_carries_slot
[PASS] shell_pack_id_from_root_is_stable
[PASS] shell_pack_index_bad_version_fails
[PASS] shell_pack_index_missing_packs_fails
[PASS] shell_submenu_cancel_returns_title
[PASS] shell_title_navigation_and_actions
166 个测试，0 个失败，0 处断言失败
```

### 环境
按 `task-2-report.md` 的方案复用 `C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1`（仓库外）：DevShell 注入 MSVC + 手工追加 Windows SDK 10.0.22621.0 的 INCLUDE/LIB。每次命令末尾出现 `reg.exe` 被安全策略拦截的提示，与 Task 2 相同，为无害警告，不影响构建与测试。

## TDD 证据

### RED
命令（含环境初始化）：
```
cmake --build tests/build -j 4
```
输出摘要：
```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
FAILED: [code=2] CMakeFiles/core_tests.dir/test_main.cpp.obj
F:\ai\game_dev\tests\test_shell.cpp(5): fatal error C1083: 无法打开包括文件: "shell/pack_index.h": No such file or directory
ninja: build stopped: subcommand failed.
BUILD_EXIT=2
```
为什么预期失败：此时只有测试和 `test_main.cpp` 的 include，`shell/` 下两个头文件尚不存在，测试引用无法解析，必然在编译期失败，说明测试确实在驱动待实现的行为。

### GREEN
命令（含环境初始化）：
```
cmake --build tests/build -j 4
./tests/build/core_tests.exe
```
输出摘要：重新编译 `test_main.cpp` 并链接成功；8 个 `shell_*` 用例全部 PASS；`166 个测试，0 个失败，0 处断言失败`；`PASS_LINES=166`、`FAIL_LINES=0`、`TEST_EXIT=0`。

## 变更文件

- `source/shell/pack_index.h`（新增）
- `source/shell/shell.h`（新增）
- `tests/test_shell.cpp`（新增）
- `tests/test_main.cpp`（追加 `#include "test_shell.cpp"`）

提交：`7f1c214 feat: add platform-independent shell state machine`（4 files changed, 597 insertions(+)），仅含上述 4 个文件。

## 自审结论

- 完整性：brief Interfaces 列出的每个类型/函数/枚举都已按名按签名提供；8 个指定用例全部覆盖；menu 顺序、版本校验、字体优先级、包 id 折叠等 Step 3 约束逐条落实。
- 质量/纪律：header-only 全部 `inline` 或类内定义；`namespace-scope const` 使用内部链接避免多 TU ODR 问题；无异常、无 RTTI、无平台头、无新 CMake target；`json::parse(..., false)` 与 manifest 既有写法一致；未改任何既有接口。
- 测试卫生：每个用例自建内存后端与 Shell，无共享状态；测试不依赖文件与路径；额外在 `shell_font_fallback_order` 中顺带验证 `LoadPackIndex` 成功路径，避免只测拒绝分支；`test_main.cpp` 仅追加 include，未改 harness。
- 边界一致性：`boot` 重入会整体重置视图；空槽/空列表不越界；`Up/Down` 对空 items 无操作；`notifyGameReturned` 仅在 `Game` 生效，避免误把 PackSelect/子菜单拽回 Title。

## Concerns

1. brief Step 4 写「8 个新用例 PASS，总计 163 个用例」，但 Step 3/上下文明确「158 existing tests」：158 + 8 = 166。实际结果为 166 全绿，既有 158 用例未回退。判断为 brief 总数笔误（疑似沿用 Task 2 之前的旧基线），与 Task 2 报告中「155 vs 157」同类问题。
2. `SaveBackend& settings_backend` 按契约持有但本任务不读写；`ShellSettings` 只给默认值，`Left/Right` 为 no-op，`gallery_lines`/`credit_lines` 保持空、`setGlobalState` 只保存。这些都属于 brief 声明的「下一任务扩展 Shell 的 settings/gallery/credits」范围，本轮刻意不预设格式以免与后续实现冲突。
3. 设计判断：`StartGame`/`LoadGame` 动作会把模式切到 `Game`（对应 `handle` 在 Game 返回 None 与 `notifyGameReturned()` 的 Game→Title 注释）。因此 `shell_title_navigation_and_actions` 在断言 StartGame 后先调用 `notifyGameReturned()` 再导航到「退出」。
4. 既有 C4530 警告来自 `test_file_save_backend.cpp` 中 `std::ostream::write` 的 STL 内部 try/catch，与本任务无关；构建无 `-Werror`。
5. 新增头文件由 `test_main.cpp` 的 TU 间接编译，`tests/CMakeLists.txt` 无需改动；后续若有独立宿主 TU 需要确认 include 路径仍为 `source` 根目录。
