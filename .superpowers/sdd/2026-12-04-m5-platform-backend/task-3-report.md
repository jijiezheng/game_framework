# Task 3 报告：SwitchBackend 实现

## 实现内容

新增 `SwitchBackend`（`source/platform/switch_backend.{h,cpp}`）与 header-only 去重函数 `ShouldPlayBgm`（`source/platform/bgm_dedup.h`），逐字实现 Task 2 的 `platform::PlatformBackend` / `AudioSink` 全部签名。

- 构造不做 IO；`init()` 按 SDL video（1280×720，SOFTWARE→ACCELERATED）→ romfs → TTF → SDL audio → `Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048)` + `Mix_AllocateChannels(8)` → `hidInitialize` / `hidSetSupportedNpadStyleSet(0x1FF)` / `padInitializeDefault` 顺序执行。video/romfs/TTF 失败返回 false；音频任一环节失败只写日志，`audio()` 返回 `nullptr`，静音继续。
- `pollInput()` 映射 A/B/方向键/Plus → `platform::InputMask`；`running()` = `appletMainLoop()`；`nowMs()` = `SDL_GetTicks()`；`present()` / `rendererHandle()` 用 `renderer_`；`loadFont` 按路径+字号缓存并持有字体，`shutdown()` 统一释放且可重复调用。
- 内部 `SwitchAudioSink`：`playBgm` 用 `ShouldPlayBgm` 去重，BGM/SE 用 `std::map` 按路径缓存，停止时 fade-out/fade-halt 并清 `active_`；`playSe` 的 cue volume（0..1）按 0..100→0..128 映射后 `Mix_VolumeChunk`，`setVolumes` 用 `Mix_VolumeMusic` / `Mix_Volume(-1, ...)`。
- `log()` 直接 stdio 打开 `sdmc:/game_dev.log`（首次 "w"、后续 "a"），写后立即 `fflush`，**init 前即可用**；`saveFilePath()` 返回 `sdmc:/game_dev_save.json`；`readFile` 委托 `FilesystemResourceProvider` 保持同语义。
- `switch_backend.h` 只 include `platform_backend.h` + `<map>/<string>/<vector>`；`<switch.h>` 与 SDL 头只在 `.cpp`。未改 `tests/CMakeLists.txt`；`switch_backend.cpp` 由 Makefile 的 `source/platform` 自动纳入 Switch 构建。

## 测试与结果

| 阶段 | 命令 | 结果 |
| --- | --- | --- |
| RED | `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe` | 编译失败 C1083（`platform/bgm_dedup.h` 不存在），BUILD_EXIT=2 |
| GREEN（host 全量） | 同上 | 4 个新用例全 PASS；187 个测试、0 失败、0 断言失败；BUILD_EXIT=0，TEST_EXIT=0 |
| GREEN（Switch 编译） | `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"` | `switch_backend.cpp` 参与编译并链接；SWITCH_EXIT=0 |

GREEN 中新用例输出：
```
[PASS] switch_backend_empty_request_never_plays
[PASS] switch_backend_new_bgm_is_played
[PASS] switch_backend_same_bgm_is_deduped
[PASS] switch_backend_stop_is_always_applied
187 个测试，0 个失败，0 处断言失败
```

## TDD 证据

### RED
命令（含 task-2-report.md 的 MSVC/SDK 环境脚本，PowerShell 5.1 以 `;` + `if ($LASTEXITCODE -eq 0)` 等价串联）：
```
. 'C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1'; cmake --build tests/build -j 4
```
输出：
```
F:\ai\game_dev\tests\test_switch_backend_contract.cpp(7): fatal error C1083:
无法打开包括文件: "platform/bgm_dedup.h": No such file or directory
ninja: build stopped: subcommand failed.
BUILD_EXIT=2
```
预期失败原因：此时只写入了测试文件与 `test_main.cpp` 的 include，去重函数头尚不存在，编译必然失败，证明测试确实驱动待实现行为。

### GREEN
命令：
```
. 'C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1'; cmake --build tests/build -j 4; ./tests/build/core_tests.exe
```
输出摘要：`test_main.cpp` 编译、链接成功；4 个 `switch_backend_*` 用例全 PASS；`187 个测试，0 个失败，0 处断言失败`；`TEST_EXIT_CODE=[0]`。既有 183 用例保持全绿。构建中的 C4530 是既有 `test_file_save_backend.cpp` 的 STL 警告，非本次引入。

## Switch 构建

devkitPro MSYS2 命令（plain Git Bash make 不适用）：
```
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"
```
输出包含 `switch_backend.cpp`、`linking game_dev.elf`、`built ... game_dev.nro`，`SWITCH_EXIT=0`。无编译警告。

## 变更文件

- `source/platform/switch_backend.h`（新增）
- `source/platform/switch_backend.cpp`（新增）
- `source/platform/bgm_dedup.h`（新增）
- `tests/test_switch_backend_contract.cpp`（新增）
- `tests/test_main.cpp`（追加一行 include）

提交：`4d50ec1 feat: implement Switch platform backend`（5 files changed, 474 insertions(+)，仅上述 5 个文件；`tests/CMakeLists.txt` 未改未 staging）。

## 自审结论

- 完整性：brief Step 3 逐条对应；初始化顺序、非致命音频降级、输入映射、日志预 init 可用、BGM 去重/清场、字体与音频缓存、逆序 shutdown 均实现。
- 质量/纪律：C++11、`-fno-exceptions -fno-rtti`（Switch CXXFLAGS 与 MSVC `/EHs-c- /GR-` 均通过）；无异常、无 RTTI；`std::map` 缓存保证确定性；无新增 CMake target；平台头隔离经 grep 验证（测试文件中的 `<switch.h>` 仅为注释说明，非 include）。
- 测试卫生：4 个用例只依赖 header-only 纯函数，不链接平台实现；命名沿用 `switch_backend_` 前缀；无文件/状态副作用。
- 边界：空路径停止请求不去重；`play=false` 总能清 `active_`；构造不做 IO；重复 `shutdown()` 所有句柄判空；init 中途失败经 `shutdown()` 回收已初始化子系统。

## Concerns

1. `playSe(path, double volume)` 的 volume 按 `SeCue::volume` 默认 1.0 的 0..1 倍率解释，再经 0..100→0..128 映射到 `Mix_VolumeChunk`，与 `setVolumes(se)` 的全局 channel 音量相乘；brief 只写「volume 0..100 → SDL 0..128」而未明说 double 的刻度。若调用方传 0..100 数值会听感偏大，需 Task 5 接线时确认。
2. `Mix_FadeInMusic(music, loops, 0)` 在 fade_ms=0 时按 brief 字面直接调用（未改走 `Mix_PlayMusic`）；SDL_mixer 对 0ms fade-in 行为在 Switch 上尚未实机验证。
3. `TTF_Init()` 失败按 fatal 处理（brief 只明列 video/romfs 失败 fatal）；无字体的 Fatal 画面也无法绘制，故与既有 M4 行为一致。
4. `hidExit()` 在 shutdown 中对称调用（brief 的逆序清单未列出），平台头文件约束无违规且 Switch 编译通过。
