# 启动链演出能力补全设计（2026-12-06）

- 状态：待审查
- 范围：F2 全屏闪光渲染（推翻 §4.2 决议）、F4 core 新节点定时自动推进、F1 淡入底色可配、F3 贴图 alpha 过渡、次要项 SE 停止/清屏
- 一手依据：`H:/code/rea/smjre/docs/BOOT_TO_MENU_CODE.md`（1:1 代码基线）、`docs/TITLE01_RESOLVED_REVERSE.md`（cdb 动态捕获）、`docs/evidence/`
- 目标：让框架能完整表达原作「SGGG 白闪 → LOGO_02 → SGGG 白闪 → TITLE01 停 500ms → MENU01_N 3 帧浮现 → 菜单挂起」链路

## 1. 背景与已拍板决策

用户对两项设计问题作出决策：

1. **推翻** `2026-12-05-boot-flow-and-map-menu-design.md` §4.2「不实现 screenEffects 渲染管线」的既有决议。本轮实现全屏闪光渲染。
2. F4 走 **core 新节点**，不在表现层用全局自动翻页阈值模拟。

设计稿 `2026-12-04-*`、`2026-12-05-*` 中与此冲突的表述以本稿为准，但不回改历史文档（它们是当时状态记录）。

## 2. 现状证据（已核实）

| 事实 | 依据 |
|---|---|
| `TransitionSpec` 仅 `type`/`duration_ms`/`present`，无颜色 | `content.h:21-25` |
| `ScreenEffectSpec` 有 `type`/`color`/`duration_ms`/`timing`，已解析 | `content.h:41-46`、`content.h:275-288` |
| `screen_effects` 只在 `StagePresentation` 保存，渲染层零消费 | `stage.h:54,506,516-517`，`vnview.cpp` 无引用 |
| 清屏底色固定 `RGB(14,16,26)` | `vnview.cpp:310` |
| `auto_delay_ms` 仅解析进 `DialogueView`，无运行时消费 | `content.h:115,461-463` |
| `presentation` 有 auto 边仍挂起等按键 | `machine.cpp:433-436`（`DecidePresentation`） |
| `action`/`router` 被静默跨越，不渲染画面 | `machine.cpp:502-503`（`VisitCurrentNode`） |
| 节点 kind 白名单仅 presentation/router/action/terminal | `graph.cpp:86-89`（`IsKnownNodeKind`） |
| `StepResult::Kind` 仅 NeedAdvance/NeedChoice/Ended/Error | `types.h:119-120` |
| `SuspendKind` 仅 None/NeedAdvance/NeedChoice/Ended | `types.h:116` |
| 存档字段仅 `format`/`slot`/`silent_steps`/`suspend_kind`/`state` | `manager.cpp:551-555` |
| 菜单贴图全屏不透明绘制，不参与 mFade | `vnview.cpp:486` |
| 淡入 alpha 复用 `drawWithAlpha` 已存在 | `vnview.cpp:365-370` |
| core effect 白名单无 stop_se/clear | `state.cpp:57-77` |
| 时间源：`VnView::update` 的 `dt→ms`，`mFade.advance(ms)` | `vnview.cpp:140,148` |
| 原作 `background(TITLE01) @0061` + `line2(500) @0068` | `006_STITLE.psc:26-27`、cdb `pc=0x66` |
| 原作 `_MAP pool[2]=GRA:MENU01_N,MENU01_F,3`（3 帧渐变） | `BOOT_FULL_REVERSE.md:87` |
| 原作 SGGG 四维 `0xff` 全强度白闪 | `ENGINE_INTERNALS.md` §2.2、`FUNC_425060_REVERSE.md` |

## 3. 范围与非目标

**本轮做**：F4 core 新节点 + 定时推进；F2 全屏 flash 渲染；F1 transition 底色可配；F3 贴图 alpha 过渡；SE 停止（仅启动链需要的 `stop_se_all` 语义）。
**本轮不做**：清屏 `clear()` 独立指令（用背景置空 + 底色可配替代）；鼠标输入；通用 hotspot DSL；改动 `format_version`（保持 1）；把任何真实资源/剧本写进框架仓库。

## 4. F4：core 新节点 `timed`

### 4.1 节点语义

新增节点 kind `timed`，语义：

- 属于展示态：像 `presentation` 一样产生挂起（`NeedAdvance` 语义），渲染 content 画面，不静默跨越。
- 与 `presentation` 的区别：挂起后不等玩家按键，由表现层计时到点自动提交 `Advance`，直到节点推进。
- **结构约束（运行时满足，非静态校验）**：timed 节点应无可选项——`DecidePresentation` 在有 selectable 时返回 NeedChoice（`machine.cpp:422-425`），此时 `StepResult.kind != NeedAdvance`，`autoAdvanceDelayMs()` 返回 -1，自动推进自然不触发（降级为手动选择，不崩溃）。`selectable` 由 guard 运行时求值（`machine.cpp:300-311`），validator 无法静态判定，故不新增静态校验。多页正文由表现层逐页提交 `Advance` 解决（`stage.h:257-263` 非末页只 `++mPage`），不做单页硬约束。
- 延时参数归属（用户拍板"新节点"后的关键设计点）：节点 kind 在 core 白名单内（`graph.cpp:86-89` 扩展），**延时值不在 core**——core 只回答"这是 timed 挂起"，延时值由表现层从 `content.dialogue.pacing.autoDelayMs`（已解析字段 `content.h:115`）读取。理由：core 不解析 content（`graph.h:17-18` 契约），把毫秒数塞进 `Node` 结构会破坏边界；复用已存在的 `auto_delay_ms` 字段避免新增契约字段。
- `autoDelayMs` 缺省/非正数时：timed 节点退化为与 `presentation` 相同（等按键），并记录一条节流诊断；不 Fatal。

### 4.2 core 改动面

| 位置 | 改动 |
|---|---|
| `graph.cpp:86-89` | `IsKnownNodeKind` 增 `timed` |
| `machine.cpp:502-507` | `VisitCurrentNode` 把 `timed` 与 `presentation` 同样走 `DecidePresentation`（产出 `NeedAdvance` 挂起） |
| `machine.cpp:515-529` | `ResumeSuspended` 的节点 kind 校验同步接受 `timed` |
| `types.h:116,120` | **不改** `SuspendKind`/`StepResult::Kind`：timed 挂起复用 `NeedAdvance`，不引入新枚举值。表现层靠 `StepResult.node_kind` 区分 timed 与 presentation |
| `types.h:119-134` | `StepResult` 增 `std::string node_kind`（默认空串，兼容旧调用）；`MakeSuspend`（`machine.cpp:398-405`）填 `node.kind`。**不采用"表现层反查 Graph"备选方案**：`FindNode` 只存在于 `machine.cpp:175` 匿名 namespace，未在任何头文件声明，表现层不可见 |
| `manager.cpp:551-555` | 存档格式不变；timed 挂起的 `suspend_kind=NeedAdvance` 与旧存档兼容 |
| `validator.cpp` | 无 node.kind 合法性检查（加载期 `graph.cpp:421` 已拦），**不改 validator**。timed 不得有 selectable 出边改为**运行时约束**：`DecidePresentation` 在有 selectable 时返回 NeedChoice，此时 `node_kind` 仍为 timed 但 `StepResult.kind != NeedAdvance`，`autoAdvanceDelayMs()` 返回 -1（自动推进自然不触发），包作者需自行保证 timed 节点无选项。静态检查不可行：`selectable` 由 guard 运行时求值（`machine.cpp:300-311`），validator 无法静态判定 |

### 4.3 表现层接线

- `Stage::kind()` 仍返回 `NeedAdvance`；新增只读查询 `Stage::autoAdvanceDelayMs()`：仅当 `mStep.node_kind == "timed"` 且 `mStep.kind == NeedAdvance` 且 `mContent.dialogue.auto_delay_ms > 0` 且**未处于恢复抑制态**时返回该值，否则返回 -1。
- **恢复抑制（阻断项）**：`onAfterRestore` 直接 `mStep = step`（`stage.h:187`），恢复的 timed step 仍带 `node_kind`，若不抑制会误自动推进。`Stage` 增 `bool mTimedRestoreSuppressed`，`onAfterRestore` 置 true；正常 `applyStep` 路径清 false。`autoAdvanceDelayMs()` 在抑制态返回 -1。恢复后玩家首次 `Advance`：**若非末页只翻页，不解除抑制**；到达末页再次 `Advance` 推进核心节点后，`applyStep` 清除抑制——即"恢复后需玩家手动读完整页才能继续自动推进"，杜绝读档瞬间画面自行跳走。
- `VnView::update`：`NeedAdvance` 且 `stage.autoAdvanceDelayMs() > 0` 时，用**原始 ms** 累计（新成员 `mTimedElapsed`），达阈值调用 `Stage::handle(StageInput::Advance)` 一次并清零；`handle` 返回后重新判定 kind/页数，仍在同节点且非末页时继续计时（多行台词逐页自动翻）。同帧不重复推进（每次 handle 后重置本帧计时）。
- `syncNodeVisuals` 换节点时（`mLastVisualNodeId` 变化）重置 `mTimedElapsed`。
- 与全局自动翻页互斥：`mPace.shouldAutoAdvance`（`reading_pace.h:57`）是设置驱动、仅全显后生效；timed 自动推进是节点级、与 `text_speed` 无关。timed 生效时跳过 `mPace` 路径，避免双计时源叠加。

## 5. F2：全屏闪光渲染

### 5.1 数据与决策

- 消费 `StagePresentation::screen_effects`（当前节点一次性，`stage.h:54`）。每个 `ScreenEffectSpec`：`type`/`color`/`duration_ms`/`timing`。
- 本轮只实现 `type == "flash"`（含别名 `white_flash`？不，别名不支持，严格匹配 `flash`）；未知 type 忽略并节流日志，不 Fatal。
- `color`：字符串颜色，支持 `#RRGGBB` 与 `rgb(r,g,b)` 两种写法（解析放纯函数，host 可测）；非法/空 → 默认白色 `#FFFFFF`（对应原作 SGGG 全强度白）。
- `duration_ms`：非正数时按 1 帧处理（渲染一次即清），不 Fatal。
- `timing`：本轮忽略（仅 `immediate` 语义），与节点进入同步触发；文档明确不承诺 `after_ms`/`at_char`。

### 5.2 渲染落点

- 新增平台无关纯函数模块 `source/presentation/screen_flash.h`（header-only，无 SDL）：统一命名 `ParseColor(str, rgb_out)`（供 F1/F2 共用）、`FlashAlpha(elapsed_ms, duration_ms)`、`ShouldRenderFlash()`。F3 的 alpha 直接复用 `background_fade.h::BackgroundFade::alpha()`，不另造 `TransitionAlpha`。
- `VnView` 新增 `FlashState`：`std::vector<FlashCue>` 活跃闪光队列，每项含颜色 RGB、已过 ms、时长。
- **装配点（阻断项）**：`syncNodeVisuals`（`vnview.cpp:280-289`）在 `scene.background.present` 为 false 时提前 return——白闪节点恰属此类。装配必须放在 `mLastVisualNodeId = node;`（`vnview.cpp:285`）**之后**、`if (!scene.background.present) return;`（`vnview.cpp:287-289`）**之前**，且独立于背景过渡逻辑。否则白闪永不装配。
- `update` 用原始 ms 推进队列；`render()` 顺序定为：背景(CG/立绘/正文/选项) → **闪光叠加** → `renderHud()` → 结局层。即闪光盖住画面元素，HUD 绘制在其上（调试信息始终可见）。这与"HUD 之后叠加"的原稿表述相反，以本条为准。
- `render` 叠加用 `SDL_SetRenderDrawBlendMode(SDL_BLENDMODE_BLEND)` + `SDL_SetRenderDrawColor` + `SDL_RenderFillRect(nullptr)`，alpha 按 `FlashAlpha` 线性衰减；恢复原 blend mode，避免污染后续绘制（参照 `drawWithAlpha` 的状态保存）。
- 恢复静默：`VnView::onAfterRestore`（`vnview.cpp:258-277`）显式清空 `mFlashQueue`、`mMapFade.reset()`、`mTimedElapsed = 0`，并把 `mLastVisualNodeId` 设为当前节点（使后续 `syncNodeVisuals` 不重装配）。虽 Stage 恢复路径会经 `StepUntilSuspendOrEnd`（`main.cpp:363`）重新生成带 `node_kind` 的 StepResult，但队列装配只在 VnView 的节点变化检测中发生，恢复路径不触发。host 断言 `flashQueueSize()==0`、`mapFadeActive()==false`；真机验收视觉。
- 动画结束清空队列；同一节点多条 flash 按顺序串行（非叠加）。

### 5.3 与 F1 的关系

F2 实现后，F1（底色可配）作为独立能力仍保留：原作 SGGG 是「闪光」而非「从白底淡入」，两者不可互相替代。但本轮启动链只需 F2；F1 属通用能力补全，与 F2 同批实现。

**叠加顺序（阻断项）**：底色在 `render()` 开头作清屏（`vnview.cpp:310`），闪光在正文/选项之后叠加（`render()` 中段），两者作用于同一帧的不同阶段，互不覆盖。若同节点同时声明 `transition.color=白` 与 `screenEffects[flash]`，结果是「从白底淡入 + 白闪叠加」，由包作者负责避免语义重复；框架不检测冲突，文档注明。

## 6. F1：淡入底色可配

- `TransitionSpec` 增 `std::string color`（缺省空 = 沿用固定底色 `RGB(14,16,26)`，保持现有包行为）。
- 颜色解析复用 F2 的 `screen_flash.h::ParseColor()`。非法值回退固定底色，不 Fatal。
- `renderBackground` 的 `FadeIn` 分支：填充底色为指定色，再按 alpha 叠入新图（现有 `drawWithAlpha` 已具备）。
- `CrossFade` 分支不消费底色（两图交叉），文档明确。
- 测试：颜色解析（合法/非法/缺省）、缺省底色不变、FadeIn 底色正确。

## 7. F3：贴图 alpha 过渡

- `MenuMapView`（`content.h:146-153`）增 `int fade_ms = 0`（可选，缺省 0 = 立即显示，保持现有包行为）。解析 `menuMap.fadeMs`，非数字/<0 钳到 0。
- alpha 计算直接复用 `background_fade.h::BackgroundFade::alpha()`（`mMapFade` 用 `begin(FadeIn, fade_ms)` + `advance(ms)`），不新增纯函数。
- `VnView` 新增成员跟踪 map 贴图淡入：`mMapFade`（`BackgroundFade` 实例）与 `mMapFadeAssetId`。节点进入且 `use_map` 为真时，若 `fade_ms>0` 则 `mMapFade.begin(FadeIn, fade_ms)`；`update` 中 `mMapFade.advance(ms)`；`renderChoices` 贴图分支用 `drawWithAlpha(map_texture, mMapFade.alpha())` 替代 `SDL_RenderCopyEx`。
- 焦点图同步淡入（同一 alpha 值），避免焦点框先于底图出现。
- 与 `showChoiceLabels` 的交互：label 叠加在贴图之后，alpha 不受影响（文字始终立即显示）；若需要文字也淡入，另立里程碑。
- 恢复静默：`VnView::onAfterRestore`（`vnview.cpp:258-277`）执行 `mMapFade.reset()` 并置 alpha 为 255（恢复即完整显示），与闪光队列清空同一处完成。

## 8. 次要项：SE 停止

- 启动链 `stop_se_all(0)` 语义：进入 LOGO/STITLE 时停止所有正在播放的 SE。
- 框架现状无此能力（`state.cpp:57-77` effect 白名单无对应项，SE 只经 cue 播放）。
- 方案（**用户已拍板本轮一并实现**）：`SceneView` 增 `bool stop_se_on_enter = false`；解析 `scene.stopSeOnEnter`；`Stage` 在节点进入时若为真，调用注入的 `StopSeFn` 回调（新增回调类型，与 `PlaySeFn` 并列，`cue.h` 定义）。不改 core effect 白名单。
- **平台停音完整链路**（复审要求，不留空实现）：`platform_backend.h:12-20` 的 `AudioSink` 新增 `virtual void stopAllSe() = 0;`；`switch_backend.cpp` 的 `SwitchAudioSink` 用 `Mix_HaltChannel(-1)` 实现（channel 0 语音保留通道不受影响）；`tests/test_switch_backend_contract.cpp:52` 的 `VoiceProbe` 测试替身补空实现。`main.cpp:311` 的 VnView 构造新增 `StopSeFn` 实参，回调取 `backend.audio()->stopAllSe()`。`VnView` 构造签名变更需同步所有调用点（grep `VnView(` 全覆盖）；因 `vnview.h:35-41` 的 voice 参数已是尾部默认值，新增 `StopSeFn`/context **同样必须带 `=nullptr` 默认值**（C++ 默认参数规则）；`Stage` 构造新增参数也必须带默认值，避免改动十余处测试构造。
- 触发时机：正常节点进入（`applyStep` 路径）调用一次，与 `syncNodeVisuals` 的节点变化检测同帧；不得在 `onAfterRestore` 调用（恢复静默）。
- 缺省 false 保持兼容：未声明 `stopSeOnEnter` 的包行为完全不变。

## 9. 不变量（需在 host 单测验证）

1. `timed` 节点在 core 层挂起为 `NeedAdvance`，不静默跨越；`StepResult.node_kind` 正确携带 `"timed"`。
2. `timed` 节点 `autoDelayMs<=0` 时退化为 presentation 行为（等按键），有节流诊断。
3. `timed` 节点读档恢复后 `autoAdvanceDelayMs()` 返回 -1 且 `timedRestoreSuppressed()` 返回 true（两个独立查询，可断言）；玩家逐页 Advance 到末页再推进核心节点后，抑制解除、恢复自动推进。
4. `flash` 颜色解析（#RRGGBB / rgb() / 非法回退白）、alpha 衰减、未知 type 忽略且不 Fatal。
5. 恢复路径不装配闪光队列、不启动 map 淡入——拆成两层可测：Stage/VnView 暴露只读状态查询（`flashQueueSize()` / `mapFadeActive()`）供 host 断言"恢复后为零/非活跃"；实际像素表现由 Switch 真机验收。
6. transition 底色缺省保持 `RGB(14,16,26)`；非法颜色回退；CrossFade 不消费底色。
7. `menuMap.fadeMs` 解析钳制与缺省；alpha 纯函数正确。
8. `stopSeOnEnter` 缺省 false；节点进入时调用一次；恢复不调用。
9. `source/core/` 不出现 `flash`/`fadeMs`/`screenEffects`/`stopSeOnEnter` 等表现层字面；`format_version` 保持 1；`tests/CMakeLists.txt` 未改。

## 10. 测试策略

- 新测试文件 `tests/test_timed_node.cpp`、`tests/test_screen_flash.cpp`。**单一接线所有者 = T1**：由 T1 在 `tests/test_main.cpp` 的 `test_cursor_se.cpp` include 之后一次性加入两行 include（`test_screen_flash.cpp` 先建空占位，T2 填内容）；T2–T5 只读复用，不碰 `test_main.cpp`，避免共享文件所有权冲突与"T4 验证要求 T5 接线"的时序倒置。
- core 新节点测试复用 `test_stage.cpp:62` 的 `MakeChoiceChain` 风格自建图（helper 在 `tests/test_stage.cpp`，非 `test_line_cursor_restore.cpp`）；timed 挂起用 `StepUntilSuspendOrEnd` 断言 `NeedAdvance` 与 `node_kind`。
- 纯函数（颜色解析、FlashAlpha、BackgroundFade::alpha）host 全覆盖；SDL 实际绘制（闪光盖屏、贴图淡入视觉）仅 Switch 真机验收，不变量 5 的"恢复后队列为空"通过 Stage/VnView 状态查询断言而非像素检查。
- 存量 329 测试零回归。

## 11. 任务切片

| 任务 | 内容 | 依赖 |
|---|---|---|
| T1 core 新节点 + 接线 | `IsKnownNodeKind` 扩展、`VisitCurrentNode`/`ResumeSuspended` 支持 timed、`StepResult.node_kind` 透传（不改 validator）、**tests/test_main.cpp 一次性接线（唯一所有者）**、core 单测 | 无 |
| T2 解析与视图 | `TransitionSpec.color`、`MenuMapView.fade_ms`、`SceneView.stop_se_on_enter` 解析与纯函数（`screen_flash.h` 颜色/FlashAlpha）、填 `test_screen_flash.cpp`（T1 已建空占位） | T1（接线已就位） |
| T3 Stage 接线 | `Stage::autoAdvanceDelayMs()` + `timedRestoreSuppressed()`、`StopSeFn` 回调注入（含 `main.cpp`、`AudioSink::stopAllSe()` 与 `SwitchAudioSink` 实现）；Stage 级单测追加到 `tests/test_timed_node.cpp` | T1、T2 |
| T4 渲染层 | `VnView` 定时推进（含逐页循环）、flash 队列装配/叠加（装配点避开 early return）、底色、map 淡入、`flashQueueSize()`/`mapFadeActive()` 与恢复静默断言；Switch 构建 | T3 |
| T5 文档与约束 | 作者指南/契约/真机清单、core 字面核对、CMakeLists 未改、全量测试（**只读核验接线，不改 test_main.cpp**） | T1–T4 |

依赖：T1（含接线）→ T2 → T3 → T4 → T5。每项独立审查。

## 12. 风险与取舍

- **core 扩 `StepResult.node_kind`**（已定，不再备选）：首轮审查确认"表现层反查 Graph"不可编译——`FindNode` 是 `machine.cpp:175` 匿名 namespace 内的私有函数，未在任何头文件导出。采用 `StepResult.node_kind`，不动 `format_version`、不动存档。
- **恢复后 timed 行为**（已定）：`mTimedRestoreSuppressed` 抑制自动推进，直到玩家读完剩余页并推进到下一节点才解除。语义见 §4.3，本段不重复。
- **flash 与 HUD 顺序**（已定）：闪光盖画面、HUD 在其上（§5.2）。真机验收视觉。
- **SE 停止**（已定，本轮实现）：`StopSeFn` 注入涉及 `main.cpp:311` 的 VnView 构造签名变更，需覆盖所有调用点；恢复路径禁调用。详见 §8。
- **timed 节点换行数**：自动推进逐页提交 Advance（`stage.h:257-263` 非末页只翻页），不做单页硬约束（§4.1）。
