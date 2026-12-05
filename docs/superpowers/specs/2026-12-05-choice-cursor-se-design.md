# 选项焦点移动音效（光标音）— 设计文档

日期：2026-12-05
状态：待审查
前置：`main`（贴图菜单标签开关已交付；host 312/312；Switch clean build EXIT=0）

## 1. 意图与 why

用户实测反馈：切换菜单选项时没有音效，原游戏有「鼠标悬停音效」。

核实结论：这是**框架功能缺失**，不是包配置问题。三项事实：

1. `Stage::handle(ChoiceUp/ChoiceDown)`（`stage.h:276-282`）只更新 `mChoiceIndex`，没有任何音效调用。
2. SE 播放回调 `mPlay` 仅由 `TypewriterCueDispatcher` 驱动，触发时机固定为节点进入 / 行进入 / 打字机字符 / 计时到期 / 快进补播，与焦点移动无交集。
3. `InteractionView`（`content.h:120-128`）与契约文档均不存在光标音 / 悬停音字段。无论包怎么配都产生不了该音效。

**语义边界（必须诚实声明）**：当前框架**没有鼠标输入**，`vnview.cpp` 只读方向键 `kInputUp` / `kInputDown`（`vnview.cpp:152-153, 178-181`）。原游戏的「鼠标悬停音」在本框架的等价功能是「**焦点移动音**」——同样是焦点目标发生变化时播放一次，但输入源是方向键而非鼠标。真正的鼠标悬停检测需要平台后端输入扩展，属独立里程碑，本设计不做。

## 2. 目标 / 非目标 / 反目标

### 目标

1. 作者可在节点 `content.interaction` 声明一条可选的**焦点移动音效**（光标音），方向键切换选项且焦点**实际变化**时播放一次。
2. 字段形状与现有 SE 一致：`assetId` + `volume`（0..1 倍率），复用既有 `PlaySeFn` 回调，不新引入回调签名。
3. 缺省（未声明 / 空 assetId）时行为与当前完全一致：不播放、不报错、不提升 `format_version`。
4. 读档 / 回溯恢复路径静默，不补播光标音；恢复后的新按键输入正常触发。

### 非目标

- 鼠标输入 / 真正的悬停检测（需平台后端输入扩展）。
- 每个选项不同的光标音（逐项配置）。
- 确认音（按下确认时播放）——这是另一种音效，不在本轮范围。
- 通用 `screenEffects` 渲染管线、立绘 motion、video、桌面 / Web 后端。
- 改 `source/core/`：core 不解析 `content`，光标音字段随 `content` 原样透传。

### 反目标（做了反而算失败）

- 在 `onAfterRestore` / `replaySnapshot` / 读档路径触发光标音。
- 焦点未变化（如单选项、 ChoicesUp 在唯一项、按错方向）时仍播放。
- 光标音经过 `TypewriterCueDispatcher` 的 `triggered` 标记，导致只播一次或被 `onInstantReveal` / 分段静默吞掉。
- 新字段破坏既有包的输出：`format_version` 保持 `1`，未声明包行为逐字节不变。

## 3. 约束（继承既有工程约定）

- C++11；`-fno-exceptions -fno-rtti`；错误用 `Status` / bool + 输出参数，不用异常。
- `source/core/`、`source/presentation/`、`source/shell/` 零平台头；音效播放经注入的 `PlaySeFn` 回调。
- 新单测由 `tests/test_main.cpp` 直接 `#include`，**不改** `tests/CMakeLists.txt`。
- 容器用 `std::map` / `std::set` 保证确定性遍历。
- 字段解析沿用 `content.h` 的 `detail::str` / `detail::number` 辅助与既有容错风格（非法值静默降级、不报错）。

## 4. 关键事实与验证数据

| 事实 | 依据 |
|---|---|
| 焦点移动只改索引 | `stage.h:276-282`：`mChoiceIndex = (mChoiceIndex + dir) % n`，无音效 |
| SE 回调只有一条路径 | `stage.h` 中 `mPlay` 唯一注入点是 cue 调度器（`configure`），无其他调用点 |
| 方向键是唯一选项输入 | `vnview.cpp:152-153` 读 `kInputUp` / `kInputDown`；无鼠标 / hover 代码 |
| 节点级 SE 会在进入时触发一次 | `stage.h:557` `mCues.onEnter()`；这不能替代焦点移动音（时机不同） |
| 选项索引恢复后置 0 | `stage.h:192` / `stage.h:559`：`mChoiceIndex = 0` |
| 锁定项仍可成为焦点 | `stage.h:276-282` 只按位置回绕，不过滤 `selectable`；确认时才检查 `selectable`（`stage.h:297-304`） |
| `PlaySeFn` 签名 | `typedef void (*PlaySeFn)(const std::string &, double, void *)`（`cue.h:29`） |
| `volume` 语义 | `SeCue.volume`（`cue.h:21`）默认 1.0；后端 `switch_backend.cpp:79-82` 将其按 0..1 倍率映射到 0..128 chunk 音量，再与 `setVolumes` 的全局通道音量相乘 |

## 5. 方案与取舍（已定案）

### 5.1 字段归属与形状 — A：全局单条，写在 `interaction`

- A（采用）：`content.interaction.cursorSe = { "assetId": "se_cursor", "volume": 0.7 }`。解析为 `InteractionView::CursorSeSpec cursor_se`（含 `present`、`asset_id`、`volume`，默认 1.0）。所有选项共用一条，与原游戏「全局光标音」一致。
- B：逐项写在 `menuMap.items[].cursorSe`。代价：list 模式无 `menuMap` 时无处可写；且原游戏只有一条光标音，逐项属过度设计。不采用，但字段形状预留，未来可扩展为「`interaction.cursorSe` 全局默认 + `items[].cursorSe` 逐项覆盖」，本轮不做。
- C：写在 `audio` 块。代价：`audio` 是节点级一次性资源，语义上是「进入节点播放」而非「焦点变化播放」，会与 cue 调度混淆。不采用。

### 5.2 触发时机 — A：索引实际变化时立即回调

- A（采用）：在 `Stage::handle` 的 `ChoiceUp` / `ChoiceDown` 分支，先记录旧索引，更新后若 `新 != 旧` 且 `mPlay != nullptr` 且 `cursor_se.present` 且 `asset_id` 非空，则直接调用 `mPlay(asset_id, volume, mPlayContext)` 一次。不经过 cue 调度器。
- B：把光标音装进 cue 列表用 `immediate` 触发。代价：`triggered` 标记会让它只播一次，且 `onInstantReveal` / 分段静默会吞掉，语义错误。不采用。
- C：在 `VnView` 层播放。代价：Stage 是视图状态唯一真源，焦点索引在 Stage 内；放 VnView 会重复判定且 host 单测无法覆盖。不采用。

### 5.3 锁定项与边界 — A：按焦点位置触发，不按可选性

- A（采用）：焦点移动到 `selectable=false` 的项也播放（光标移动本身与能否确认无关，与原游戏一致）。单选项（n=1）或方向不改变索引时不播放（`新 == 旧`）。空 choices 不进入分支。
- B：只对可选项目播放。代价：焦点会停在锁定项上却不发音，与原游戏光标行为不一致。不采用。

### 5.4 恢复静默 — A：只在主动输入路径触发

- A（采用）：光标音只在 `Stage::handle(ChoiceUp/ChoiceDown)` 中调用。`onAfterRestore` / `applyStep` / `replaySnapshot` 不调用 `handle`，天然静默；恢复后玩家新按键才触发。
- B：在 `onAfterRestore` 里按索引补播。代价：违反恢复静默契约。不采用。

### 5.5 解析容错 — A：复用 detail 辅助，非法值静默降级

- **宿主对象前提**：`parseInteraction`（`content.h:477-482`）对缺失 / 非对象 `interaction` 直接返回默认视图。因此 `cursorSe` 只在 `interaction` 存在且为对象时被读取；纯 list 包若只写 `{"cursorSe":...}` 而无 `interaction` 包装不会生效。T1 必须覆盖此例，文档示例必须给出完整 `interaction` 包装。
- `assetId` 非字符串 / 缺失 → 空串（不播放）。本轮只接受 camelCase `assetId`（与 `detail::str` 既有用法一致），不额外支持蛇形 `asset_id` 别名。
- `volume` 非数字 / < 0 / > 1 → **仅 cursorSe 解析期**钳到 `[0, 1]`；缺省 → 1.0。注意 `parseSeCue`（`content.h:313`）不钳 volume，后端 `switch_backend.cpp:81` 自行钳；cursorSe 在解析期钳制的目的是让 host `PlayRecord` 与真机行为一致。**不报错、不提升 `format_version`**。
- `cursorSe` 不是对象 / 未声明 → `present=false`，行为与当前一致。

## 6. 不变量（可测试）

记 `C` = 当前焦点索引，`n` = choices 数，`S` = `cursor_se`。

1. **缺省兼容**：未声明 `cursorSe` 或 `assetId` 为空时，任意次 `ChoiceUp`/`ChoiceDown` 均零播放回调；既有包行为不变。
2. **焦点变化才播放**：`n>1` 且 `C` 改变时恰好播放一次；`n=1` 或空 choices 或索引不变时零播放。
3. **回绕正确**：`C=0` 按 `ChoiceUp` → `C=n-1` 并播放一次；`C=n-1` 按 `ChoiceDown` → `C=0` 并播放一次。
4. **锁定项也播放**：焦点移到 `selectable=false` 项仍播放一次；在该项按 `Advance` 不提交核心、也不额外播放光标音（`stage.h:297-304`）。
5. **参数正确**：回调收到的 `asset_id` 与 `volume` 与声明一致（含 volume 钳制）。
6. **恢复静默**：`onAfterRestore` 后零播放；随后一次方向键输入才按不变量 2 播放。
7. **不干扰 cue**：光标音不计入 `triggeredCount()`，不被 `onInstantReveal` 跳过 / 补播；节点级 SE 仍按原时机独立触发。
8. **契约隔离（静态检查，非单测）**：`source/core/` 不出现 `cursorSe` / `cursor_se` / 焦点音字面。

## 7. 实施切片

| 任务 | 产出 | 验证 |
|---|---|---|
| T1 解析与视图 | `content.h` 新增 `CursorSeSpec` / `InteractionView::cursor_se` / `parseInteraction` 解析 | 单测：缺省 / 完整 / 无 interaction 包装 / 非对象 / 空 assetId / volume 钳制 |
| T2 Stage 接线 | `stage.h` 的 `ChoiceUp`/`ChoiceDown` 分支按焦点变化调用 `mPlay` | 单测：不变量 1–5、7（PlayRecord 计数与参数），含锁定项按 Advance 不提交不播放 |
| T3 恢复静默 | 确认 `onAfterRestore` 不触发；补单测不变量 6 | 单测：恢复零播放 + 新输入触发 |
| T4 文档对齐 | 作者指南新增 §13.8（或并入 §13.7 之后）补 `cursorSe` 字段、完整示例、语义与「方向键焦点音、无鼠标输入」边界声明；`framework-game-contract.md:114` 表现层字段列举同步 | 文档审查 |
| T5 测试接线与核心约束核对 | `tests/test_cursor_se.cpp` 由 T1 一次性 `#include` 到 `tests/test_main.cpp` 的 `test_line_cursor_restore.cpp` 之后（复用其 helper）；T5 只读核验接线唯一且位置正确，确认 `source/core/` 无表现层字面、`tests/CMakeLists.txt` 未改 | grep + git diff |

依赖关系：T1 → T2 → T3；T4、T5 可与 T3 并行。每项独立审查。

## 8. 风险与缓解

| 风险 | 缓解 |
|---|---|
| 快速连续按键导致音效叠加 | `PlaySeFn` 交给后端处理（与现有 SE 同路径）；框架只保证「每次焦点变化一次回调」，不额外去重 |
| 用户误以为是鼠标悬停 | 文档与最终交付说明明确「方向键焦点移动音；无鼠标输入」，不夸大能力 |
| 字段被误写进 `audio` 或 `menuMap` | 解析只在 `interaction` 根读取；文档给完整示例；未知位置字段静默忽略 |
| 锁定项焦点音与确认拒绝音混淆 | 文档明确：焦点音在移动时播放，确认拒绝是另一回事（本轮不做确认音） |
| volume 越界导致音量异常 | 解析时钳到 `[0,1]`，与 `se_volume` 全局倍率相乘由后端负责 |

## 9. 验收标准

- [ ] host 单测全过，新增用例覆盖不变量 1–7（8 为静态检查）
- [ ] `source/core/` 无 `cursorSe` / `cursor_se` / 焦点音字面；`tests/CMakeLists.txt` 未改动
- [ ] `format_version` 保持 `1`；缺省包行为逐字节不变
- [ ] Switch clean build EXIT=0；RomFS 仅 `.gitkeep`
- [ ] 文档明确声明「方向键焦点移动音，非鼠标悬停；无鼠标输入支持」
- [ ] 真机清单补一项：包内 STITLE 贴图菜单上下切换焦点 → 每次播放光标音；读档恢复后首次按键才播放

### 假设标注

- 「与原游戏一致」的判断基于用户口述（原游戏有鼠标悬停音），仓库内无原游戏资源或文档可核对；字段形状按用户口述与既有 SE 契约推断，真机音效听感待用户验收。

## 10. 与用户前述讨论的对应

| 用户议题 | 本方案处理 |
|---|---|
| 「切换菜单选项没有音效」 | T2 焦点变化时调用 `PlaySeFn` |
| 「原游戏有鼠标悬停音」 | 语义等价实现为焦点移动音；诚实声明框架无鼠标输入，真悬停需独立里程碑 |
| 「框架缺失还是配置问题」 | 认定为框架缺失，新增 `interaction.cursorSe` 字段供配置 |
| 「全局 vs 逐项」 | 采用全局单条（`interaction.cursorSe`），与原游戏一致；逐项覆盖预留未做 |
