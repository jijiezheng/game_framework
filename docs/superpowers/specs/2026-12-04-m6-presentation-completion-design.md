# M6 表现层补全与游戏内存档 — 设计文档

日期：2026-12-04
状态：待审查
前置：`main`（M5 已合并，合并提交 `0ab4778`）

## 1. 意图与 why

M0–M5 交付了一个可玩的通用 Galgame 引擎骨架：包加载、核心状态机、Stage 演出闭环、
Shell 菜单与鉴赏、Switch 平台后端与真实 BGM/SE。但对照实际游戏体验，仍有四个缺口：

1. **存档只能读不能存**。`CommitSlotSave` 在 core 里实现并有单测，但 `main` 从不调用；
   标题页有「读取」无「保存」，三个槽位永远是空的。
2. **正文整段显示**。`Stage::revealChars()` 只是 `at_char` cue 的驱动入口，生产代码无人调用，
   于是 `at_char` 音效在真实游戏里永不触发；`text_speed` 只是节奏倍率而非逐字速度。
3. **图片只画静态背景**。CG 与立绘已作为快照持续字段累积，但 `VnView` 不绘制它们。
4. **语音不出声**。M5 设计目标写了语音，`VoiceSpec` 也解析进快照，但 `AudioSink` 没有语音接口。

本里程碑把这四个缺口补齐，交付「真正能玩完一款游戏、能存能读、画面有角色、有音效语音」的
框架。仍不做 video 与桌面/Web 后端（见非目标）。

## 2. 目标 / 非目标 / 反目标

### 目标

1. **游戏内存档**：游戏中按专用键打开 3 槽保存菜单，选中即写入；标题页「读取」能读回并续播。
2. **逐字打字机**：正文按 `text_speed` 逐字显现；`at_char` cue 随逐字真正触发；
   自动翻页必须等文本全显后才计时。
3. **立绘与 CG**：按快照绘制 CG（全屏）与角色立绘（底部对齐、居中、支持 dimmed）。
4. **语音播放**：进入带 voice 的节点时出声，`interrupt_previous` 生效；读档静默不重播。
5. 以上全部保持平台无关边界：`source/core/`、`source/presentation/`、`source/shell/` 零平台头；
   `source/platform/switch_backend.cpp` 仍是唯一 include `<switch.h>` 的运行时实现。

### 非目标

- video 渲染、`title_card` / `screen_effects` 的屏幕效果绘制（归 M7）。
- 背景淡入 / `transition` 动画（归 M7）。
- 桌面 / Web 平台后端（归 M7）。
- 立绘 motion 动画、人物表情切换过渡：本里程碑只画静态帧，`motion` 字段仅保留在快照里。
- 独立语音音量设置项：语音复用 `se_volume`，不扩 `ShellSettings` 序列化。
- 打字机游标持久化：存档不含逐字进度，读档后当前节点文本全显。

### 反目标（做了反而算失败）

- 把逐字状态塞进 `core`：核心不得知道「字符显现」这种表现概念，`revealChars()` 保持 cue 驱动入口。
- 让 `Shell` 直接调 `CommitSlotSave`：`Shell` 只产出带 slot 的 action，落盘由 `main` 执行。
- 读档时重播语音或字中音效：M4 已定「恢复静默」，本里程碑不得破坏。
- 引入长时间阻塞的同步音频加载：语音解码走 mixer 的既有 chunk 路径，不新增阻塞点。

## 3. 约束（继承既有工程约定）

- C++11；`-fno-exceptions -fno-rtti`；错误用 `Status` + 输出参数。
- 容器用 `std::map` / `std::set` 保证确定性；立绘绘制顺序按 slot 字典序。
- `tests/CMakeLists.txt` 不改；新单测由 `tests/test_main.cpp` 直接 `#include`。
- `source/core/` 不解析 `content`，不 include 平台头，只透传 `content_raw`。
- Switch 构建唯一可靠入口：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make"`。
- 平台对象一律 `void*` 不透明句柄；`main.cpp` 零 SDL/libnx 类型与 `sdmc:` 字面。

## 4. 方案与取舍（已定案）

以下七项是本设计替用户定案的选择，每项附代价。审查子代理可挑战，但最终决策权在用户。

### 4.1 M6 范围 — A：存档 + 打字机 + 立绘/CG + 语音

- A（采用）：四项一次做完，M7 专做 video / transition / 桌面 Web。
- B：每项单独一个里程碑。代价：流程开销翻倍，且打字机与语音联动必须同批交付才自洽。

### 4.2 存档入口 — B：游戏中专用键，不动 Plus

- A：复用游戏中 Plus，弹出「保存 / 返回标题」二级菜单。代价：违反 M4 已定的
  「游戏中 Plus 返回标题」语义，且读档用户肌肉记忆会被改。
- B（采用）：新增语义输入位 `kInputSave = 1<<7`，Switch 映射到 X 键；游戏中按 X 打开
  3 槽保存菜单。Plus 语义保持。代价：`platform_backend.h` 的 `InputMask` 扩展一位，
  `SwitchBackend::pollInput()` 多一条映射。
- 存档菜单复用 `ShellMode::SaveGame`，`Shell` 只产出 `ShellActionKind::SaveGame{slot}`，
  `main` 负责 `CommitSlotSave` 并刷新槽位占用。失败时菜单保留并显示错误，不静默吞。
- **接线修正**：`runGame()` 当前签名（`main.cpp:254`）没有 `Shell` 或 renderer 参数，
  保存菜单必须在 `runGame` 的 while 循环内实现，把 `shell::Shell&` 与 `ShellViewRenderer&`
  作为新增入参由 `main` 传入（`main` 二者都已存在）。游戏循环在同一个 `down` 上分流：
  `down & kInputSave` → `shell.enterSaveGame()` 进入**保存子循环**；子循环内调 `shell.handle()`，
  Confirm 拿到 `SaveGame{slot}` → `CommitSlotSave` → `notifySaveDone()` 并 break 回游戏循环，
  Cancel → 回 Game 并 break。子循环期间**继续** `backend.present()` 渲染 shell view，
  但**不**调 `view.update()`（不推进 core/cue/打字机）。
- **dt 与自动翻页**：保存子循环仍每帧刷新 `last_ticks`（用 `backend.nowMs()`），
  使返回游戏时 `dt` 从进入菜单那一刻起算，不累积菜单停留时长；`mPace.observeInput()` 在
  菜单期间不调用，返回后第一帧若有按键则自然清零。这条是必须实现的，不得留给实施者猜。

### 4.3 打字机状态归属 — A：独立 header-only 纯逻辑，VnView 持有

- A（采用）：新增 `presentation/typewriter.h`，纯计算「经过多少毫秒 → 显现多少字符」，
  `VnView` 持有一个实例，每帧把 `(页起始偏移 + 已显字符)` 喂给 `Stage::revealChars()`。
  代价：`VnView` 要多维护页变化检测。
- B：把打字机状态塞进 `Stage`。代价：核心表现层状态与 cue 调度耦合，host 测试要重写，
  且 `Stage` API 语义大改。
- 速率：`text_speed` 0..3 用既有 `ReadingPace::scaledDeltaMs()` 的倍率（0.5/1/1.5/2）
  作用于基准 30 字符/秒；整数实现，避免浮点累积。倍率语义与 M5 cue 时间统一。

### 4.4 自动翻页与打字机仲裁 — A：全显后才计时

- A（采用）：`ReadingPace::shouldAutoAdvance()` 只在文本全显后调用；未全显时只喂打字机。
  代价：自动翻页总时长 = 逐字时长 + 停留阈值，比 M5 更长。
- B：并行计时。代价：会在字没打完时翻页，属于实际体验 bug，不可接受。
- A 键语义：未全显 → 立即全显**当前页**并触发本页范围内的 `at_char` cue（不翻页）；
  已全显 → 走既有 Advance。实现上不新增 `StageInput`：`VnView::revealAllText()` 先把打字机
  置为 completed，再以 `PageCharOffset + 本页字符数` 调用既有的 `Stage::revealChars(global)`。
- **不要**用 `mCues.onInstantReveal(false)` 来实现 RevealAll：它是「跳过」语义，会补播后续页
  的 cue（见 `cue.h` 的 `onInstantReveal`），与「只全显本页」不符。`onInstantReveal` 只继续用于
  `SkipToEnd`。

### 4.5 立绘资源与尺寸 — A：appearanceId 优先，高度 720 等比缩放

- A（采用）：`CharacterSpec.appearance_id` 非空则用它作 assetId，否则用 `actor_id`；
  assetId 经既有 `resolveAssetPath` 在 manifest `assets` 里查路径。按高度 720 等比缩放，
  水平居中、底部对齐；`dimmed` 用 `SDL_SetTextureAlphaMod(128)`。
- B：按 `gfx/char/<actor>.png` 约定路径直读。代价：绕过 manifest assets 映射，
  与既有资源解析不一致。
- CG：`cg_asset_id` 非空时按全屏铺满绘制，与背景同一套纹理缓存与负缓存。
- `motion` 字段不驱动动画。
- **资源侧前置条件**：作者指南 §4.1 当前只列了背景与 `gfx/char/*.png` 的目录约定，
  没有把立绘/CG assetId 注册进 `manifest.assets` 的说明；样例包 `assets` 也只有 bg/bgm/se。
  本里程碑要同步更新作者指南 §4.1 与样例包 manifest，明确「立绘/CG/语音 assetId 必须注册到
  `manifest.assets`，框架不按目录猜路径」，否则这条设计在数据侧无法落地。

### 4.6 语音音量与打断 — A：复用 se 音量，语音固定 channel 0

- A（采用）：`AudioSink` 新增 `playVoice(path, interrupt_previous)`；`SwitchBackend`
  用固定 voice channel 0 播放，`interrupt_previous` 时先 `Mix_HaltChannel(0)`；
  音量跟随 `se_volume`。代价：语音与 SE 不能独立调音量。
- B：新增 `voice_volume` 设置。代价：改 `ShellSettings` 序列化与设置页，超出本里程碑目标。
- 语音仅在 `applyStep()` 里触发；`onAfterRestore()` 不触发（保持恢复静默）。
- **两个必须处理的冲突**：
  1. SE 当前用 `Mix_PlayChannel(-1, chunk, 0)`（`switch_backend.cpp:70`），会自动抢到空闲
     channel，可能占用 voice 的 channel 0，打断语音。修正：SE 播放前 `Mix_ReserveChannels(1)`
     保留 channel 0 专供语音（在 `init()` 里调用一次），SE 用 -1 自动分配时不会碰保留通道。
  2. 语音格式：`Mix_LoadWAV` 只吃 WAV；作者指南 §4.3 已注明 OGG 语音需转 WAV。
     本里程碑只支持 WAV，非 WAV 资源加载失败时静默跳过并记日志，不 Fatal。

### 4.7 读档后文本状态 — A：全显，不回放逐字

- A（采用）：读档路径在 `onAfterRestore` 后让 `VnView` 把打字机置为 completed，
  当前节点文本一次全显。代价：丢失存档时的逐字位置（节点级粒度本来就不含视图游标）。
- B：把页号与逐字字符数写进存档。代价：改 `CommitSlotSave` 的 JSON 格式与 core 契约，
  违反「存档只含状态与游标」的既有约定。

## 5. 详细设计

### 5.1 平台输入扩展（`source/platform/platform_backend.h`）

```cpp
enum InputBit {
    kInputNone=0, kInputConfirm=1<<0, kInputCancel=1<<1, kInputUp=1<<2,
    kInputDown=1<<3, kInputLeft=1<<4, kInputRight=1<<5, kInputPlus=1<<6,
    kInputSave=1<<7
};
```
`SwitchBackend::pollInput()` 增加 `HidNpadButton_X → kInputSave`。`main` 的游戏循环里
`kInputSave` 优先于剧情输入处理，打开保存菜单。

### 5.2 Shell 保存模式（`source/shell/shell.h`）

```cpp
enum class ShellMode { Boot, PackSelect, Title, LoadGame, SaveGame,
                       Gallery, Settings, Credits, Game, Fatal };
// 顺序不可照抄文档前后的排版：ShellActionKind 必须先定义，ShellAction 才能用它作成员类型
enum class ShellActionKind { None, StartGame, LoadGame, SaveGame, Quit };
// 默认值必须保留：既有调用点依赖 ShellAction() 得到 kind=None / slot=-1
struct ShellAction {
    ShellActionKind kind = ShellActionKind::None;
    std::string pack_root;
    int slot = -1;
};

void enterSaveGame();   // 仅从 Game 调用；复制 Game 视图，显示 3 槽占用
void notifySaveDone();  // 保存成功：回 Game，刷新 hint
void notifySaveFailed(const std::string& reason); // 失败：菜单保留并显示错误
```
`SaveGame` 下 Up/Down 移动，Confirm 产出 `SaveGame{slot}` 且保持模式，
Cancel 直接回 Game。`ShellViewRenderer` 用既有 items 列表渲染，无需新分支。

### 5.3 打字机纯逻辑（`source/presentation/typewriter.h`，新增 header-only）

```cpp
struct Typewriter {
    std::size_t total;      // 当前页可见字符数（按 UTF-8 字符计）
    std::size_t revealed;   // 已显现字符数，<= total
    long long carry_ms;     // 不足一个字符的余量，整数累积

    void configure(std::size_t chars);          // 换页/换节点：重置为 0
    void revealAll();                           // revealed = total
    bool completed() const;                     // revealed >= total
    std::size_t advance(int scaled_delta_ms);   // 返回本次新增字符数
};

// 纯函数：三个数必须一次定义清楚，避免实施者各自猜语义
std::size_t PageCharOffset(const std::vector<std::string>& lines,
                           std::size_t page, std::size_t page_size); // 全局起始字符偏移
std::size_t PageCharCount(const std::vector<std::string>& lines,
                          std::size_t page, std::size_t page_size);  // 本页字符数
// 渲染截断的唯一可测入口：参数 global_revealed 是全局字符序号，返回按该序号截断的每行子串
std::vector<std::string> VisiblePrefix(const std::vector<std::string>& lines,
                                       std::size_t global_revealed);
```
- `advance()` 用 `carry_ms += scaled_delta_ms`，每满 `1000/30` 毫秒出一个字符（整数除法，
  按倍率已缩放后的 ms 计）。
- **两个「revealed」语义必须分清**（审查复核发现的自相矛盾，这里锁死）：
  - `Typewriter::revealed` / `total` 是**本页**字符数（0..本页 total），换页时归零。
  - `Stage::revealChars(n)` 与 `VisiblePrefix(lines, global_revealed)` 的参数是**全局**
    UTF-8 字符序号（折行后各行相连，不含 `\n`）。
  - 换算公式只有一处：`global = PageCharOffset(lines, page, pageSize) + mTypewriter.revealed`。
    `cue` 触发与渲染截断都用它，禁止各自另算。
- **`charIndex` 语义**：与 `content.h:284` 的解析口径一致，指上述全局序号。`PageCharOffset`
  用 `detail::Utf8CharBytes` 逐字符计数，host 可测。
- `content.h` 当前把 `charIndex <= 0` 一律解析为 0（`content.h:284`），即「显示第 1 个字符时
  触发」与「未指定」无法区分。本里程碑不改解析器（避免破坏契约），作者指南补充说明：
  `charIndex` 从 1 起；写 0 等价于 1。

### 5.4 VnView 逐字与绘制（`source/vnview.h/.cpp`）

- 新增成员 `presentation::Typewriter mTypewriter`；记录上次 `(node_id, page)` 二元组，
  变化时 `configure(PageCharCount(mStage.displayLines(), mStage.page(), mStage.pageSize()))`
  并按情况 `revealAll()`（读档恢复 / `SkipToEnd` 后全显，普通换页从 0 起）。
- **注入路径必须在 `VnView` 构造里打通**：`Stage` 在 `vnview.cpp:71` 的初始化列表里构造，
  所以 `VnView` 构造函数也要追加 `PlayVoiceFn play_voice / void* voice_context` 两个尾参
  （旧 4 参与 9 参构造保留并委托为 nullptr），再转交给 `mStage`。只改 `main` 的回调、
  不经过 `VnView`，语音永远不会触发。
- `update()`：原始 `ms` 经 `mPace.scaledDeltaMs()` 后同时喂 `mStage.advanceTime()` 与
  `mTypewriter.advance()`；每次新增字符后算全局偏移并调 `stage.revealChars(global)`。
- `renderBody()`：先算 `global = PageCharOffset(...) + mTypewriter.revealed()`，
  再取 `VisiblePrefix(mStage.displayLines(), global)` 的返回集合，按 `mStage.page()` /
  `mStage.pageSize()` 画当前页那些行，未显部分不画。禁止直接用 `mTypewriter.revealed()`
  当全局序号（多页时会取错前缀）。
- `renderCharacters()`：按 slot 字典序遍历快照 characters，取 appearanceId/actorId 解析路径，
  高度 720 等比缩放、水平居中、底部对齐；dimmed 设 alpha 128。
- `renderCg()`：`cg_asset_id` 非空时全屏铺满，复用 `mTextures` / `mFailedAssets`。
- HUD 提示增加「X:存档」。
- 新增 `void revealAllText()`：供 `main` 在读档恢复后调用。

### 5.5 Stage 不新增输入枚举

审查后撤销最初的 `StageInput::RevealAll` 方案（它会误用 `onInstantReveal` 补播后续页 cue）。
`Stage` 的 `StageInput` 枚举与 `handle()` 语义**保持不变**；「立即全显本页」由 `VnView` 调
`mTypewriter.revealAll()` + `mStage.revealChars(globalEnd)` 完成，完全在既有 API 上组合。
`SkipToEnd` 仍由 `VnView::update` 在 Cancel 时调用，语义不变。

### 5.5a 文本截断与 cue 触发顺序（关键）

每帧顺序固定为：`mStage.advanceTime(scaled_ms)` → `mTypewriter.advance(scaled_ms)` →
若新增字符则 `mStage.revealChars(PageCharOffset + revealed)` → 渲染截断。
`revealChars` 只触发 `charIndex <= 全局序号` 的 cue，且 `cue.triggered` 去重，因此逐字推进
不会重复播；`A` 全显时用本页末全局序号调用，只触发本页 cue，不会碰到后续页。

### 5.6 语音回调（完整注入链，四处都要改）

```cpp
// 1) source/presentation/stage.h：新 typedef + Stage 构造追加两个可选尾参
typedef void (*PlayVoiceFn)(const std::string& asset_id,
                            bool interrupt_previous, void* context);
// 构造尾参：… PlayBgmFn play_bgm, void* bgm_context,
//           PlayVoiceFn play_voice = nullptr, void* voice_context = nullptr
// 2) source/vnview.h/.cpp：构造追加尾参并转交 mStage（见 5.4）
// 3) source/main.cpp：playVoiceCallback 用 resolveAssetPath 取路径，调 audio->playVoice
// 4) source/platform/platform_backend.h + switch_backend.cpp：接口与实现
```
`applyStep()` 在 `mContent.audio.voice.present` 且回调非空时调用；`replaySnapshot()` /
`onAfterRestore()` 不调用。缺任何一处语音都不会响——实施时按这条链逐项勾验。

### 5.7 Switch 语音实现（`source/platform/switch_backend.cpp`）

- `AudioSink` 是抽象基类，新增纯虚函数 `playVoice` 后，`SwitchBackend` 必须同步实现，
  否则实例化失败（`main` 持有的指针来自它）。host 侧目前无 `AudioSink` 的测试替身，
  纯虚扩展不会破坏 host 测试。
- 实现：固定 channel 0；`init()` 里 `Mix_ReserveChannels(1)`；`interrupt_previous` 时
  `Mix_HaltChannel(0)`；`Mix_LoadWAV` chunk 按路径缓存，`Mix_PlayChannel(0, chunk, 0)`。
- 音量：播放前 `Mix_Volume(0, MapVolume(se_volume))`，`MapVolume` 是 `switch_backend.cpp`
  既有的 0..100 → 0..128 SDL 映射（`setVolumes` 已用它）。写入 `se_volume` 的 0..100 值不得
  直接喂给 `Mix_Volume`（会超范围）。channel 级音量避免 `Mix_VolumeChunk` 影响同一 chunk
  被 SE 复用时的音量。
- 非 WAV 加载失败静默跳过并 `log()`，不 Fatal。
- `shutdown()` 释放缓存 chunk。

### 5.8 存档接线（`source/main.cpp`）

- 游戏循环里先判 `kInputSave`：`shell.enterSaveGame()`，切到 shell 渲染与输入；
  保存菜单期间游戏循环暂停推进（不喂 `view.update`，但继续 `stopBgm` 前的音量状态）。
- 收到 `SaveGame{slot}` action → `CommitSlotSave(game_backend, slot, stage.session())`；
  成功则 `shell.notifySaveDone()` 并刷新 `setSlotOccupancy`，失败则 `notifySaveFailed(reason)`。
- 保存后继续游戏，BGM 不重启（去重会吞掉同名请求）；只读档路径才走 `syncBgmSnapshot`。

## 6. 验证计划

### 6.1 Host 单测（`tests/build/core_tests.exe`，190 → 约 210）

- `tests/test_typewriter.cpp`（新）：速率映射、逐字推进、全显、`PageCharOffset` /
  `PageCharCount` 的 UTF-8 计数、多字节字符不被截断成半个。由 `test_main.cpp` 直接 include。
- 打字机与 cue 联动：用 `Stage` + `Typewriter` 组合验证 `at_char` 在对应全局字符触发，
  且「只全显本页」不触发后续页 cue（审查 Blocking 3 的回归锁）。
- 文本截断契约：因为 `VnView` 渲染依赖 SDL 无法 host 测，把「给定 lines / revealed 返回可见
  子串」做成 `typewriter.h` 里的纯函数 `VisiblePrefix(lines, revealed)`，host 测它，
  `renderBody` 只调用它。这是渲染逻辑唯一可测的入口，不得省略。
- Shell SaveGame：进入/取消/选槽/失败保留/返回 Game，槽位占用刷新；`ShellAction()` 默认值
  回归（防止照抄示例时漏掉 kind/slot 默认值）。
- 语音注入链：用记录回调做 `PlayVoiceFn` 契约测试，覆盖 `applyStep` 触发、`onAfterRestore`
  不触发；`VnView` 转发链靠签名编译 + grep 验收（与 `test_vnview_contract.cpp` 既有做法一致）。
- 回归：既有 190 例全绿，尤其 `stage_restore_*`、`switch_backend_*dedup*`。

### 6.2 Switch 构建

默认 / 样例包 / 默认三次 `make`，EXIT=0；`romfs/` 仅 `.gitkeep`。

### 6.3 真机确认（需用户执行）

- 逐字手感与 `text_speed` 四档差异、`at_char` 音效在正确字符出声。
- X 存档 → 标题读取 → 续播 BGM；三个槽位互不覆盖。
- 立绘位置与 dimmed、CG 全屏；语音出声与 `interrupt_previous` 打断。

## 7. 已知推迟项（非本里程碑）

- video 播放、`title_card` / `screen_effects` 绘制、背景淡入 transition（M7）。
- 桌面 / Web 平台后端（M7）。
- 立绘 motion 动画、独立语音音量、逐字游标存档。
- 打字机游标与 `auto_advance` 在「极快速度 + 极短节点」下的边界手感（真机调）。

## 8. 留给实施者的决定（本设计已定案，附代价）

1. 存档入口用 X 键而非改 Plus — 代价：`InputMask` 多一位。
2. 打字机状态在 VnView 而非 Stage — 代价：页变化检测靠 `(node_id, page)` 二元组。
3. 逐字速率复用 M5 倍率与 30cps 基准 — 代价：最快档 60cps，中文长句可能偏快，真机再调。
4. 自动翻页等全显后才计时 — 代价：总停留变长。
5. A 键未全显时只全显不翻页 — 代价：翻页多按一次。
6. 立绘 assetId 取 appearanceId 优先 — 代价：数据包必须把 appearanceId 注册到 manifest assets。
7. dimmed 用 alpha 128 固定值 — 代价：不可配置。
8. 语音复用保留的 channel 0 与 se_volume；SE 用 -1 自动分配 — 代价：语音与 SE 不独立，
   且必须 `Mix_ReserveChannels(1)`，否则 SE 会抢走语音通道。
9. 读档后文本全显 — 代价：不恢复到存档时的逐字位置。
10. RevealAll 用既有 `revealChars` 而非 `onInstantReveal` — 代价：后续页 cue 不补播（这是有意的）。
11. 保存菜单期间游戏循环暂停推进 — 代价：玩家在菜单里停留不消耗 cue 时间。
12. 新测试直接 include 进 test_main.cpp — 代价：test_main.cpp 多一行 include。
13. 不改 tests/CMakeLists.txt — 代价：新逻辑必须 header-only 或并入已有 TU。
