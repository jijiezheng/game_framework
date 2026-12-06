# Switch 真机验证操作清单（解耦部署版）

> 用途：在 Switch 真机上验收**框架与游戏包分离**的部署方式，并逐项确认主菜单图片背景、游戏内真实背景/立绘、BGM/SE/人声台词、M6 存档恢复与 M7a 背景过渡。
> host 单测已覆盖这些链路的**逻辑正确性**（382/382 通过），但**画面与听感只能在真机确认**。
> 完成一项勾一项 `[x]`；任一项失败，记录现象（第 8 节）再反馈。

---

## ✅ 已备好的交付物 —— 两个文件/目录，都要拷

框架与游戏包**完全分离**：nro 里只有框架代码，没有任何剧本/图片/音频/字体；游戏包作为独立目录放在 SD 卡上，运行时加载。换游戏只需换 SD 卡上的游戏包目录，框架 nro 不动。

| 交付物 | 路径 | 拷到 SD 卡哪里 |
|---|---|---|
| 纯框架程序 | `F:/ai/game_dev/game_dev-framework.nro`（10.7 MB） | `sd:/switch/game_dev.nro` |
| 独立游戏包 | `F:/ai/game_dev/gamepack_sd/game_dev/`（37.1 MB） | `sd:/game_dev/`（整个目录） |

- [ ] **0.1** 把 `game_dev-framework.nro` 拷到 `sd:/switch/game_dev.nro`（文件名必须是 `game_dev.nro`）。
- [ ] **0.2** 把 `gamepack_sd/game_dev/` **整个目录**拷到 `sd:/game_dev/`，使 `sd:/game_dev/packs/index.json` 存在。
- [ ] **0.3** 确认目录结构：`sd:/game_dev/packs/index.json`、`sd:/game_dev/packs/demo/manifest.json`、`sd:/game_dev/packs/demo/script/story.graph.json` 均在。

> 框架启动时会探测 `sdmc:/game_dev/packs/index.json`：存在则用 SD 卡包（解耦部署）；不存在才回退 RomFS 内置包。日志 `G4 PACK_ROOT ...` 会写明实际用的是哪个根。

---

## 1. 解耦部署验证（本版核心，先做）

- [ ] **1.1** 启动后查 `sdmc:/game_dev.log`，确认有 `G4 PACK_ROOT sdmc:/game_dev/`（而非 `romfs:/`）。若为 `romfs:/`，说明 `sd:/game_dev/packs/index.json` 没放对位置，游戏包没被加载。
- [ ] **1.2** 标题菜单显示出游戏包标题「解耦演示包」（来自 SD 卡包的 `manifest.title`），证明 manifest 是从 SD 卡读的，不是编译进 nro 的。
- [ ] **1.3**（可选，验证真正解耦）临时把 `sd:/game_dev/` 改名成 `sd:/game_dev_off/`，重启游戏：应进入 Fatal 画面或回到 RomFS 回退态，标题**不再是「解耦演示包」**。验完改回 `sd:/game_dev/`。这一步证明游戏内容确实来自外部文件，而非打包在程序里。

---

## 2. 启动（每次上机）

- [ ] **2.1** 在 hbmenu 中**按住 R 键**再点开 `game_dev`（不按住 R 会导致 HID 权限不完整，按键与存档异常）。
- [ ] **2.2** 进入标题菜单，确认：**三项 新游戏 / 设置 / 退出** 可读（中文，字体来自 SD 卡游戏包），且**背后是一张真实图片背景**，不是纯色。读取 / 鉴赏 / 制作人员不再出现在通用标题页，由各游戏包自绘。
- [ ] 按键约定（全程通用）：**A = 确认/推进**，**B = 跳到本节点末页**，**↑/↓ = 选择**，**+ = 游戏中返回标题**。存档 / 读档不再绑定专用按键，改由包内菜单的 `save:N` / `load:N` 系统动作触发。

---

## 3. 主菜单图片背景验证

- [ ] **3.1** 标题界面确认背景是真实图片（教室外景），文字叠在图上仍清晰可读。
- [ ] **3.2** 按 B / ↑ / ↓ 移动光标，背景保持不动，不闪烁、不重载。

---

## 4. 游戏内画面验证（真实背景 + 立绘 + 过渡）

- [ ] **4.1** 标题选「新游戏」进入 `SMP_01`：确认**教室背景图**显示（不是单色块），约 600ms 内从底色渐显（首节点 crossfade 退化为淡入）。
- [ ] **4.2** 确认**左侧立绘（娜娜）**显示，人物完整、未被裁切、底部对齐屏幕。
- [ ] **4.3** 按 A 推进，走到选项页 → 选第一个选项 → 进入 `SMP_02`：确认背景**渐变**成走廊图（不是硬切），立绘换成**右侧（由美）**。
- [ ] **4.4** 结合第 7 节读档：读档恢复时确认**不重放淡入**，背景/立绘直接完整显示，不闪动画。
- [ ] **4.5** 立绘分层定位（本轮新增）：在声明了 `characters[].x/y/scale/anchor/z` 与 `layers[]` 的包中，确认 body 层与 face 层按各自归一化位置和缩放叠放（face 不被 body 高度放大）、层序正确（face 盖在 body 上）、角色位于声明位置而非统一居中；`anchor` 改为其它值时对齐点随之变化；`z` 不同的多个角色前后关系正确。把新字段全部移除后确认退回旧路径：立绘等比 720 高、水平居中、底部对齐，画面与既有包一致。本项为人工视觉验收，host 单测只覆盖几何纯函数与解析。

---

## 5. BGM / SE / 人声台词验证

- [ ] **5.1** 进入游戏即听到 **BGM 整曲播放**（约 135 秒的音乐，不是短促循环音），淡入约 600ms；重点确认**没有刺耳沙沙声**（源文件已重新导出，且未转码）。
- [ ] **5.2** 第一句（娜娜）出现时，确认听到**日语女声台词**；BGM 持续在后台。
- [ ] **5.3** 按 A 推进到第 3 个字符处，确认有一声**温和的 SE 提示音**（低频、不刺耳、无沙沙声，叠加在语音/BGM 上）。
- [ ] **5.4** 推进到 `SMP_02`（由美）时，确认听到**另一位角色的日语台词**；若上一条语音未放完，应被**立即打断、不重叠**（`interruptPrevious=true`）。
- [ ] **5.5** 按 **+** 返回标题，确认 **BGM 停止**（音乐立即消失）。
- [ ] **5.6** 在设置页调低 SE 音量后重进游戏，确认**语音与 SE 一起变小**（设计上语音复用 `se_volume`，无独立音量项）；BGM 音量独立。
- [ ] **5.7** 若某项无声：查 `sdmc:/game_dev.log` 是否有 `BGM_LOAD_FAIL` / `SE_LOAD_FAIL` / `VOICE_LOAD_FAIL`；若路径形如 `romfs:/sdmc:/...` 说明 SD 卡路径被错误拼接（解耦回归）。

---

## 6. 资源来源核对（确认无打包残留）

- [ ] **6.1** 纯框架 nro 只有 10.7 MB；游戏包在 SD 卡 37.1 MB。若你的 `game_dev.nro` 有几十 MB，说明拷错了旧的 `game_dev-verify.nro`（那个是把游戏打包进去的版本）。
- [ ] **6.2** 修改 SD 卡上的 `sd:/game_dev/packs/demo/manifest.json`（如把 `title` 改个名字），重启游戏确认标题随之变化——证明游戏数据来自文件，重新编译框架不会改变游戏内容。验完改回。

---

## 7. 存档 / 读档 / 续播验证（M6，核心项）

> 平台化收缩后，存档 / 读档页由**游戏包自绘**，通过 `interaction.choiceActions` 的
> `save:N` / `load:N` 接回平台存储。框架不再提供 X 键存档、通用标题页「读取」入口，
> 也不再主动收集结局 / CG / 已读。以下验收需在一个已自绘存档菜单的测试包中进行。

- [ ] **7.1** 新游戏按 A 推进到包内存档菜单，确认包自绘的三个槽位显示 `空`（占位符来自 `platformBindings` 的 `slot.<N>.status`，若包未声明则为包侧静态文本）。
- [ ] **7.2** 选「槽位 1」对应选项按 **A**（`save:0` 动作）保存，确认游戏继续运行、日志有 `G6 SAVE ok`。
- [ ] **7.3** 返回包内读档菜单，确认「槽位 1」显示**已保存**（占位符注入生效）。
- [ ] **7.4** 选「槽位 1」对应选项按 A（`load:0` 动作）读档，确认：
  - 回到刚才的选项页，不是从第一句重来；
  - 背景与立绘完整显示、文字全显（读档整页全显，不逐字重放）；
  - **BGM 恢复播放**；
  - **人声不重播**（静默恢复）；
  - 按 A 仍能推进到结局，无卡死、无黑屏。
- [ ] **7.5** 空槽读取：在从未保存的槽位触发 `load:N`，确认不进入游戏、显示明确错误并停留在包内界面。
- [ ] **7.6** 场景块中途存档：在含多行台词的节点按 A 推进若干行 → 包内菜单 `save:0` → 保存 →
      返回包内菜单 → `load:0` → 确认回到保存时的同一行（而非块首整页全显），
      且读档瞬间不重播 SE / 人声 / BGM。
- [ ] **7.7** 若出现 Fatal 画面（"读取存档失败"或"恢复后重建演出失败"），抄下完整文案记为失败。

---

## 7a. 启动流程与包内贴图菜单（boot / map / 系统动作）

> 本链路验证 `manifest.boot`、`content.menuMap`、`interaction.choiceActions`，以及 §7a.9–7a.15 的启动链演出能力（timed / flash / 底色 / fadethrough / 贴图淡入 / 停 SE）。
> **显示缩放**：菜单源坐标为 1024×768，按 `lround` 缩放到 1280×720 输出；按钮位置/焦点高亮需按该比例核对。
> **验收边界**：host 单测只覆盖解析、alpha / 颜色纯函数与队列 / 决策状态；像素观感、颜色与听感**必须真机人工确认**。输入只有方向键 / A 确认，没有鼠标悬停。

- [ ] **7a.1** 开机后确认 **LOGO 第一帧**来自包内资源（背景淡入约 500ms），不是框架通用黑屏/标题；贴图中文字体、图片均从 SD 卡包加载。
- [ ] **7a.2** 进入包内 STITLE：确认底图与按钮按 `menuMap.items[].rect` 摆放（`[style,x1,y1,x2,y2]`，1024×768 源空间 → 1280×720）；`focusAssetId` 高亮只在当前项显示，↑/↓ 移动光标时高亮跟着走、不偏移、不残留。
- [ ] **7a.3** 光标移到“**続きから**”按 A：确认**触发 `load:N` 系统动作并按槽读档**（旧 `"load"` 无参数形式已不识别，会退化为普通选项走剧情边）。包侧需把该选项的 `choiceActions` 迁移为 `load:N`。
- [ ] **7a.4** 选一个已有槽位按 A 读档：确认回到该槽保存时的节点/行，背景、立绘、BGM 完整恢复且语音/SE 不重播；**未提交进度的“続きから”不会自动存档**，只恢复选定槽位内容。
- [ ] **7a.5** 游戏中按 **+** 返回：确认回到框架通用标题页（不是包内标题）；BGM 停止。框架不再主动收集已见 CG / 已读，若包自绘鉴赏页需自行管理这些记录。
- [ ] **7a.6** 多包选择不退化：在通用标题页的包选择列表里换包 / 再选另一个 `boot: "menu"` 包，确认仍能进入各自标题；`boot: "game"` 包仍可直接启动且不破坏返回路径。
- [ ] **7a.7** list 回退：临时把 `choiceStyle` 改成 `"list"` 或移除 `menuMap`，确认选项仍以黑框文字列表显示、日志里有节流提示、无 Fatal/空白。
- [ ] **7a.8** 焦点移动音：在 STITLE 按 ↑/↓ 切换焦点（包内 `interaction.cursorSe` 声明了 `se_cursor`），确认**每次焦点真正变化**都播放一次光标音（含边界回绕：首项按 ↑ 到末项、末项按 ↓ 到首项各播一次），锁定项也播；单选项或索引不变时不播。读档恢复（7a.4）后**首次**方向键才播、恢复瞬间不播。注意这是方向键焦点音，框架**无鼠标悬停输入**。
- [ ] **7a.9** 全屏白闪：启动链中声明 `scene.screenEffects: [{ "type":"flash", "color":"#FFFFFF", "durationMs":100 }]` 的节点进入时，确认**出现全屏闪光且颜色为声明值**（改为 `#FF0000` 时应变红，非法 / 空色值为白）；闪光盖住画面元素但不盖调试 HUD；未知 `type` 不闪、不 Fatal（日志有节流提示）；无背景节点的闪光也要出现。
- [ ] **7a.10** 定时推进：LOGO / TITLE01 用 `kind:"timed"` + `dialogue.pacing.autoDelayMs:500`，确认画面停留约 500ms 后**自动切到下一页 / 下一节点**；中途按 A 时若文字尚未全显则只全显当前页（不清零定时、不推进），再按一次 A 才立即推进并清零定时；延时缺省 / 非数字 / ≤0 时退化为设置驱动的 `auto_advance`（需玩家在设置中开启才自动翻页，否则等按键）；有可选项时退化为手动选择、不自动跳走。多页正文按页逐次自动推进，不是一页跳到下一节点。
- [ ] **7a.11** 菜单贴图淡入：`menuMap.fadeMs` 设为正数（如 500），确认进入贴图菜单时底图从透明淡入，`focusAssetId` 焦点高亮**同步淡入**、不先于底图出现；choice label 始终立即显示；设为 0 / 缺省时立即显示，list 回退路径不受影响。
- [ ] **7a.12** 底色可配：`scene.background.transition.color` 设 `#FFFFFF` 且 `transition.type` 为 `"fade"`（或 `"fadein"`）时，确认从白底淡入；设 `rgb(r,g,b)` 同效；非法值回退固定底色 `RGB(14,16,26)`；`"crossfade"` 不消费该字段（仍为两图交叉，不出现白底闪一下）；`transition.type` 为 `"fadethrough"` 时确认该 `color`（含非法/缺省回退 `RGB(14,16,26)`）正是两段之间的纯色衔接色（先渐变到该色、再从该色淡出）。注意类型字面值只认小写 `fade` / `fadein` / `crossfade` / `fadethrough`，`fadeIn` / `FadeThrough` 会被当未知类型瞬切。
- [ ] **7a.13** 切节点停 SE：进入声明 `scene.stopSeOnEnter:true` 的 LOGO / STITLE 节点时，确认**之前播放的 SE 全部停止**，随后本节点自己的 SE / BGM 照常触发；正在播放的**语音不被打断**（channel 0 保留）。未声明该字段的节点行为不变。
- [ ] **7a.14** 读档后 timed 不自动跳走：在一个 `timed` 节点保存后读档，确认恢复瞬间画面停住、不立即自动翻页；必须手动读完当前页并推进到下一节点后，自动定时才恢复。同时确认恢复时不重播闪光、贴图不重新淡入（全显）、SE / 语音不重播。
- [ ] **7a.15** `fadethrough` 两段渐变（LOGO → TITLE01）：把 LOGO → TITLE01 的背景 `transition.type` 设为 `"fadethrough"`（`durationMs: 400~500`、`color: "#FFFFFF"`），确认**先平滑渐白到纯色、再平滑从纯色渐出 TITLE01**，中间无瞬切帧（纯色衔接帧除外），不是原 `screenEffects` 白闪的"渐白后瞬间消失"。**背景层为纯色期间上层正文 / HUD 仍可见属预期**（该过渡只作用背景层，启动链上层元素为空故接近全屏纯色）。**时序约束**：该节点 `autoDelayMs` 为 500ms，过渡 `durationMs` 必须 `<= autoDelayMs(500)`，否则节点会在过渡结束前自动推进、打断过渡（包侧配置约束）；同节点应移除表达白闪的 `scene.screenEffects` 以免叠加。读档 / 回溯恢复后**不重放**该过渡，背景直接显示为当前节点图片。本项为人工视觉验收，host 单测只覆盖 alpha 纯函数。

---

## 8. 日志与失败记录

- [ ] **8.1** 日志位置：`sdmc:/game_dev.log`。每项失败时抄下相关片段（尤其 `G4 PACK_ROOT`、`*_LOAD_FAIL`、`IMG_INIT_FAIL`、Fatal 文案）。
- [ ] **8.2** 记录以下信息一并反馈：
  - 失败项编号（如 5.4）；
  - 具体操作与按键顺序；
  - 实际现象 vs 期望现象；
  - 对应日志片段；
  - 手柄是否为 Pro / Joy-Con、是否按住 R 进入。

---

## 9. 游戏包校验（pack validation）真机验证

> 验证包可玩性检查与分级提示。分级固定：`PACK_ENTRY_UNREADABLE` / `PACK_NO_FONT` 为 Error（阻断），`PACK_FONT_UNREADABLE` / `PACK_ASSET_UNREADABLE` 为 Warning（只写日志）；warning 汇总为 `sdmc:/game_dev.log` 中的 `V1 warnings=N`，不刷屏。图校验在进游戏时执行。本节需按序号临时改造 SD 卡上的包，验完恢复。

- [ ] **9.1** 放入 `manifest.entry` 指向文件不存在的包（或临时删掉该 entry 文件）→ 启动即 Fatal 屏，屏上按 `[E] PACK_ENTRY_UNREADABLE <entry 路径>` 列出该码。
- [ ] **9.2** 放入资源缺失的包（`manifest.assets` 中某路径不存在）→ 正常进入游戏，屏幕无告警刷屏；日志 `sdmc:/game_dev.log` 有 `V1 warnings=N`（N≥1）。按设计 warning 只汇总计数，不向日志写单个告警码，因此日志中**不会**出现 `PACK_ASSET_UNREADABLE`；不要把它当作失败条件。
- [ ] **9.3** 多包一好一坏（坏包缺 entry）→ 坏包在包选择列表带 `[!]` 前缀，选中后底栏显示阻断原因且**无法进入**；好包能正常进入。
- [ ] **9.4** 剧本含 error（如把某条边的 `target_id` 改成不存在的节点）→ 包选择菜单不预告，点进游戏时才进 Fatal 屏，屏上列出 `INVALID_EDGE_TARGET` 等码。
- [ ] **9.5** 只有 warning 的旧包（如图有多条 warning、资源齐全）→ 正常进入游戏，屏幕无告警刷屏；日志有 `V1 warnings=N`。
- [ ] **9.6** 字体全空（索引 `font` 清空 + 各包 `manifest.font` 清空）→ **启动即 Fatal**（不是进游戏才 Fatal），日志有 `PACK_NO_FONT`；屏幕不再纯色，应以内置 5x7 ASCII 点阵显示 `STARTUP FAILED` / `E07 FONT UNAVAILABLE` 与失败路径，底部有 `PRESS PLUS TO EXIT`。壳层菜单仍只画纯色，游戏入口仍被阻断。
- [ ] **9.7** 临时删掉索引声明包的 `manifest.json` → 启动即 Fatal，屏幕显示 `CANNOT READ MANIFEST.JSON: <sdmc:/.../manifest.json>`，不再黑屏；日志同文案。验完恢复。

> 限制提醒：`assetId` 写错（如写成 `bg_title` 而框架消费 `title_bg`）不会被校验，因为核心不解析 `content`；资源缺失只是 warning，画面元素可能不出现，需查日志确认。

---

## 附 A：游戏包目录结构（解耦契约）

```
sd:/game_dev/                          ← 容器根（框架运行时探测）
├── packs/
│   ├── index.json                     ← 框架启动配置：{"index_version":1,"packs":["packs/demo"]}
│   └── demo/                          ← 包根（相对容器根）
│       ├── manifest.json              ← 标题、字体、assets 映射
│       ├── script/story.graph.json    ← 剧本入口（manifest.entry 指定）
│       ├── font/sample_zh.ttf         ← 中文字体（随包，框架不内置）
│       ├── gfx/bg/*.png               ← 背景（title_bg / 教室 / 走廊）
│       ├── gfx/ch/*.png               ← 立绘（娜娜 / 由美）
│       └── audio/*.{wav,ogg}          ← BGM（WAV 源文件）/SE/人声（源文件，无转码）
```

路径解析规则：包内资源路径相对**包根**，索引 `packs` 相对**容器根**；任何带 scheme 的绝对 URI（`sdmc:` / `romfs:`）原样使用。换游戏只需替换 `sd:/game_dev/` 下的目录，框架 nro 不变。

---

## 附 B：自行重建（可选）

游戏包由脚本从真实素材组装，不修改仓库内样例包：

```bash
python F:/tmp/build_sd_gamepack.py     # 生成 F:/ai/game_dev/gamepack_sd/game_dev/
```

脚本从 `H:/code/rea/smjre/{gra_png,bgm_wav,se_ogg,cv_ogg}` 拷贝源文件到 `gfx/`/`audio/`，写 manifest 的 `assets` 与剧本 cue，并生成 `packs/index.json`。BGM 用 `bgm_wav/M01.wav` **直接拷贝，不转码**；SE 用 `se_ogg/024`、`SE02`（不要用 010/012：010 过零率 0.38、频谱重心 2007Hz，刺耳高频噪声；012 长达 9.8 秒）。

纯框架 nro：`make clean && make`（`romfs/` 仅 `.gitkeep`，不含游戏数据）。旧版 `game_dev-verify.nro` 是把游戏打包进 nro 的版本，已不再使用。

---

## 附 C：host 已验证范围（无需真机重复）

以下逻辑由 host **382/382** 单测保证，真机只需确认"实际画面/听感/手感"：

- 存档往返与恢复顺序：`CommitSlotSave → attach → LoadSlotSave → StepUntilSuspendOrEnd → onAfterRestore`；
- 读档恢复静默：SE / 语音 / BGM 回调全程不重播；
- 语音回调注入、`interruptPrevious` 传递、assetId → 包内路径解析、音量映射；
- 背景淡入 / crossfade / fadethrough 的 alpha 计算与两段切分、时长钳制、读档抑制状态重置；
- 样例字体覆盖全部中文菜单文案；
- **解耦路径解析**：`sdmc:` / `romfs:` 绝对 URI 原样返回，不被拼成 `romfs:/sdmc:/...`（`tests/test_shell.cpp`）。

主菜单图片背景能力由 Switch 构建验证（样例包无 `title_bg` 时仍纯色，向后兼容）。

**真机 UI 当前无回溯入口，句级回溯仅在 host 单测层验证**
