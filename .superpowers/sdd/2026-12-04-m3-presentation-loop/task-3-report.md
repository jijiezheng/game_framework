# Task 3 报告：VnView 背景适配、main 接线与文档

- 分支：`m3-presentation-loop`，BASE `2b09e88`
- 提交：`d4c7cf7 feat: render background from stage snapshot and document M3 boundary`
- 状态：DONE（含 1 条设计边界观察，见「问题」）

## 执行过程（逐步骤 + 原始输出片段）

### Step 1 — 修改 `source/vnview.h`

按 brief 落地：新增 `ResolveAssetPathFn` typedef、4 参数构造（3 参数 + context）与析构声明、成员 `mResolveAsset` / `mResolveContext` / `mTextures`、private `renderBackground()`；补 `#include <map>`。未触碰 stage.h / cue.h。

### Step 2 — 修改 `source/vnview.cpp`

- 新增匿名命名空间内的假回调：
  `void playBgm(const std::string&, bool, int, bool, void*)`，打印 `VNView: BGM play/stop <asset> (fade=… loop=…)`；不接 `Mix_PlayMusic`。
- 构造签名改为 `VnView(SDL_Renderer*, TTF_Font*, ResolveAssetPathFn, void*)`；Stage 构造第 6/7 参数传 `playBgm, nullptr`。成员初始化顺序与声明顺序一致。
- `~VnView()` 仅 `SDL_DestroyTexture` 缓存纹理并清空 map，不 close font / renderer。
- `renderBackground()`：取 `mStage.presentation().background_asset_id`，空则返回；命中缓存直接用，否则经回调解析路径，路径空 / 加载失败均记日志并返回；`SDL_RenderCopyEx(..., nullptr, nullptr, 0, nullptr, SDL_FLIP_NONE)` 铺满。
- `render()` 顺序：`SDL_RenderClear` → Error 分支 `renderError(); return;` → `renderBackground()` → `renderBody()` / `renderHud()` / 结局 / 选项。`renderBody()` 仍用 `mStage.pageSize()`。

### Step 3 — 修改 `source/main.cpp`

匿名命名空间新增 `AssetResolveContext`（持有 `const GamePack&` 与 `const std::string& root`）与 `resolveAssetPath`（`ResolveAsset(pack.manifest, asset_id, relative)` → `JoinPath(root, relative)`，未映射返回空串）。声明顺序为 `AssetResolveContext resolve_ctx(pack, root);` → `Graph graph;` → `VnView view(ren, font, resolveAssetPath, &resolve_ctx);`，`Graph` 仍在 `view` 之前（M2 裸指针契约）。主循环与错误画面未改。

### Step 4 — host 回归

命令（brief 给定，显式导出 MSVC 环境变量）：

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

原始输出（首尾片段）：

```text
ninja: no work to do.
[PASS] diag_no_subscribers_no_crash
...
[PASS] stage_snapshot_background_sticky_and_switch
[PASS] stage_snapshot_bgm_policy_play_continue_stop
[PASS] stage_restore_is_silent
...
[PASS] validator_version_mismatch_error
150 个测试，0 个失败，0 处断言失败
```

Exit Code = 0。

### Step 5 — Switch 三重构建（顺序：默认 → 样例 → 默认恢复）

统一入口 `"F:/devkitPro/usr/bin/bash.exe" -lc ...`，每条命令 timeout 600000ms，未被中断。

1) 默认构建

```text
$ "F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=\${PIPESTATUS[0]}"
Calculating metadata...
Writing F:/ai/game_dev/romfs/.gitkeep to RomFS image...
built ... game_dev.nro
EXIT=0
```

```text
$ cd /f/ai/game_dev && git status --short romfs && echo "STATUS_EXIT=$?"
STATUS_EXIT=0
```
（`git status --short romfs` 无输出）

2) 样例包构建

```text
$ "F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make ROMFS=examples/sample_gamepack 2>&1 | tail -3; echo EXIT=\${PIPESTATUS[0]}"
Writing F:/ai/game_dev/examples/sample_gamepack/manifest.json to RomFS image...
Writing F:/ai/game_dev/examples/sample_gamepack/script/story.graph.json to RomFS image...
built ... game_dev.nro
EXIT=0
```

```text
$ cd /f/ai/game_dev && git status --short romfs && echo "STATUS_EXIT=$?" && ls -la build/ | head -30
STATUS_EXIT=0
```
（`git status --short romfs` 无输出）

`tail -3` 未覆盖背景文件行，另从产物中直接取证（原始输出）：

```text
$ grep -a -o "sample_bg.png" game_dev.nro | head -3
sample_bg.png
sample_bg.png
sample_bg.png
$ grep -a -o "gfx/bg/sample_bg.png" game_dev.nro | head -3
gfx/bg/sample_bg.png
gfx/bg/sample_bg.png
```

3) 默认恢复

```text
$ "F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=\${PIPESTATUS[0]}"
Calculating metadata...
Writing F:/ai/game_dev/romfs/.gitkeep to RomFS image...
built ... game_dev.nro
EXIT=0
```

```text
$ cd /f/ai/game_dev && git status --short romfs && echo "STATUS_EXIT=$?" && grep -a -c "sample_bg.png" game_dev.nro || echo "NO_SAMPLE_BG_IN_DEFAULT_NRO"
STATUS_EXIT=0
0
NO_SAMPLE_BG_IN_DEFAULT_NRO
```
（`git status --short romfs` 无输出；默认 nro 不含样例背景，确认已恢复）

三条 EXIT=0；三条后 `git status --short romfs` 均为空；示例背景确认进入样例 nro。

### Step 6 — 作者指南

在 `docs/galgame-authoring-guide.md` 末尾追加 `## 12. 演出快照与 M3 边界`，含 12.1（持续/一次性字段与背景来源链）、12.2（BGM `play`/`stop`/`continue` 三态）、12.3（`onAfterRestore` 沿 history 重演 + 全静默 + 新 cue 继续可用）、12.4（逐字 / 角色立绘 / video / 淡入 / 真实音频的 M3 现状与归属里程碑）、12.5（150 用例与 §11 历史描述说明）。§11 原文零改动，diff 仅 39 行纯追加。

### Step 7 — 提交

```text
$ git add source/vnview.h source/vnview.cpp source/main.cpp docs/galgame-authoring-guide.md && git commit -m "feat: render background from stage snapshot and document M3 boundary" && git log -1 --oneline
[m3-presentation-loop d4c7cf7] feat: render background from stage snapshot and document M3 boundary
 4 files changed, 120 insertions(+), 4 deletions(-)
d4c7cf7 feat: render background from stage snapshot and document M3 boundary
```

## 文件清单

| 文件 | 改动 |
| --- | --- |
| `source/vnview.h` | typedef、4 参数构造 + 析构、3 个新成员、`renderBackground()` 声明、`#include <map>` |
| `source/vnview.cpp` | `playBgm` 假回调、构造注入、析构释放、背景查缓存/解析/加载/铺屏、render 分支顺序 |
| `source/main.cpp` | `AssetResolveContext` / `resolveAssetPath`、view 构造注入；`Graph` 仍先于 `view` |
| `docs/galgame-authoring-guide.md` | 末尾新增 §12（纯追加） |

未改：`stage.h`、`cue.h`、任何测试、`romfs/`、`examples/`。

`git diff --stat`：

```text
 docs/galgame-authoring-guide.md | 39 +++++++++++++++++++++++++++++++
 source/main.cpp                 | 22 +++++++++++++++++-
 source/vnview.cpp               | 51 +++++++++++++++++++++++++++++++++++--
 source/vnview.h                 | 12 +++++++++-
 4 files changed, 120 insertions(+), 4 deletions(-)
```

## 自审发现

1. **完整性**：brief Step 1–7 全部落地；Interface 签名逐字一致；无新增 host 用例（按要求）。
2. **可见行为保持**：错误画面分支在 `renderBackground()` 之前并直接 `return`，黑底红字不被背景覆盖；HUD 文案、选项面板颜色/布局、结局遮罩与文案、`renderBody()` 的 `mStage.pageSize()` 起点、正文颜色/行高/坐标均未改（diff 仅为插入）。
3. **不过度构建**：4 个 brief 指定文件，无额外 API / 重构 / 配置变更；SE / BGM 均日志回调；未碰 core / 测试 / 资源。
4. **生命周期**：`Graph graph;` 先于 `VnView view;` 声明；`resolve_ctx` 先于两者声明，逆序析构时 view → graph → ctx，覆盖需求。
5. **健壮性**：背景 assetId 为空、回调缺失、解析失败、加载失败均早退并打日志，不崩溃；缓存按 assetId 命中，避免重复加载。
6. **构建证据**：Switch 三条命令零警告输出（tail 关键行 EXIT=0），host 150/0/0；`git diff --check` 无输出（无空白错误）。
7. **文档准确性**：§11 原文未改；新节明确「背景图来自 manifest `assets` 映射」与未实现项归属；将「样例包实机可加载」改为更准确的「已打入 RomFS、加载路径可走通」，避免过度声称实机验证。

## 问题

1. **观察（未改动，遵循 brief）**：`main` 在退出前显式 `SDL_DestroyRenderer(ren)` / `SDL_Quit()`，而 `VnView` 是局部对象，其析构在 `main` 返回后才执行。若本轮缓存过纹理，析构时的 `SDL_DestroyTexture` 可能作用于已被 renderer 释放的纹理。brief 明确要求「析构释放纹理缓存、不 close font/renderer，仍由 main 管理」，且要求主循环其余部分不变，故本任务按 brief 实现、未重排 main 清理顺序。若控制器裁定需消除该隐患，最小方案是把 view 与循环包进内层作用域，让 view 在 renderer 销毁前析构（不影响任何可见行为）。
2. 无其它阻塞问题；无测试失败；无构建失败。

---

## 控制器裁定后修复（acdb0c1）

控制器核实上述第 1 项为真实生命周期违规，要求审查前修复。已按裁定完成，单独提交：`acdb0c1 fix: destroy VnView before SDL renderer teardown`（仅改 `source/main.cpp`，49 行增删，纯缩进 + 控制流重排）。

### 改了什么

- 在 `AssetResolveContext resolve_ctx` 之前开内层作用域 `{`，把 `resolve_ctx` / `Graph graph` / `VnView view`、脚本加载失败的错误画面循环与正常主循环全部纳入该作用域；在 `TTF_CloseFont(font)` 之前闭合 `}`。
- 错误分支去掉原有的 5 行清理调用与 `return 1`，改为设置 `bool script_failed = true;`（该标志声明在内层作用域之前）；出作用域后走**唯一一份**统一清理代码（保持原顺序 `TTF_CloseFont` → `assetsShutdown` → `SDL_DestroyRenderer` → `SDL_DestroyWindow` → `SDL_Quit`），最后 `return script_failed ? 1 : 0;`。正常路径同样落到这份清理代码后返回 0。没有重复清理、没有 `goto`。
- `Graph graph;` 仍在 `VnView view;` 之前；`resolve_ctx` 先于两者声明，生命周期覆盖 view。VnView / Stage / 测试 / 资源 / 可见行为（HUD、选项、错误画面、正文）均未改动。

### 控制流如何保证 view 先析构

内层作用域结束时按声明逆序析构：`view` → `graph` → `resolve_ctx`，全部发生在 `}` 处；`TTF_CloseFont(font)` / `assetsShutdown()` / `SDL_DestroyRenderer(ren)` 等调用位于 `}` 之后。两条路径（脚本失败 / 正常结束）都必须先走出 `}` 才能到达清理代码，因此 `~VnView()` 的 `SDL_DestroyTexture` 一定早于 renderer 释放。错误画面循环本身仍在 view 存活期间执行，`renderFatal` 使用的 font / renderer 仍有效。

### 验证：Switch 三重构建（默认 → 样例 → 默认恢复）

```text
$ "F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=\${PIPESTATUS[0]}"
Calculating metadata...
Writing F:/ai/game_dev/romfs/.gitkeep to RomFS image...
built ... game_dev.nro
EXIT=0

$ cd /f/ai/game_dev && git status --short romfs && echo "STATUS_EXIT=$?"
STATUS_EXIT=0
```

```text
$ "F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make ROMFS=examples/sample_gamepack 2>&1 | tail -3; echo EXIT=\${PIPESTATUS[0]}"
Writing F:/ai/game_dev/examples/sample_gamepack/manifest.json to RomFS image...
Writing F:/ai/game_dev/examples/sample_gamepack/script/story.graph.json to RomFS image...
built ... game_dev.nro
EXIT=0

$ cd /f/ai/game_dev && git status --short romfs && echo "STATUS_EXIT=$?" && grep -a -o "gfx/bg/sample_bg.png" game_dev.nro | head -2
STATUS_EXIT=0
gfx/bg/sample_bg.png
gfx/bg/sample_bg.png
```

```text
$ "F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=\${PIPESTATUS[0]}"
Calculating metadata...
Writing F:/ai/game_dev/romfs/.gitkeep to RomFS image...
built ... game_dev.nro
EXIT=0

$ cd /f/ai/game_dev && git status --short romfs && echo "STATUS_EXIT=$?" && grep -a -c "sample_bg.png" game_dev.nro || echo "NO_SAMPLE_BG_IN_DEFAULT_NRO"
STATUS_EXIT=0
0
NO_SAMPLE_BG_IN_DEFAULT_NRO
```

三条 EXIT=0；三条后 `git status --short romfs` 均无输出（`STATUS_EXIT=0`）；样例包背景确认进入 nro，默认产物已恢复。

### 验证：host 回归（一次）

```text
$ cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe" | tail -6
ninja: no work to do.
[PASS] validator_single_unconditional_auto_is_fine
[PASS] validator_undeclared_flag_ref_error
[PASS] validator_undeclared_symbol_ns_variants
[PASS] validator_unreachable_node_warning
[PASS] validator_version_mismatch_error
150 个测试，0 个失败，0 处断言失败
```

### 提交

```text
$ git add source/main.cpp && git commit -m "fix: destroy VnView before SDL renderer teardown" && git log -2 --oneline
[m3-presentation-loop acdb0c1] fix: destroy VnView before SDL renderer teardown
 1 file changed, 49 insertions(+), 49 deletions(-)
acdb0c1 fix: destroy VnView before SDL renderer teardown
d4c7cf7 feat: render background from stage snapshot and document M3 boundary
```

### 修复后自审

- 原报告「问题 1」已消解：禁区由作用域边界从结构上保证，不依赖调用顺序的约定。
- 控制流复杂度：只多一个 bool 与 else 分支，错误路径由「分支内清理 + 立即 return」变为「分支内置标志 → 出作用域 → 统一清理 + return 1」；无嵌套 return、无重复清理语句。
- `git diff --check` 无输出；构建零警告（`tail -3` 关键行未见 warning）。

---

## 最终全分支审查后 fix-wave（2ad20e7）

最终审查结论为 **With fixes**：两项 Important 合并前必修，其余 Minor 由控制器裁定延后。本轮作为唯一修复代理，一次处理两项，未派任何子代理，未触碰任何延后项。

- 分支：`m3-presentation-loop`，BASE `acdb0c1`
- 提交：`2ad20e7eb55cff9ba114bafef730a9e5c7919d89`（`fix: cover full-history replay and negative-cache failed backgrounds`）
- 改动文件：`tests/test_stage.cpp`、`source/vnview.cpp`、`source/vnview.h`（共 3 个，41 增 10 删）
- 状态：DONE（host 150/0/0；Switch 三条 EXIT=0）

### Fix 1 — `tests/test_stage.cpp:600-625`：恢复重演测试真正覆盖 Review Focus #1

**审查问题**：原用例把背景声明放在入口节点 S_01（`bg_A`），回溯目标 S_02 自身无背景声明。此时「沿完整 `history` 重演」与错误的「只重演入口 + 当前节点」都会得到 `bg_A`，测试无法区分二者。

**修法**：改用四节点链 `MakeChoiceChain`：

| 节点 | 声明 | 角色 |
| --- | --- | --- |
| S_01 | `scene.background.assetId = bg_A` | 入口（错误实现会停在这里） |
| S_02 | `scene.background.assetId = bg_B` | 中间节点（非入口、非当前），携带待验证累积值 |
| S_03 | 无背景声明 | 中间节点 |
| S_04 | 无背景声明 | 回溯目标 / 当前节点 |

在推进到 S_04 的过程中按已消费边数记录检查点（步 0/1/2/3），`RewindToStep(stage.session(), store, 3, step)` 回溯到 S_04，再 `stage.onAfterRestore(step)`。断言：

- `stage.nodeId() == "S_04"`，`stage.content().dialogue.text == "d"`
- `stage.presentation().background_asset_id == "bg_B"`（来自中间节点 S_02）
- `stage.presentation().node_id == "S_04"`，`stage.error().empty()`

**区分力**：完整重演得到 `bg_B`；若只重演入口 + 当前节点，则入口 `bg_A` + 当前无声明 = `bg_A`，与断言冲突。故该用例现在能真正区分两种实现。用例数不变（仍为 150）。

### Fix 2 — `source/vnview.cpp:157-172`：背景解析/加载失败负缓存

**审查问题**：失败分支每帧重跑 `ResolveAsset` + `loadTexture` 并打印日志；作者写错 assetId 映射或素材缺失时会以帧率刷屏日志并重复文件 I/O。

**修法**：

- `source/vnview.h`：新增 `#include <set>` 与成员 `std::set<std::string> mFailedAssets;`（C++11、确定性容器）。
- `source/vnview.cpp` `renderBackground()`：在空 assetId 早退之后加入 `mFailedAssets.find(asset_id)` 命中即静默 `return`；三条失败路径（resolver 缺失 / 解析路径为空 / `loadTexture` 返回空）在打日志前各自 `mFailedAssets.insert(asset_id)`。

**语义保持**：失败只尝试一次；仍跳过绘制、不崩溃、不阻断正文；按 assetId 为键，assetId 切换后仍可重试（只对该 assetId 静默跳过），不影响成功素材走 `mTextures` 缓存。

### 验证：host 全量测试

命令与原始输出：

```text
$ export MSYS_NO_PATHCONV=1 && export INCLUDE='...' && export LIB='...' && cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe" | tail -8
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
[2/2] Linking CXX executable core_tests.exe
[PASS] validator_rejects_unknown_guard_kind
[PASS] validator_router_without_fallback_warning
[PASS] validator_single_unconditional_auto_is_fine
[PASS] validator_undeclared_flag_ref_error
[PASS] validator_undeclared_symbol_ns_variants
[PASS] validator_unreachable_node_warning
[PASS] validator_version_mismatch_error
150 个测试，0 个失败，0 处断言失败
```

Exit Code = 0；用例数 150 不变，仅改一个用例的图形与断言。

### 验证：Switch 三重构建（默认 → 样例 → 默认恢复）

统一入口 `"F:/devkitPro/usr/bin/bash.exe" -lc ...`，每条 timeout 600000ms。

1) 默认构建

```text
$ "F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=\${PIPESTATUS[0]}"
Calculating metadata...
Writing F:/ai/game_dev/romfs/.gitkeep to RomFS image...
built ... game_dev.nro
EXIT=0
$ cd /f/ai/game_dev && git status --short romfs && echo "STATUS_EXIT=$?"
STATUS_EXIT=0
```

2) 样例包构建

```text
$ "F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make ROMFS=examples/sample_gamepack 2>&1 | tail -3; echo EXIT=\${PIPESTATUS[0]}"
Writing F:/ai/game_dev/examples/sample_gamepack/manifest.json to RomFS image...
Writing F:/ai/game_dev/examples/sample_gamepack/script/story.graph.json to RomFS image...
built ... game_dev.nro
EXIT=0
$ cd /f/ai/game_dev && git status --short romfs && echo "STATUS_EXIT=$?" && grep -a -c "sample_bg.png" game_dev.nro
STATUS_EXIT=0
4
```

3) 默认恢复

```text
$ "F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=\${PIPESTATUS[0]}"
Calculating metadata...
Writing F:/ai/game_dev/romfs/.gitkeep to RomFS image...
built ... game_dev.nro
EXIT=0
$ cd /f/ai/game_dev && git status --short romfs && echo "STATUS_EXIT=$?" && grep -a -c "sample_bg.png" game_dev.nro || echo "NO_SAMPLE_BG_IN_DEFAULT_NRO"
STATUS_EXIT=0
0
NO_SAMPLE_BG_IN_DEFAULT_NRO
```

三条 EXIT=0；三条后 `git status --short romfs` 均无输出；样例背景进入样例 nro，默认产物已恢复。

补充取证（确认 `vnview.cpp` 参与编译无警告/错误）——`tail -3` 不覆盖编译行，另做一次全量输出过滤：

```text
$ "F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | grep -i -E 'vnview|error|warning' ; echo EXIT=\${PIPESTATUS[0]}"
vnview.cpp
EXIT=0
```

本次补充构建后 `git status --short romfs` 仍为空，`STATUS_EXIT=0`。

### 自审：未触碰延后项

`git diff --stat`（提交前）：

```text
 source/vnview.cpp    |  7 +++++++
 source/vnview.h      |  3 +++
 tests/test_stage.cpp | 41 +++++++++++++++++++++++++++++++----------
 3 files changed, 41 insertions(+), 10 deletions(-)
```

- `stage.h` 未进入 diff → `replaySnapshot` 自赋值（stage.h:360-375 / 155）、`onAfterRestore` Error 分支 `mStep` 一致性（stage.h:147-152）均未触碰。
- 未为 `video` / `screen_effects` 与同槽角色覆盖补充测试；stage.h 长度、构建证据 `tail -3` 表述及其它 Minor 均未改动。
- 本报告为**纯追加**，原有 Task 3 报告与控制器裁定后修复章节逐字未改。
- `git diff --check` 无输出（无空白错误）。
