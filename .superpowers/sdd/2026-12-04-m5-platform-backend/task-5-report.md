# Task 5 报告：main 改用后端编排 + 真实音频与设置消费

## 实现内容

- `source/main.cpp` 完全移除 `<SDL2/SDL.h>` / `<switch.h>` 及所有 SDL/libnx 类型（无 `SDL_*` / `TTF_*` / `Mix_*` / `PadState` / `HidNpadButton_*` / `appletMainLoop`）。只保留 `void*` 不透明句柄与 `platform::InputMask`，直接消费 `platform_backend.h` 与 `SwitchBackend`。
- 构造 `SwitchBackend backend` 后第一时间 `backend.log("G1 start")`（log 在 init 前可用），`init()` 失败即记 `G2 BACKEND_INIT_FAIL` 并返回 1；所有原 `logStep` 调用换成 `backend.log`。视频、romfs、TTF、hid、mixer 全部由 backend 单点初始化；退出调用 `backend.shutdown()`（析构重复调用安全），不再自行关字体或调 SDL_Quit。
- 每帧只 `backend.pollInput()` 一次，生成的 InputMask 分发给 Shell、`VnView::update`、`runFatal`；`appletMainLoop` → `backend.running()`，`SDL_GetTicks` → `backend.nowMs()`，`SDL_RenderPresent` → `backend.present()`。Plus 路由未变：游戏中提交进度回 Title，菜单/Fatal 中退出。
- 注入无捕获静态回调 `playSeCallback` / `playBgmCallback`，上下文含 `PlatformBackend*` / `const GamePack*` / `AssetResolveContext*`；`audio()==nullptr` 时两个回调与 `setVolumes`/BGM 同步/清场全部跳过，静音继续。SE cue 的 `volume` 原样传给 `AudioSink::playSe`。
- 进入 `runGame` 时用 `shell::detail::LoadSettings(settings_backend)` 读取 `settings`，以 `ReadingSettings{text_speed, auto_advance}` 构造 9 参 `VnView`，并把 `bgm_volume` / `se_volume` 经 `setVolumes` 下发。恢复路径仍严格 `attach(graph)` → `LoadSlotSave` → `StepUntilSuspendOrEnd` → `onAfterRestore`，绝不先 `load`。
- BGM：进入游戏成功后按 Stage 快照强制同步（`bgm_active` 时解析 `bgm_asset_id` 并 `playBgm(path,true,0,loop)`，否则 `playBgm("",false,0,false)`）；`runGame` 的所有退出路径（加载失败、Plus、Ended、Error/Dismiss）统一在返回前 `playBgm("",false,0,false)`。同名去重交给 `AudioSink`，main 不做去重。
- 字体：`ChooseShellFont` 等选择逻辑不动，改用 `backend.loadFont(path, kFontSize)` 并持有 `void*`；路径空或加载失败时记日志、Shell/Fatal 只画纯色、阻止进入游戏循环，进入前 Fatal。无自行 `TTF_CloseFont`。
- `source/shellview.h/.cpp` 新增 `renderFatalScreen(void*, void*, const std::string&)`：内部 `static_cast` 并复用 `wrapText` / `drawText`，只绘制不 present，main 经 `backend.present()` 提交。
- `source/assets.h/.cpp` 删除 `assetsInit` / `assetsShutdown` / `logStep` 及其 romfs / TTF / mixer 初始化状态，只留纹理 / 字体 / 音效 / 绘字纯 SDL 工具；`vnview.*` 与 `shellview.cpp` 未调用被删接口，未改其输入/句柄逻辑。

## 验证

| 阶段 | 命令 | 结果 |
| --- | --- | --- |
| 宿主测试 | 注入 MSVC + SDK 环境后 `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe` | `189 个测试，0 个失败，0 处断言失败`，EXIT=0；无新增测试 |
| 平台头隔离 | `grep -REn "switch.h\|SDL2/" source/core source/presentation source/shell` | 仅命中两处注释中“不依赖 … switch.h …”的说明（brief 明示不算命中）；无代码命中 |
| Switch 构建 1（default） | `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make && make clean && make ROMFS=examples/sample_gamepack && make clean && make"` | `BUILD_DEFAULT=0` |
| Switch 构建 2（sample） | 同上第二条 `make ROMFS=examples/sample_gamepack` | `BUILD_SAMPLE=0` |
| Switch 构建 3（default） | 同上第三条 `make` | `BUILD_DEFAULT2=0`；`romfs/` 仅 `.gitkeep` |

三次构建无编译警告；sample 构建打包了 `examples/sample_gamepack` 的资源，最终 default 构建回到仅 `.gitkeep`。宿主构建期间的 `reg.exe` 安全策略提示来自 MSVC 环境脚本探测，属无害警告。

## 变更文件

- `source/main.cpp`
- `source/assets.h`、`source/assets.cpp`
- `source/shellview.h`、`source/shellview.cpp`（controller ruling 扩展）

提交：`e4e1306 feat: drive main through platform backend with real audio`（5 files changed, 221 insertions(+), 251 deletions(-)）。

## 自审结论

- 逐条核对 brief Step 1–5 与全部 controller rulings：`audio()` 空指针防护、cue volume 倍率透传、BGM 强制同步与全路径清场、字体句柄由后端持有、Fatal 适配层、单一初始化点、内层析构顺序（view → graph → audio_ctx → resolve_ctx；纹理随 view 早于 renderer/font）均到位。
- `main.cpp` 中 grep 不到任何 SDL/libnx 类型或旧初始化/日志调用；每帧输入只采一次；`shell::ShellMode::Fatal` 仍按 A/B 退出，游戏 Plus 仍提交进度回标题。
- 未触碰 `source/core/`、`source/presentation/`、`source/shell/` 的实现；无异常/RTTI、C++11 约束保持；manifest `format_version` 与 `settings` / `packs/<pack_id>/` 键未变；未新增 host 测试。

## Concerns

1. 纯工具 `loadSound` / `playSound` 现在不再持有 `gAudioOk`，若外部在 mixer 未初始化时直接调用，SDL_mixer 会返回失败但不会崩溃；当前代码无调用方，音频初始化仍只在 backend 一处，符合 brief 的“保留纯工具”要求。
2. `backend.readFile(index_path, raw)` 替代了原先的 `provider.read`（内部同样走 `FilesystemResourceProvider` 语义），包/manifest 加载仍用原 provider；行为一致但可观察为多一次 provider 临时对象构造。
3. 仅完成 Switch 编译验证，未做实机运行验证（音频设备/BGM 淡入听感无法在当前环境覆盖）。

