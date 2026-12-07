# Web / Emscripten 构建与浏览器烟测清单

> 状态：**清单与脚本已落地，实际构建 / 浏览器烟测未执行**（本机无 emcc/emsdk、无 playwright）。
> 本文件固化 `tests/web_smoke.mjs` 的 8 步断言、默认资源包、诊断入口和已知限制。宿主回归基线为 **542/542，0 失败**。

---

## 0. 前置条件（当前均不满足）

| 条件 | 当前状态 |
| --- | --- |
| `emcc` / emsdk | 未安装；`build_web.sh` 未运行 |
| `web/index.html`、`web/game.js`、`web/game.wasm`、`web/game.data` | 不存在；`bash tools/check_web_build.sh` 预期 RED（首个 `test -f` 即退出 1） |
| `playwright` | 未安装；`node tests/web_smoke.mjs` 在 import 阶段 `ERR_MODULE_NOT_FOUND` 即失败 |
| Chrome | `C:/Program Files/Google/Chrome/Application/chrome.exe` 存在 |
| HTTP 服务 | 未启动（不要在没有产物时启动并期待通过） |

工具齐备后：

```bash
bash build_web.sh                  # 默认 PACK_ROOT=gamepack_sd/game_dev；不存在则回退 examples/sample_gamepack
bash tools/check_web_build.sh      # 期望 EXIT=0
python -m http.server 8000 --directory web
cd web && npm install && npm run smoke
# 或仓库根：node tests/web_smoke.mjs
```

烟测第 8 步需要**另一次缺字体构建**，把产物放到 `web/no-font/` 并设 `WEB_SMOKE_NO_FONT_URL`（默认 `http://127.0.0.1:8000/no-font/index.html`）。例如用不含字体的包执行 `bash build_web.sh path/to/no-font-pack` 后把输出复制到 `web/no-font/`。跑完常规烟测后再跑缺字体烟测，避免覆盖主产物。

---

## 1. 外壳契约

- `web_shell.html` 通过 `build_web.sh` 的 `--shell-file web_shell.html` 生成 `web/index.html`；模板中 `{{{ SCRIPT }}}` 是 emcc 文档规定的替换点。脚本产物仍为 `index.js/.wasm/.data`，脚本再复制为 `game.js/.wasm/.data` 供 `check_web_build.sh` 检查。
- 1280×720 canvas，CSS 等比缩放居中（letterbox，不拉伸）。
- DOM 仅承载：canvas、`#progress`、`#start` 启动遮罩、`#diagnostics` 诊断区、触屏虚拟按键。**对白、标题、菜单、选项文字全部由 SDL 画在 canvas 内**，DOM 里查不到。
- 启动：main.cpp 的 `while (backend.running())` 由 Emscripten 运行时自动调用，并用 Asyncify + `emscripten_sleep(1)` 让出事件循环；外壳**不调用 `emscripten_set_main_loop`、`callMain` 或 `noInitialRun`**。点击 `#start` 只创建/恢复一个页面级 `AudioContext`（SDL_mixer 已由 `WebBackend::init` 打开）、隐藏进度条与遮罩、置 `window.__WEB_SHELL_READY__ = true`；在此之前键盘/触屏输入被丢弃。
- 输入路由（唯一路径）：window `keydown` 与触屏按钮都调用 `Module._web_push_key(event.code)`；码值逐字对齐 `source/platform/web_input_map.h`（`Enter` / `Space` / `KeyZ` / `Escape` / `Backspace` / `KeyB` / `ArrowUp` / `KeyW` / `ArrowDown` / `KeyS` / `ArrowLeft` / `KeyA` / `ArrowRight` / `KeyD` / `KeyX` / `Tab`）。main.cpp 不调用 `SDL_PollEvent`，因此不会双投；所有键都不 `preventDefault`（含 `Tab`）。触屏按钮点击处理后立即 `button.blur()`，避免按钮保留焦点时后续 Enter/Space 同时触发默认激活和 window `keydown`（选择 blur 而非在 keydown 中特判 `activeElement`，保持真实键盘路径单一）；虚拟按钮 `tabindex=-1`，不参与 Tab 焦点序列。
- 诊断：`Module.print` / `Module.printErr`、`console.log` / `console.error`、`window.onerror` / `onunhandledrejection`、`Module.onAbort` 都写入 `#diagnostics`。`WebBackend::log()` 经 `EM_ASM` 走 `console.log`，所以 `NO_FONT` / `FATAL` / `G6 SAVE ok` 等日志可见。
- 虚拟 FS：`Module.preRun` 用 `FS.mkdir('/sdmc:')` / `FS.mkdir('/romfs:')`（已存在则忽略）兜底创建目录；正常路径由 `--preload-file "$PACK_ROOT@/sdmc:/game_dev"` 提供。
- 存档：`localStorage['vn_framework_store:sdmc:/game_dev_save.json']` 为唯一浏览器镜像键。

---

## 2. `tests/web_smoke.mjs` 的 8 步断言

1. `page.goto('http://127.0.0.1:8000/index.html')`，收集 `pageerror`，断言为空。
2. `#progress` 存在且初始可见。
3. 点击 `#start`；`#progress` 隐藏；canvas 为 1280×720 且像素非全同色。
4. 连按 `Enter` ×3；canvas PNG 数据摘要变化（推进生效）。
5. 按 `KeyX`；canvas 摘要变化（系统菜单打开）。
6. 再按 `Enter` ×2；`localStorage` 中出现 `vn_framework_store:sdmc:/game_dev_save.json`。
7. 刷新页面，重复 1–3；按 `KeyX` → `Enter` → `Enter`；读档页 canvas 非纯色且摘要不同于刚进入的标题页，存档槽数据仍在，诊断区无 `FATAL`/`NO_FONT`。**注意**：`已保存` 字样画在 canvas 内，脚本不能用 DOM 文本断言，只能以“画面摘要变化 + 存档数据存在”作代理；字样本身由下方人工复核项确认。
8. 缺字体构建页面：`#diagnostics` 出现 `NO_FONT` 或 `FATAL`，canvas 非纯黑/纯色。

脚本用 `chromium.launch({ executablePath: 'C:/Program Files/Google/Chrome/Application/chrome.exe', headless: true })`；Playwright 的 `x` 键产生 DOM `code === 'KeyX'`。

---

## 3. 人工复核项（脚本无法覆盖）

- [ ] 第 7 步读档页槽位文字确实显示“已保存”（canvas 内，人工看图）。
- [ ] 标题页、对白、选项、系统菜单、故事线页文字都只在 canvas 内，DOM 中无对应文本节点。
- [ ] 首次点击 `#start` 后才响应键盘/触屏；音频不因自动播放策略静音。
- [ ] 触屏按钮与键盘产生相同输入语义（方向 / A / B / X / +）。
- [ ] 缺包时页面显示诊断文字而非黑屏；缺字体时显示 `NO_FONT` / `FATAL` 且非黑屏。
- [ ] Switch 回归不受影响：`make clean && make` EXIT=0（本轮未改 C++/Switch 文件）。

---

## 4. 默认资源与失败诊断

- 默认 `PACK_ROOT=gamepack_sd/game_dev`（与 Switch 真机同一份序章包）；不存在时回退 `examples/sample_gamepack`。`build_web.sh` 首个检查失败时打印 `build_web.sh: no gamepack found ...` 并 EXIT=1。
- 缺包 / 包不可读：诊断区应出现 `PACK_ENTRY_UNREADABLE`、`FATAL` 或加载错误，canvas 不应保持纯黑。
- 缺字体：`main.cpp` 在选完字体后把 `PACK_NO_FONT` 标为阻断，日志有 `G3 NO_FONT` / `G3 FONT_FAIL`，诊断区可见；画面走 `renderFatalScreen`，不应纯黑。
- 音频不可用非致命：日志有 `W6 AUDIO_SUBSYS_FAIL` / `W7 MIX_OPEN_FAIL`，游戏继续静音运行。

---

## 5. 已知限制

- 首版**不支持鼠标直接点选项**；选项只能由方向键 + 确认键（或对应触屏按键）操作，因为 `VnView::renderChoices()` 的布局代码受冻结测试保护。
- Web 构建、WASM 产物与浏览器烟测**从未实际执行**；`tools/check_web_build.sh` 与 `tests/web_smoke.mjs` 目前都处于预期 RED 状态，不能当作已通过证据。
- Emscripten 端 SDL 软件/硬件 renderer、`--preload-file` 的 `/sdmc:` 冒号路径、Asyncify + `-fno-exceptions -fno-rtti` 组合仍需 emcc 实测；若冒号路径失败，按 `Module.preRun` 的 `FS.mkdir` 兜底继续排查。
- `localStorage` 镜像以键为粒度整份覆盖；不同源 / 隐私模式下的持久化行为由浏览器决定。
