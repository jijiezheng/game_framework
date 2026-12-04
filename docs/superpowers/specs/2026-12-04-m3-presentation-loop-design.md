# M3 演出闭环（完整设计）

## 意图与为什么

通用平台路线图 M3 要把 `content` 里已经解析、但还没上舞台的四块——`scene` / `audio`（BGM、voice）/ `media` / `systemFlags`——接成一套可单测的舞台状态机，并补上读档/回溯后的 `onAfterRestore` 校准入口。M2 已经把"内容解释"收进平台无关的 `Stage`，M3 是在这条边界上继续往下走：让 Stage 不只产出文本与选项，还产出**当前应展示的舞台状态**，平台适配器照状态渲染/播放即可。

当前状态经勘察确认：

- `source/presentation/content.h` 已完整解析六模块：`SceneView`（背景/CG/角色/屏幕特效）、`AudioView`（BGM/voice/SE）、`MediaView`（video/titleCard）、`SystemFlagsView`（save/load/unlock）；`present` 标记表达"未声明即保持/不触发"。
- `source/presentation/cue.h` 已实现 immediate / after_ms / at_char 三种触发与 skip / play_all / play_last 快进策略，由 `PlaySeFn` 回调注入。
- M2 的 `Stage` 已用 `applyStep` 做 `parseContent` + cue 装载 + `onEnter`，`advanceTime` 转发定时 cue，`handle(SkipToEnd/末页推进)` 转发快进策略——**SE 调度链路已通**，缺的是 at_char 的驱动入口。
- `source/vnview.cpp` 只消费 `displayLines()` / `choices()` / HUD，`playSe` 仍是日志回调；`scene` / `bgm` / `media` / `systemFlags` 解析后无人消费。
- `source/core/manager.cpp` 的 `LoadSlotSave` / `RewindToStep` 只改 `Session`，没有表现层通知入口；`RewindToStep` 带结果的重载会重新推进一次并产出 `StepResult`，正好可作为校准输入。
- `examples/sample_gamepack/` 已有 `bg_sample` / `bgm_sample` / `se_click` 占位素材与 `bg_sample` 的 manifest 映射，可在不新增素材的前提下做实机背景验证。
- 音频真实出声按路线图 §4 锁定在 M5 验收；M3 只验证调度（假回调）。

## 目标

- Stage 维护一份平台无关的**演出快照**：跨节点保持的舞台状态（背景、CG、角色、BGM）+ 当前节点的一次性事件（titleCard、video、屏幕特效），通过 const 访问器交给适配器。
- 持续状态按"声明即更新、未声明即保持"累积；BGM 的 `play` / `stop` / `continue` 语义在 Stage 内消化，快照只暴露"是否激活 + 资源 + 淡入 + 循环"。
- 提供 `at_char` 的驱动入口与 BGM 播放回调，让 Stage → cue → 回调的链路覆盖三种触发。
- 新增 `onAfterRestore(const StepResult&)`：用恢复后的结果重建舞台状态，**抑制未触发 cue 的补播**（回到旧节点时不该把历史延迟音效一次性补响）。
- VnView 消费快照：在正文之前绘制背景纹理（样例包可实机验证）；BGM/SE 回调仍为日志，遵循"真实出声归 M5"。
- host 新增快照/回调/恢复单测；既有单测（当前 140 个）继续全绿；Switch 默认构建与样例包构建都通过。

## 非目标

- 不改 core：不碰 `StepResult` / `Session` / 推进入口 / manager 的存档 API；core 仍只透传 `content_raw`。
- 不做真实音频输出（不接 `Mix_PlayMusic` / `Mix_LoadWAV` 的实际播放）——M5 的事。
- 不做逐字打字机渲染；不引入角色立绘的绘制与 motion 动画；不渲染 video。这三项只做到"快照里有状态 + 单测可验证"。
- 不改 v3.1 契约、不碰迁移器 `H:/code/rea/smjre/`、不碰真实游戏包 `F:/ai/game_dev-gamepack/`。
- 不改 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md`。
- 不碰 `romfs/`、不新增样例素材、不改 `tests/CMakeLists.txt`。

## 反目标（做出来就算失败）

- 演出解释逻辑或快照结构漏进 `VnView` / `main` → 换平台仍要重写，M2/M3 白做。
- 平台头（SDL / libnx / `assets.h`）流进 `source/presentation/` → 破坏零平台头约束。
- core 开始认识 `scene` / `bgm` 等字段名 → 破坏不透明透传契约。
- 恢复后把未触发的 after_ms / at_char cue 一次性补播 → 读档瞬间音效叠加，正是 HANDOFF 要避免的可见缺陷。
- 借 M3 顺手实现打字机或真实音频 → 范围失控且行为不可控，属于后续里程碑。

## 约束

- C++11；`-fno-exceptions -fno-rtti`；错误用 `Status` 错误码 + 输出参数，不用异常。
- `source/core/` 不 include 平台头、不解析 content，只透传 `content_raw`。
- `source/presentation/` 不得 include `assets.h`、`switch.h`、SDL 或 libnx 头。
- 容器用 `std::map` / `std::set` 保证确定性遍历。
- 新增单测由 `tests/test_main.cpp` 直接 `#include`，不加 CMake target。
- 语音（voice）与逐句拆分不在本平台设计范围：OGG→WAV 与剧本拆句属迁移侧，M3 只把 voice 状态写进快照，不验证播放。

## 方案取舍

1. **Stage 产出平台无关演出快照，适配器消费（选用）**：Stage 把持续状态累积成快照，一次性事件作为当前节点事件暴露；SE/BGM 播放走回调。与 M2 的 `Stage` 单一真源一脉相承，M5 换后端不改解释逻辑。代价：要扩展 Stage 内部状态与 cue 接口；收益：真源唯一、可单测、恢复语义集中在一处。
2. Stage 直接调平台回调做全部演出（背景切换、BGM、titleCard 都回调）：实现快，但 Stage 要知道"何时该重绘"，恢复/重放时回调序列难对齐，且把渲染时机塞进解释层。
3. VnView 直接读 `content()` 自己累积状态：最小改动，但舞台状态散在平台适配器里，M5 每个后端都要重写一遍，M2 的拆分白做。

**内部取舍（我的调用，写在这里供审阅）**：
- 快照结构放进 `source/presentation/stage.h`（与现有 `Stage` 同文件），保持 header-only；若实施中膨胀失控，可拆 `presentation/snapshot.h`，但需在计划里显式说明。
- BGM 播放回调与 `MeasureTextFn` 一样放在 `stage.h`；SE 回调仍复用 `cue.h` 的 `PlaySeFn`。
- at_char 只做到"Stage 暴露 `revealChars(n)` 入口 → 转发 cue dispatcher → 触发播放回调"，**不实现打字机 UI**。host 测试直接调 `revealChars` 验证链路；真机逐字渲染留后续里程碑。这是有意的范围控制：打字机要重写 `buildDisplay` 与绘制，风险高于本里程碑收益。
- VnView 的背景资源解析通过一个 `assetId →路径` 回调注入，回调由 `main` 用 M1 的 `ResolveAsset` + 包根路径包装；VnView 不直接依赖 manifest/gamepack 类型，保持薄适配器。
- Stage 暴露非 const 的 `session()` 访问器供存档/回溯 API 直接作用于它持有的会话；调用方必须在 restore 成功后调 `onAfterRestore`，否则舞台状态与核心状态脱节。这是为 core 的 `SaveBackend` / `RewindStore` API 形状做的最小让步，代价是封装被打开一个口子。

## 架构

### 数据流

```
main ──ResolveAsset(manifest)──> assetId 路径回调 ──> VnView（构造注入）
  │
  Graph ──> VnView::load ──> Stage::load ──> Session / StepResult
                                  │
                    applyStep：parseContent → 累积快照 → 装载 cue → onEnter
                                  │
              ┌───────────────────┼────────────────────┐
              ▼                   ▼                    ▼
      presentation() 快照   advanceTime/handle/revealChars   回调
      （背景/BGM/一次性）      （cue 触发时机）          PlaySeFn / PlayBgmFn
              │                                             │
              ▼                                             ▼
        VnView::render 绘制背景                      M3 日志 / M5 真实音频
```

### 演出快照（草图，最终命名留给实施者）

```cpp
struct StagePresentation {
    // 跨节点保持；未声明的字段保留上一节点的值
    std::string background_asset_id;   // 空 = 无背景
    std::string cg_asset_id;           // 空 = 无 CG
    std::vector<CharacterSpec> characters;
    bool bgm_active = false;
    std::string bgm_asset_id;
    int bgm_fade_ms = 0;
    bool bgm_loop = true;
    // 当前节点一次性事件（随 nodeId 变化被消费）
    TitleCardSpec title_card;
    VideoSpec video;
    VoiceSpec voice;                     // asset_id / actor_id / interrupt_previous
    std::vector<ScreenEffectSpec> screen_effects;
    std::string node_id;
};
```

voice 是一次性事件（当前节点），不是持续状态：进新节点时按 `content().audio.voice` 覆盖，未声明则置空。M3 只把它写进快照供单测与 M5 消费，不验证播放（OGG/WAV 转换属迁移侧）。

`Stage::presentation()` 返回 `const StagePresentation&`。`content()` 保持不变（当前节点的原始解析），两者并存：前者是"累积后的舞台真源"，后者是"本节点声明了什么"。背景 `transition` 不进快照——M3 不做淡入，适配器只读静态 assetId；transition 仍可从 `content().scene.background.transition` 取用。

### 持续状态更新规则

| 输入 | 规则 |
| --- | --- |
| `scene.background.present == true` | 更新 `background_asset_id`（含空串表示清屏）；`transition` 留在 `content()`，M3 不做淡入 |
| `scene.cg_present == true` | 更新 `cg_asset_id` |
| `scene.characters` 非空 | 按 slot 覆盖/新增；空列表不清除已有角色（保持） |
| `scene.screen_effects` 非空 | 作为当前节点一次性事件记录，不累积 |
| `audio.bgm.present == true` 且 `policy == "play"` | `bgm_active=true`，更新 asset/fade/loop，回调请求播放 |
| `policy == "stop"` | `bgm_active=false`，回调请求停止 |
| `policy == "continue"` / 未知 / 未声明 | 保持现状，不触发回调 |
| `media.title_card.present / video.present` | 作为当前节点一次性事件记录 |
| `systemFlags` | 不进快照，仍从 `content().system_flags` 读当前节点能力位；unlock 列表由平台层上报全局（M6 接口已存在） |

未知 `policy` 值按"保持"处理，不报错、不写进校验器硬编码——契约只允许追加语义。

### cue 与回调

- 保留 `PlaySeFn`（`cue.h`）；新增 `PlayBgmFn(const std::string& asset_id, bool play, int fade_ms, bool loop, void*)`（`stage.h`），签名经回调上下文注入。
- Stage 在 `applyStep` 解析 BGM 时按上表决定是否调 `PlayBgmFn`；`onEnter` 仍触发 immediate SE。
- 新增 `Stage::revealChars(size_t n)`：转发到 `mCues.onCharRevealed(n)`，让 at_char cue 有真实触发路径；多次调用只触发尚未触发的 cue（`fire` 已有去重）。
- `cue.h` 新增一个"抑制式全标记"方法：把所有 cue 标记为已触发但**不调用播放回调**，供 `onAfterRestore` 使用。不改动既有 `onInstantReveal` 语义。

### onAfterRestore

- 签名：`bool onAfterRestore(const StepResult &step)`。
- 前置：调用方已对 `stage.session()` 完成 `LoadSlotSave`（再自行 `StepUntilSuspendOrEnd` 取 step）或 `RewindToStep(..., step)`。**Stage 不重复推进核心**。
- **持续状态的来源**：core 存档不含演出快照，所以不能靠 step 自己携带的状态恢复。规则是——Stage 从 `mSession.graph` 的入口出发，沿 `step.final_state.history` 的边序列，把沿途每个 presentation 节点的 `content` 做一次**纯数据重演**（只累积快照，不调用任何播放回调、不应用任何 effect、不推进 Session），直到到达 `step.node_id`，再用当前节点 content 覆盖一次性事件。这重建出的背景/CG/角色/BGM 是"到该节点为止声明过的累积值"，与正常推进到该节点的结果一致。
  - 这不违反 v3.1 第 8 条"回溯不重放旧节点 `entryEffects`"：重演的是**表现层的 content 声明**（无副作用的纯渲染数据），不是 core 的 effect；core 状态完全由调用方的 restore 决定。
  - 重演时 `history` 中可能经过 router/终态节点——它们没有 content 声明，跳过即可。
  - 重演必须是确定性的：节点按 `history` 顺序、角色按 slot 顺序，结果可复现。
- **静默约束**：整个恢复路径（重演 + 当前节点装载）禁止调用 `PlaySeFn` 与 `PlayBgmFn`。SE cue 先 `configure` 再"抑制式全标记"；BGM 只更新快照的 active/asset/fade/loop 字段，不重发播放请求。恢复后 `advanceTime` 与输入照常触发新 cue。
  - 这回答了"恢复后 BGM 如何继续"：快照里 BGM 状态已重建好，但**是否重新出声由平台后端在 M5 决定**（例如收到快照变更事件后再决定是否 play）；M3 的日志回调阶段无需重播。
- 内部其余部分：用 `step` 重建 content、display、分页、选项索引（复用 `applyStep` 的解析部分，但不重置 Session，也不触发 cue/回调）。
- 返回 false 仅当 `step.kind == Error`；错误信息写入 `error()`，与 `load` 的错误路径一致。
- host 测试直接构造恢复场景断言：快照重建正确（背景/BGM 是沿途累积值，不只是当前节点声明）、`triggeredCount()` 全满且 **SE 与 BGM 播放回调均零调用**、`advanceTime` 不补播、新的 immediate / `revealChars` 仍能触发。

### VnView 适配

- 构造增加 `ResolveAssetPathFn` + context；`render()` 在清屏后、正文前，按快照的 `background_asset_id` 查纹理缓存并绘制（缺失资源则跳过、不崩溃、不阻断正文）。
- `playSe` / 新增的 `playBgm` 回调仍是日志，保留 M3 的"假回调"边界。
- HUD 文案、选项面板颜色与布局、结局/错误画面逐字不变；`pageSize()` 继续作为绘制分页唯一真源。

## 已定细节

- 日期与文件：设计文档 `docs/superpowers/specs/2026-12-04-m3-presentation-loop-design.md`，按仓库惯例提交。
- 快照放在 `stage.h`，header-only；BGM 回调类型也在 `stage.h`，SE 回调复用 `cue.h`。
- `onAfterRestore` 用 `StepResult` 作为唯一输入，不接收 Session，避免与 core 的 restore API 重复推进；持续状态靠"沿 history 重演 content"重建，静默、零播放回调。
- voice 作为当前节点一次性事件进快照（字段 asset_id / actor_id / interrupt_previous），不验证播放、不进持续状态。
- 背景 transition 不进快照、M3 不做淡入；它仍可从 `content().scene.background.transition` 读取。
- 逐字机不做；`revealChars(n)` 只是 cue 驱动入口。
- 快照的 `characters` 用 `std::vector<CharacterSpec>`（与 `SceneView` 一致）；按 slot 覆盖时保持既有顺序，追加新 slot 排在末尾。
- 背景纹理缓存在 VnView 内（`std::map<std::string, SDL_Texture*>`），析构时统一释放；资源缺失只记日志。

## 测试策略

新增 host 单测放 `tests/test_stage.cpp`（经 `test_main.cpp` 直接 include），三项任务分别追加：

- Task 1（快照）：背景 sticky/切换、CG、角色按 slot 合并、BGM policy 三态、`systemFlags` 读取、未知 policy 容错。约 5 个用例。
- Task 2（cue/恢复）：BGM 回调在 play/stop 时触发、`revealChars` 触发 at_char、`onAfterRestore` 重建快照（累积值，非仅当前节点声明）、恢复时 SE/BGM 回调零调用、恢复后新 cue 可触发。约 5 个用例。
- Task 3（平台）：不加 host 用例，靠 Switch 构建与样例包验证背景渲染。

按现有 TDD 流程：先写测试看 RED，再实现到 GREEN；每任务独立提交、独立审查。

## 验收标准

- `presentation/` 零平台头；core 与契约不变。
- host 全绿：140 + 约 10 = 约 150 个用例，0 失败。
- 恢复后不补播历史 cue 有直接断言。
- Switch 默认构建与样例包构建均 EXIT=0；`romfs/` 仅 `.gitkeep`。
- 作者指南补 M3 边界说明（快照是什么、哪些演出未实现、真实出声归 M5）。

## 留给实施者

- 快照结构体的具体字段名、访问器命名、`PlayBgmFn` 的参数顺序，在计划阶段锁定；本设计只约束语义。
- 背景纹理缓存的淘汰策略（本设计只要求缓存不释放直至 VnView 析构）。
- `title_card` / `video` / 屏幕特效的快照字段若实施中发现更合适的表达，可以调整，但不得把它们变成回调推动作。
- 若 `stage.h` 在实施中超过约 400 行，拆分到 `presentation/snapshot.h` 并在计划中说明。
