### Task 3: SwitchBackend 实现

**Files:**
- Create: `source/platform/switch_backend.h`、`source/platform/switch_backend.cpp`
- Create: `source/platform/bgm_dedup.h`（header-only 纯逻辑，只含 `<string>`，不 include 平台头）
- Test: `tests/test_switch_backend_contract.cpp`（由 `test_main.cpp` 追加 include；只测纯逻辑，不链接 switch_backend.cpp，因为后者含 `<switch.h>` 无法在 host 编译）
- 注意：`switch_backend.cpp` 由 Switch `Makefile` 的 `SOURCES := ... source/platform` 自动纳入构建，**不要**加进 `tests/CMakeLists.txt`。

**Interfaces:**
- Consumes: Task 2 的 `PlatformBackend` / `AudioSink` / `InputMask` 全部签名。
- Produces: `class SwitchBackend : public platform::PlatformBackend` 与内部 `class SwitchAudioSink : public platform::AudioSink`；`SwitchBackend()` 构造不做 IO，`init()` 才初始化平台。`switch_backend.h` 只 include `platform_backend.h` 与标准头，**不得** include `<switch.h>` 或 SDL 头（libnx 调用只在 .cpp）。
- 去重判定放 `source/platform/bgm_dedup.h` 的 header-only 纯函数 `inline bool ShouldPlayBgm(const std::string &requested, const std::string &active, bool play)`：`play && !requested.empty() && requested == active` 时返回 false，否则 true。

- [ ] **Step 1: 写失败测试**

在 `tests/test_switch_backend_contract.cpp` 追加（include `platform/bgm_dedup.h`）：
- `switch_backend_same_bgm_is_deduped`：`ShouldPlayBgm("a.wav","a.wav",true)==false`。
- `switch_backend_new_bgm_is_played`：`ShouldPlayBgm("b.wav","a.wav",true)==true`。
- `switch_backend_stop_is_always_applied`：`ShouldPlayBgm("a.wav","a.wav",false)==true`。
- `switch_backend_empty_request_never_plays`：`ShouldPlayBgm("","a.wav",true)==true`（空路径视为停止/清场，不去重）。

- [ ] **Step 2: 验证 RED**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 编译失败（`ShouldPlayBgm` 不存在）。

- [ ] **Step 3: 实现 `SwitchBackend`**

`init()` 顺序：SDL video（窗口 1280×720，优先 SOFTWARE 再 ACCELERATED）→ `romfsInit()` → `TTF_Init()` → `SDL_InitSubSystem(SDL_INIT_AUDIO)` → `Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048)` + `Mix_AllocateChannels(8)` → `hidInitialize()` + `hidSetSupportedNpadStyleSet(0x1FF)` + `padInitializeDefault()`。任一 video/romfs 失败返回 false；音频子系统或 `Mix_OpenAudio` 失败**不致命**，记日志并设 `audio_ok_=false`，此时 `audio()` 返回 `nullptr`，main 侧静音继续（设计 §5.2 定案）。

`pollInput()`：`padUpdate` + `padGetButtonsDown` 后按 Task 2 枚举映射 A/B/方向键/Plus；`running()` = `appletMainLoop()`；`nowMs()` = `SDL_GetTicks()`；`present()` = `SDL_RenderPresent(renderer_)`；`rendererHandle()` 返回 `renderer_`；`loadFont(path,size)` 用 `TTF_OpenFont` 并存入成员 `fonts_` 列表，失败返回 nullptr 且记日志；`shutdown()` 逆序释放字体/音乐/音效/mixer/TTF/romfs/renderer/window，`SDL_Quit()`，句柄置空，可重复调用安全。

`AudioSink` 实现：`playBgm` 先按 `ShouldPlayBgm(path, active_, play)` 去重；`play=true` 时 `Mix_LoadMUS(path)`（缓存于 `std::map`）+ `Mix_FadeInMusic(music, loop? -1 : 0, fade_ms)`，`play=false` 时 `Mix_FadeOutMusic(fade_ms)`（fade_ms=0 用 `Mix_HaltMusic()`）并清空 `active_`；`playSe` 用 `Mix_LoadWAV` 缓存 + `Mix_PlayChannel(-1, chunk, 0)`，volume 0..100 → SDL 0..128（`Mix_VolumeChunk(chunk, mapped)`）；`setVolumes` 用 `Mix_VolumeMusic(mapped)` 与 `Mix_Volume(-1, mapped)`；`activeBgmPath()` 返回 `active_`。`loadFont`/音频缓存按路径复用，按包切换由 main 在切包时调用 `audio()` 的 stop 逻辑清场。

`readFile` 用 `FilesystemResourceProvider` 同语义 stdio；`saveFilePath()/logPath()` 分别返回 `sdmc:/game_dev_save.json` 与 `sdmc:/game_dev.log`；`log()` 写日志并立即 fflush。

- [ ] **Step 4: 验证 GREEN**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 四个新用例 PASS，183 既有用例全绿（总 187）。
Run: devkitPro 编译验证（仅编译，不运行）：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"`
Expected: EXIT=0（`main.cpp` 尚未接线，本任务仅确认新文件参与 Switch 构建且无平台头违规）。

- [ ] **Step 5: Commit**

```bash
git add source/platform/switch_backend.h source/platform/switch_backend.cpp source/platform/bgm_dedup.h tests/test_switch_backend_contract.cpp tests/test_main.cpp
git commit -m "feat: implement Switch platform backend"
```

---

