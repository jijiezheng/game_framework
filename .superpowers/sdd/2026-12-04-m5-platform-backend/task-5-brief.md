### Task 5: main 改用后端编排 + 真实音频与设置消费

**Files:**
- Modify: `source/main.cpp`
- Modify: `source/assets.h`、`source/assets.cpp`（删除 romfs / mixer 初始化，保留纹理/字体/音效工具）

**Interfaces:**
- Consumes: Task 2 `PlatformBackend` 全接口；Task 3 `SwitchBackend`；Task 4 `VnView` 9 参构造、`update(InputMask,float)`、`ShellViewRenderer(void*,void*)`；Task 1 `ReadingPace`；既有 `shell::detail::LoadSettings(SaveBackend&)`（`shell.h` 中位于 `namespace detail`，返回 `ShellSettings{text_speed,bgm_volume,se_volume,auto_advance}`）。
- Produces: 无对外新接口；本任务交付可构建的 Switch 入口。

- [ ] **Step 1: 改造 main 的平台初始化**

删除 `#include <SDL2/SDL.h>` 与 `#include <switch.h>`，改为 `#include "platform/switch_backend.h"`。用 `SwitchBackend backend; if (!backend.init()) { return 1; }`（日志用 `backend.log`）；字体改为 `void *font_handle = backend.loadFont(chosen_font, kFontSize)`，原 `resolveContainerPath` / `ChooseShellFont` / `ResolvePackFont` 逻辑保持不动，`TTF_CloseFont` 调用删除（由 backend shutdown 统一释放）。`appletMainLoop()` → `backend.running()`；`SDL_GetTicks()` → `backend.nowMs()`；`SDL_RenderPresent(ren)` → `backend.present()`；`padUpdate/padGetButtonsDown/HidNpadButton_*` → 每帧一次 `platform::InputMask down = backend.pollInput()`，Shell 与 VnView 分别消费。退出路径调用 `backend.shutdown()` 替代 `assetsShutdown/SDL_DestroyRenderer/SDL_DestroyWindow/SDL_Quit`。

- [ ] **Step 2: 接线真实音频与设置消费**

在 `runGame` 注入两个 lambda 风格的静态回调（C++11 函数指针要求无捕获）：context 指向一个含 `PlatformBackend*`、`const GamePack*` 与 `AssetResolveContext*` 的小结构；回调内用 `resolveAssetPath` 把 asset_id 解析成完整路径，再调 `backend->audio()->playSe/playBgm`。构造 `VnView` 时用 Task 4 的 9 参构造传入回调与 `ReadingSettings settings = shell::detail::LoadSettings(settings_backend)`。进入游戏成功后按快照强制同步 BGM：`bgm_active` 为真则解析 `bgm_asset_id` 并 `playBgm(path,true,0,loop)`，为假则 `playBgm("",false,0,false)`；`runGame` 返回前一律 `playBgm("",false,0,false)`（Plus / Ended / Error 全退出路径）。进入游戏前调 `backend.audio()->setVolumes(settings.bgm_volume, settings.se_volume)`（audio() 为 null 时跳过）。

- [ ] **Step 3: assets.* 退化**

删除 `assets.cpp` 中的 `romfsInit/romfsExit` 与 mixer 初始化（`assetsInit/assetsShutdown` 整体移除），保留 `loadTexture/loadFont/playSound/drawText` 等纯 SDL 工具；`logStep` 从 `assets.*` 移除，改用 `backend.log`。检查 `source/vnview.cpp` 与 `source/shellview.cpp` 对 `assets.h` 的 include 只用到 `drawText`/`loadTexture`/`wrapText`，如有 `assetsInit/logStep` 调用须改为不调用。

- [ ] **Step 4: 全量验证**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 189/189 全绿。
Run: `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make && make clean && make ROMFS=examples/sample_gamepack && make clean && make"`
Expected: 三次 EXIT=0，`romfs/` 仅 `.gitkeep`。
Run: `grep -REn "switch.h|SDL2/" source/core source/presentation source/shell`
Expected: 无输出（注释里说明「不依赖」不算命中）。

- [ ] **Step 5: Commit**

```bash
git add source/main.cpp source/assets.h source/assets.cpp
git commit -m "feat: drive main through platform backend with real audio"
```

---

