# Task 6 报告：main 双循环接线、SDL 菜单适配器与文档

## 实现内容

### 新增 `ShellViewRenderer`（`source/shellview.h` / `.cpp`）
- 契约签名：`ShellViewRenderer(SDL_Renderer *ren, TTF_Font *font)`、`void render(const shell::ShellView &view)`。
- 用 `drawText` / `wrapText` 画纯色背景、包标题、菜单项与 `> ` 光标；Gallery / Credits 分别画 `gallery_lines` / `credit_lines`；底部画 `error` 或 `hint`（按像素宽度折行）。
- 不读取任何游戏包美术；`font == nullptr` 时只清屏成纯色并 `RenderPresent`，不调用依赖 `TTF_Font` 的 `wrapText` / `drawText`。
- `renderFatal` 增加同样的空字体保护：无字体时只画纯色，`runFatal` 同时写 `logStep`。

### `source/main.cpp` 双循环接线
1. 平台初始化（SDL / hid / assets）保持现状；包选择、标题、子菜单与 Fatal 都由壳层循环 + `ShellViewRenderer` 承接。
2. 启动流程：读 `<container_root>/packs/index.json`（先用 `fopen` 探存在性）。缺文件 → `romfs:/` 单包回退；存在但读取/解析失败或 `index_version != 1` → Fatal 且给出错误串；成功 → 按声明顺序逐包 `resolveContainerPath` + `JoinPath` + `LoadGamePack`，任一失败 → Fatal；0 包由 `Shell::boot` 返回 Fatal。
3. `PackDescriptor` 从 `manifest.title` / `manifest.font` / `manifest.credits` 构造；字体按 `ChooseShellFont(index, pack_fonts, single_root_font)` 选择，三级全空时不加载字体并写日志。已支持索引字体为 `romfs:` 绝对路径时不重复拼根。
4. 存储：无前缀 `FileSaveBackend(kSaveFilePath, "")` 承载 `settings`；选中包后用带 `packs/<PackIdFromRoot(root)>/` 前缀的后端承载 `global` / `slot_0..2`。用临时文件探测可写性，失败各后端降级为 `MemorySaveBackend`，并在标题页 `view().hint` 显示可见警告（每帧重新贴，因为 `EnterTitle` 会清空 hint）。存档文件读取结果非 `Ok`/`NodeNotFound` 时同样降级并告警。
5. `Shell shell(settings_backend); shell.boot(packs, error)`；单包回退时先 `bindPack` 读取 `GlobalState` 与三槽 `Exists` 占用；多包在 PackSelect→Title 切换时按确认前光标重绑。
6. 壳层循环映射手柄 A/B/上下左右为 `ShellInput`，壳层 Plus 退出，Fatal 下 A/B/Plus 退出；`StartGame` / `LoadGame` 进入游戏循环，`Quit` 退出。
7. 游戏循环内层作用域按 `AssetResolveContext → Graph → VnView` 声明（析构 `view → graph → resolve_ctx`，纹理早于 renderer / font 释放）；先 `LoadGraphFromPack`，新游戏 `view.load(graph)`，读档 `view.stage().attach(graph)` → `LoadSlotSave` → `StepUntilSuspendOrEnd` → `view.stage().onAfterRestore(step)`（绝不先 `load`）。每帧收集 `presentation().cg_asset_id` 与 `content().system_flags.unlock_cg_ids`，已读节点取 `graph.entry_node_id` + `history[].to_node_id`。
8. `Ended` 取 `endingId()`，游戏中 Plus 主动退出传空结局；两条路径都 `CommitEndingToGlobal`，随后 `shell.setGlobalState(global)` + `shell.notifyGameReturned()`；落盘失败写可见警告，不黑屏。

### 文档
- `docs/galgame-authoring-guide.md` 追加 §13：包索引 schema/单包回退/失败即 Fatal/字体链、credits 可选语义追加、设置与解锁按包隔离的键约定与降级行为、游戏中 Plus 的新语义。
- `README.md`：“`+` 键退出程序” → “游戏中 `+` 返回标题，菜单中 `+` 退出”。
- `docs/superpowers/plans/2026-12-04-m4-shell.md`：Review Focus 与 Task 4 两处旧测试名统一改为 `shell_slot_occupancy_display`（纯文档勘误，无行为变更）。

## 验证

### Host
命令（先 dot-source `C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1` 注入 MSVC + Windows SDK）：
```
cmake --build tests/build -j 4
./tests/build/core_tests.exe
```
结果：改动前基线、改动后各一次，**174 个测试，0 失败，0 处断言失败**，退出码 0。brief Step 1/3 写的“171”是沿用旧基线（Task 5 报告已记录同类笔误）。
平台头检查：`grep -rn "SDL\|switch.h\|libnx\|assets.h" source/shell/` 仅命中 `shell.h:2` 既有注释（否定语句），无 `#include` 平台头。

### Switch 双构建（devkitPro MSYS2 shell）
命令（brief 原文）：
```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make && make clean && make ROMFS=examples/sample_gamepack && make clean && make"
```
结果：`FULL_EXIT=0`，三次构建均成功；默认构建与最后一次恢复打包日志只有 `romfs/.gitkeep`，样例包构建打包样例 manifest / 字体 / 背景 / 音频 / 剧本；无编译器警告、无加载失败日志。
`find romfs -type f` 输出仅 `romfs/.gitkeep`。

## 变更文件
- `source/shellview.h`（新增）、`source/shellview.cpp`（新增）
- `source/main.cpp`（重写）
- `docs/galgame-authoring-guide.md`、`README.md`
- `docs/superpowers/plans/2026-12-04-m4-shell.md`（用户要求的勘误，已一并提交）

提交：`89ff185 feat: wire shell loops, SDL menus and per-pack persistence`（6 files changed, 573 insertions(+), 84 deletions(-)）。未新增 host 用例、未新增 CMake target、未提交仓库既存未跟踪产物（obj / zip / 计划文件等）。

## 自审发现
- 实现过程中发现自写的可写探测会以 `"ab"` 创建空存档文件，`FileSaveBackend` 解析空文件返回 `InvalidSessionState`，导致首次运行被误判为“存档损坏”并降级。已改为用独立临时文件 `"sdmc:/game_dev_write_probe.tmp"` 探测并立即删除；修复后重跑三次 Switch 构建仍全绿。
- 编译期修正三处：`collectProgress` 因 `Stage::session()` 非常量而改为非常量引用；`padGetButtonsDown(pad)` 误写 `&pad`；`ChooseShellFont(index, ...)` 误传 `index.font`。
- 生命周期：Game 内层作用域结束先析构 `VnView`（含其 SDL 纹理），再析构 `Graph` / `resolve_ctx`；`TTF_CloseFont` 与 renderer/window 的析构在所有循环结束之后，满足“纹理先于 renderer / font”。
- 依赖方向：`source/shell/` 未改动；`shellview.*` 是平台适配器，只 include SDL / assets / textutil / shell；`main` 只组合各层，无核心 API 改动。
- 文档与实现一致：计划文档的两处旧测试名已无残留（grep 旧名为 NONE，新名 2 处）。

## Concerns
1. brief 与计划文档的“171 个用例”是旧基线；实际基线 174，改动后仍为 174 全绿（与 Task 2/3/4/5 报告同类笔误）。
2. `Shell` 只暴露 `const ShellView& view()`，没有 hint 写入口；为在标题页显示存储降级告警，main 用 `const_cast` 写 `view().hint`，并每帧重贴以抵消 `EnterTitle` 的清空。这是接口限制下的最小侵入做法；若后续允许改 `shell.h`，应换成正式的 `setHint()`。
3. `Shell::SaveSettings()` 仍忽略 `Save` 的 `Status`（Task 4 既有推迟项），因此设置页落盘失败不会有 hint 告警；本任务未改 `shell.h`，按范围推迟。
4. 只在 Switch 上做了构建验证，未做真机运行验证；Fatal / 菜单 / 读档 / Plus 行为由代码路径与 host 单测（Shell / Stage 层）间接保证。
5. 字体回退链全空时按 brief 只画纯色；若选中字体路径非空但文件缺失，会记日志并继续无字运行（而非 Fatal），这是为“不黑屏/可继续”做的取舍。

---

## Round 1 修复（Task 6 Review）

### Finding 1 — Misunderstood：空 `packs` 索引静默回退单包

- **原问题**：`source/main.cpp` 用 `index.roots.empty()` 同时表示“索引文件不存在”和“索引存在但 packs 为空”，后者错误地回退到 `romfs:/` 单包；brief Step 2.2 要求“存在 → 逐包加载”，0 包应进 Fatal。
- **改动**：新增 `bool index_present`，仅在 `fopen(index_path, "rb")` 成功时置真。只有 `!index_present` 才把容器根塞进 roots；`index_present && index.roots.empty()` 时设 `startup_failed = true` 与 `fatal_message = "包索引 packs 为空，没有可加载的游戏包"`，走 `runFatal`。索引存在且非空的路径不变。
- **覆盖**：`main.cpp` 不在 host 测试构建中，无新增 host 用例；由代码路径审查 + Switch 三次构建（含样例包索引读取路径）确认编译与打包通过。
- **代码位置**：`source/main.cpp:357-396`。

### Finding 2 — Important（plan-mandated）：const-cast 修改 const view

- **原问题**：main 用 `const_cast<shell::ShellView &>(shell.view())` 写 `hint`，违反“view 只读”的接口语义。
- **改动**：按 controller 裁定，`source/shell/shell.h` 追加 public `void setHint(const std::string &hint) { view_.hint = hint; }`（不改变其他 Shell 行为）；`source/main.cpp` 的 `applyWarning` 改为 `shell.setHint(warning)`，`const_cast` 全部移除（grep 结果为 NONE）。
- **覆盖用例**：`tests/test_shell.cpp` 新增 `shell_set_hint_is_visible`，断言 boot 后 hint 为空、`setHint` 后 `view().hint` 可见、置空串后再次为空。
- **代码位置**：`source/shell/shell.h:215-219`、`source/main.cpp:136-145`、`tests/test_shell.cpp:441-453`。

### Finding 3 — Important：槽位损坏进 Fatal 与文档承诺不符

- **原问题**：文档 §13.3 写“存储损坏降级内存后端并继续运行”，但代码只对 `global` 键降级，单个 `slot_0..2` 损坏仍走 Fatal。
- **改动**：按 controller 裁定**对齐文档到代码**，不改行为。§13.3 拆成两条：`global` 不可写/损坏 → 降级内存后端 + 标题页 hint 警告 + 继续运行；单个槽位损坏 → 不能安全丢弃，进入 Fatal 并显示明确原因，未使用槽位仍显示“空”。
- **覆盖**：文档变更，无行为改动，无新增用例；原 Fatal 路径由 `runGame` 的 `LoadSlotSave` 失败分支保持。
- **代码位置**：`docs/galgame-authoring-guide.md:830-832`。

### 验证命令与输出摘要

Host（先 dot-source `C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1` 注入 MSVC + Windows SDK；PowerShell 5.1 无 `&&`，用 `if ($LASTEXITCODE -eq 0)` 顺序执行）：
```
cmake --build tests/build -j 4
./tests/build/core_tests.exe
```
- `BUILD_EXIT=0`；仅既有 C4530 警告（源于 `test_file_save_backend.cpp`，与本轮无关）。
- 结果：**175 个测试，0 失败，0 处断言失败**；`[PASS] shell_set_hint_is_visible` 确认新用例通过。
- 环境脚本末尾 `reg.exe` 安全策略拦截为无害警告，不影响构建与测试。

Switch（devkitPro MSYS2 shell，brief 原文）：
```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make && make clean && make ROMFS=examples/sample_gamepack && make clean && make"
```
- `FULL_EXIT=0`；三次构建均成功，默认与最后一次恢复打包日志仅写 `romfs/.gitkeep`，样例包构建打包了 manifest / 字体 / 背景 / 音频 / 剧本；无编译警告、无加载失败。
- `find romfs -type f -print` 输出仅 `romfs/.gitkeep`。

### 变更文件（Round 1）
- `source/main.cpp`（空索引 Fatal + setter 接线）
- `source/shell/shell.h`（新增 `setHint`）
- `tests/test_shell.cpp`（新增 `shell_set_hint_is_visible`）
- `docs/galgame-authoring-guide.md`（§13.3 措辞对齐）

### Deferred minors（本轮不修，按 controller 指示）
1. warning 永久粘滞。
2. 配置字体但文件缺失只写日志（沿用原设计决定）。
3. `Shell::SaveSettings()` 忽略 `Save` 状态。

---

## Final review fix wave

本轮按 controller 裁定修复 Critical 1/2 与 Important 3/4；Minors 5-8 全部保持原样。

### Finding 1 — Critical：包 manifest 字体未相对包根解析

- **原问题**：`main.cpp` 把原始 `manifest.font` 交给 `ChooseShellFont`，再统一按容器根 `romfs:/` 解析；多包靠包内 manifest 提供字体时会去 `romfs:/font/...` 找，必然失败，菜单与游戏画面无字。
- **改动**：在 `source/shell/pack_index.h` 新增平台无关 helper `ResolvePackFont(pack_root, font)`（空串返回空串、`romfs:` 绝对路径原样返回、否则 `JoinPath(pack_root, font)`）；`main.cpp` 构造 `pack_fonts` 与 `single_root_font` 时均先经该 helper 按包根解析。索引 `font` 仍走原来的 `resolveContainerPath` 按容器根解析，回退链优先级不变。
- **覆盖用例**：`pack_index_pack_font_resolves_relative_to_pack_root` —— 断言相对路径拼到包根、前导斜杠归一化、空字体为空、`romfs:` 绝对字体不被重复拼接，并断言 `ChooseShellFont` 在索引字体为空时选中已解析的包字体。
- **代码位置**：`source/shell/pack_index.h:89-101`、`source/main.cpp:397-421`。

### Finding 2 — Critical：字体加载失败仍进入游戏循环

- **原问题**：字体加载失败只写日志继续运行；`VnView` 的 `measureText` / `wrapText` 把 `mFont` 直接喂给 `TTF_SizeUTF8`，无 null 保护，进入游戏后得到无字画面。
- **改动**：按 controller choice 采取“进入游戏前 Fatal”方案：`main.cpp` 在 `StartGame` / `LoadGame` 分支最前面判断 `font == nullptr`，设 `fatal_message = "字体不可用，无法进入游戏"` 并跳出壳层循环走 `runFatal`，完全不构造 `VnView`。Shell / Fatal 的无字体纯色绘制行为未改；启动日志文案改为明确说明“shell 无字、游戏入口被拦截”。
- **覆盖**：`main.cpp` 不在 host 构建中，无新增 host 用例；由代码路径审查 + Switch 三次构建确认，单包样例构建（字体存在）不受影响。
- **代码位置**：`source/main.cpp:413-425`、`source/main.cpp:501-517`。

### Finding 3 — Important：设置页 A 键对数值项无效

- **原问题**：`Confirm` 仅对第 4 项翻转 `auto_advance`，前三项按 A 无反应；无按键提示，看起来像卡死。
- **改动**：`shell.h` 新增私有 `ConfirmSetting()`：第 4 项仍翻转开关，数值项调用 `AdjustSetting(1)`（沿用既有 0..3 / 0..100 钳制）。`handle(Confirm)` 在 Settings 下改调它。进入设置页时在 `view_.hint` 写入 `"A: 数值 +1 / 切换自动推进　B: 保存并返回"`；`ShellViewRenderer` 既有 hint 绘制直接显示该说明。
- **覆盖用例**：`shell_settings_confirm_increments_numeric` —— 断言 A 键使文字速度 1→2→3→钳制在 3、光标不动，BGM/SE 音量 80→90，且 hint 含 A/B 按键说明。既有 `shell_settings_defaults_and_clamp` / `shell_settings_persist_roundtrip` 断言全部保持通过。
- **代码位置**：`source/shell/shell.h:195-199`、`source/shell/shell.h:284-302`、`source/shell/shell.h:398-403`。

### Finding 4 — Important：boot 未重置 global_ 导致跨包鉴赏残留

- **原问题**：`boot()` 重置 `view_` 与槽位占用，但未重置 `global_`；同一 Shell 实例再次 boot 到不同包时 gallery 保留上一个包的数据。
- **改动**：`boot()` 在重置视图后加 `global_ = GlobalState();` 并调用 `RebuildGalleryLines()` 清空/重建 gallery 行；设置仍跨 boot 保留，其它行为不变。
- **覆盖用例**：`shell_boot_resets_gallery_between_packs` —— 先给 A 包灌入 ending / CG / 已读节点并进 Gallery 断言 3 行，再 boot 到 B 包，断言 Title 与 Gallery 的 `gallery_lines` 均为空。
- **代码位置**：`source/shell/shell.h:145-162`。

### 验证命令与输出摘要

Host（dot-source `C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1` 注入 MSVC + Windows SDK；PowerShell 5.1 用 `if ($LASTEXITCODE -eq 0)` 顺序执行）：
```
cmake --build tests/build -j 4
./tests/build/core_tests.exe
```
- `BUILD_EXIT=0`；仅有既有 C4530 警告（源于 `test_file_save_backend.cpp`，与本轮无关）。
- 结果：**178 个测试，0 失败，0 处断言失败**（175 既有 + 3 新增，超过要求的 177）。
- 三个新用例均 `[PASS]`：`pack_index_pack_font_resolves_relative_to_pack_root`、`shell_settings_confirm_increments_numeric`、`shell_boot_resets_gallery_between_packs`；无 `[FAIL]` 行。
- 环境脚本末尾 `reg.exe` 安全策略拦截为无害警告。

Switch（devkitPro MSYS2 shell，brief 原文）：
```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make && make clean && make ROMFS=examples/sample_gamepack && make clean && make"
```
- `FULL_EXIT=0`；三次构建均成功，默认与最后一次恢复打包日志仅写 `romfs/.gitkeep`，样例包构建打包 manifest / 字体 / 背景 / 音频 / 剧本；无编译警告、无加载失败。
- `find romfs -type f -print` 输出仅 `romfs/.gitkeep`。

### 变更文件（Final review fix wave）
- `source/shell/pack_index.h`（新增 `ResolvePackFont`）
- `source/main.cpp`（包字体按包根解析、无字体禁止进入游戏）
- `source/shell/shell.h`（Confirm 步进 + 设置提示、boot 重置全局状态）
- `tests/test_shell.cpp`（3 个新用例）

### Deferred（本轮不修，按 controller 指示）
1. `SaveSettings()` 丢弃 `Status`。
2. warning 永久粘滞。
3. `FileSaveBackend` 非原子写。
4. Shell 层槽位文案用例不覆盖跨包隔离。
5. 配置字体但文件缺失只写日志：Shell / Fatal 仍按原设计画纯色；本轮仅新增“游戏入口必须拦截”的保护。
