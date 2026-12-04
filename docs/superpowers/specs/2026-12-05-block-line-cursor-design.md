# 块句结合：presentation 块内行游标 — 设计文档

日期：2026-12-05
状态：待审查
前置：`main`（解耦部署已真机验收通过；host 220/220）

## 1. 意图与 why

冻结规格 `2026-12-03-galgame-framework-design.md` §3 写「每句台词 = 一个 presentation 节点」，
但真实剧本 `story.v31.graph.json` 的 175 个 presentation 节点是**场景块**：`dialogue.text`
平均 1945 字符、最大 22132 字符，按 `\n` 分为 19406 行。由此产生三个实际后果：

1. `CommitSlotSave` 的存档只含 core session（`State.context` 有 `current_node_id`），
   没有任何块内位置；`onAfterRestore` 无条件 `revealAllText()`，读档必然从块首整页全显。
2. `RewindStore.step_index = 已消费边数`，一个块一条边，回溯一步退一整块。
3. 一个块携带一份 `voice` / `bgm.play` / `scene`，拆句会让这些节点级一次性数据重复触发。

此前评估的两条路——「转换器一句一节点」需要改外部禁区项目并重新生成剧本；
「块级节点 + 表现层行游标」需要为句级回溯重新设计快照模型——都有明显代价。

本方案采用**块句结合**：保留 presentation 节点作为块（分支/过渡边界），把块内行号作为
**表现层私有状态**存进 `State.context`。核心的图、边、快照、存档、回溯模型全部不动，
句级进度随存档与快照天然持久化。这与 Galgame 的实际形态一致：块内顺序演绎，块尾选择或
自动过渡进入下一块；`(node_id, line_cursor)` 唯一定位一句。

## 2. 目标 / 非目标 / 反目标

### 目标

1. 场景块内按行推进，玩家每次 Advance 前进一行（一屏多行时按页推进，末页再换行的语义
   与现有 `Stage` 一致）；块内最后一行读完才提交核心边。
2. 行游标写入 `State.context`，格式为 `vn.line_cursor`（number）；随槽位存档与
   `RewindStore` 快照自动持久化，读档/回溯后恢复到同一行，而非块首。
3. 空文本块（真实剧本 58 个，承载 choice 出口）视为零行块，直接作为分支点，不产生行。
4. 新增句级资源事件（可选）：`dialogue.lineEvents[]` 按行号声明 SE/voice/CG 等，
   表现层按 `line_cursor` 触发；未声明时行为不变。
5. 不改 `source/core/` 任何语义；不改 `format_version`；不改现有 v3.1 content 块的解析纪律。

### 非目标

- 修改外部转换器 `H:/code/rea/smjre/` 或重新生成真实剧本（用户禁区）。
- 把行游标提升为核心契约字段或提升 `format_version`——它是运行时表现层状态。
- 合成句级 node_id（此前论证的四项障碍均不成立时不采用）。
- 桌面 / Web 后端；video；立绘 motion；屏幕特效。

### 反目标（做了反而算失败）

- 核心模块出现 `vn.line_cursor`、`lineEvents` 等表现层字段名。
- 每次读档重新播放块内已触发的 SE / voice（恢复静默契约，M6 R6）。
- 把 `\n` 切分做成启发式断句（如按句号再拆）——真实剧本已用 `\n` 明确分行，禁止二次推断。
- 行游标越界时不钳制而让绘制/取事件越界访问。

## 3. 约束（继承既有工程约定）

- C++11；`-fno-exceptions -fno-rtti`；错误用 `Status` / bool + 输出参数，不用异常。
- `source/core/`、`source/presentation/`、`source/shell/` 零平台头。
- 容器用 `std::map` / `std::set` 保证确定性遍历。
- 不改 `tests/CMakeLists.txt`；新单测由 `tests/test_main.cpp` 直接 `#include`。
- 不改 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md`（用户拥有的冻结稿）。
- 既有快照语义：「边 effects 已应用、目标节点尚未进入」；回溯只重进目标节点一次。

## 4. 关键事实与验证数据

| 事实 | 实测 |
|---|---|
| 真实剧本 presentation 节点 | 175 个；117 个非空文本、58 个空文本 |
| 分行方式 | `dialogue.text` 用 `\n` 分行，19406 行，无空行、无 CR |
| 最大块 | `PROL_A` 22132 字符 |
| 空文本块 | 承载 3–5 条 choice + auto 出边，是分支点而非「无台词展示节点」 |
| 存档载荷 | `CommitSlotSave` 写 `format/slot/silent_steps/suspend_kind/state`，`state` 含 `context` |
| context 序列化 | `StateToJson` / `StateFromJson` 完整读写 `context`；core 只写 `current_node_id` / `entered_node_id`，不清空其他键 |
| 回溯快照 | `RewindStore.snapshots[step]` 是整份 `State`，含 `context`；恢复后 `StepUntilSuspendOrEnd` 一次 |
| cue 现状 | 真实剧本无 cue；demo 包 `at_char.charIndex=3` 以整块文本为基准 |

## 5. 方案与取舍（已定案）

### 5.1 行游标归属 — A：`State.context` 双键（node_id 绑定 + 行号）

- A（采用）：存两个键——`vn.line_node_id`（string，游标所属节点）与 `vn.line_cursor`
  （number，0 基台词行号）。core 不认识这两个键，只做通用标量存取；存档/快照天然携带。
  表现层是唯一读写方。读取游标时**必须**先比对 `vn.line_node_id` 与当前 `node_id`，
  不匹配则视为 0——这是快照时点问题的正解（见 §5.4）。
- B：扩展存档 JSON 顶层新增字段。代价：要改 `CommitSlotSave` / `LoadSlotSave` 与格式校
  验，且回溯快照不含该字段，句级回溯仍不成立。
- C：把行号塞进 `content_raw`。代价：污染不透明 content，且 core 序列化时不解析，无法
  在恢复路径取回。

### 5.2 块内推进 — A：台词行号与折行页双层映射，核心边仍在块尾提交

**必须区分两个概念**：`vn.line_cursor` 是**台词行号**（`\n` 切分后的逻辑行，对应 Galgame 的
「一句」）；`Stage::mPage` 是**折行页号**（`displayLines()` 的数组下标，`buildDisplay()` 先按
`\n` 断段再按 `text_width` 测宽折行，`stage.h:423-466`）。一屏 `body_lines=14` 折行，
一次 Advance 前进一个折行页，**不等于**一句——审查 Critical 1 已证实。

- A（采用）：`buildDisplay()` 同时构建 `line_starts[]`——每个台词行的首个折行下标。
  `handle(Advance)` 语义保持：打字机未完则全显本页；已完且非末页则 `++mPage`；
  已完且末页才提交核心边。**折行翻页时**同步游标：若 `mPage` 越过 `line_starts[k+1]`，
  则 `vn.line_cursor = k+1`。恢复时反向映射：`mPage = line_starts[c] / pageSize`。
  这样不改变现有 Advance/打字机/选项语义，只增加一层逻辑行↔折行页映射。
- B：每个 Advance 提交一次核心边。代价：回到句级节点，需改核心粒度。
- C：核心新增 `SubmitLineAdvance` API。代价：改三 API 稳定契约，需提升 `format_version`。

### 5.3 句级资源 — A：可选 `dialogue.lineEvents[]`，按行号索引

- A（采用）：`dialogue` 下新增可选 `lineEvents` 数组，元素含 `line`（0 基行号）与
  资源事件（复用现有 `audio.seList` / `voice` / `scene` 的事件结构）。表现层按
  `line_cursor` 取当前行的事件触发；未声明时行为与现在完全一致。
- B：把现有 `audio.seList` 的 `at_char.charIndex` 改解释为「块内绝对字符位置」。代价：
  现有 demo 包数据要改，且无法表达「某句触发 CG」。
- C：每句生成一个 content 块。代价：回到合成节点方案。

### 5.4 空文本块 — A：零行块，直接作为分支点

- A（采用）：`dialogue.text` 为空 → 行数为 0，`line_cursor` 恒为 0，块尾直接提交 choice/auto。
- B：为维持视觉节奏插入空行。代价：玩家看到空白页，且无资源可加载，无收益。

### 5.5 恢复与回溯 — A：绑定校验 + 打字机重配 + 按行分段静默

审查发现两个必须修正的实现缺陷：

1. **快照时点问题（Critical 2）**：`RewindRecorder` 在 `ConsumeEdge` 的 `EmitTransitionTaken`
   处采集（`machine.cpp:320-334`），此时 `current_node_id` 已指向**目标节点**，但
   `vn.line_cursor` 仍是**旧块**的行号。回溯恢复该快照后按行号定位会落错块。
   **修正**：游标双键中 `vn.line_node_id` 记录归属；读取时若 `!= 当前 node_id` 则清零。
   换节点时（Stage `applyStep`）表现层写入新 `node_id` 并清零游标。
2. **打字机未重配（Critical 3）**：现有 `VnView::onAfterRestore`（`vnview.cpp:234-246`）
   只调 `revealAllText()`，而 `revealAll()` 设 `revealed=total`——`total` 来自上一次
   `configure()`（`vnview.cpp:105/195`），对新节点可能是旧值或 0，导致恢复后正文空白或截断。
   **修正**：`onAfterRestore` 内按恢复页重调 `mTypewriter.configure(PageCharCount(...))`
   再 `revealAll()`。

- A（采用）：`onAfterRestore` 流程——① 校验 `vn.line_node_id == step.node_id`，不匹配则
  `c=0`；② 钳制 `c` 到 `[0, lineCount)`；③ 由 `line_starts[c]` 反算 `mPage`；④ 重新
  `configure(PageCharCount(...))` 并 `revealAll()`；⑤ 把 `c` 及之前行（`line <= c`）的 cue
  标记为已触发但不补播，`c` 之后行的 cue 保持未触发——当前行已被玩家看到，其 at_char cue
  必须一并静默，否则 `revealAllText()` 内的 `revealChars()` 会重播；⑥ 背景过渡仍抑制（M6 R6）。
- B：恢复时整页全显且游标归零。代价：丢块内进度，即当前缺陷。
- C：恢复时重放块内 cue。代价：违反恢复静默契约，音效叠加。

**静默按行分段（Important 5）**：`cue.h:98-101` 的 `markAllTriggeredSilently()` 会标记全部
cue，若直接用于行游标恢复会吞掉游标之后行的 lineEvents。正确做法是新增按行分段版本，
只静默 `c` 之前的 cue；这是 T3 与 T4 必须同一任务或严格串行的原因。

**回溯接线范围（Critical 4）**：`main.cpp` 当前**没有** `RewindToStep` 调用（仅
`tests/test_manager.cpp` / `test_stage.cpp` 使用）。本里程碑的句级回溯只在 host 单测层
验证「快照恢复后游标准确」；真机 UI 的回溯入口不在本轮范围，文档必须显式标注，
避免误称「真机支持句级回溯」。

## 6. 不变量（可测试）

记 `L` = 当前块 `dialogue.text` 按 `\n` 切分后的行数（空文本块 `L=0`），`c` = `vn.line_cursor`。

1. **范围**：`0 <= c < max(L, 1)`；设置时越界钳制，不抛异常、不越界访问；`L=0` 时 `c=0`。
2. **核心透明**：`source/core/` 源码中不出现字符串 `vn.line_cursor` / `vn.line_node_id` /
   `lineEvents`。注意 `Effect` 可写任意 context 键（state.cpp:73-75），故「作者不得写 `vn.`
   前缀」由本文档约定而非代码强制，需在作者指南声明。
3. **持久化**：`CommitSlotSave → LoadSlotSave` 往返后 `(vn.line_node_id, c)` 不变；
   `RewindStore` 快照恢复后，若快照 node_id 与当前节点一致则 `c` 保留，否则清零。
4. **恢复静默**：读档/回溯后，`c` 及之前行（`line <= c`）的 cue 全部 `triggered=true` 且播放回调
   调用次数为 0；`c` 之后行的 cue 仍为未触发；SE / voice / BGM 回调均不重播。打字机必须按恢复页
   重新 `configure` 后 `revealAll`，不得沿用上页 `total`。
5. **块边界**：`Advance` 在非末折行页只改页与可能的 `c`，不调用 `SubmitAdvance`；在末页才
   提交核心边。打字机未完时 Advance 只全显本页，不改 `c`。
6. **空块**：`L=0` 的块不产生行，`c=0`，`NeedChoice` / `auto` 边语义不变；`pageCount()` 为 1。
7. **确定性**：相同 `(node_id, c, content)` 下 `displayLines()` / `line_starts[]` / 行事件集合
   完全一致。
8. **无二次断句**：分行只按 `\n`，不得按中文标点再拆（测试用含「。」「……」的单行验证）。
9. **auto/skip 同步**：`pacing.type=auto` 自动推进与 `SkipToEnd` 必须同步更新 `c` 到对应行，
   不得停留在旧值；`SkipToEnd` 后 `c = L-1`（`L>0`）。

## 7. 实施切片（待计划阶段细化）

| 任务 | 产出 | 验证 |
|---|---|---|
| T1 行切分与映射 | `presentation/block_lines.h`（header-only）：`SplitLines` / `line_starts[]` / 游标钳制 / 行↔页双向换算 | 纯函数单测：19406 行数据集、空块、越界、二次断句禁止、折行页映射 |
| T2 Stage 接入 | `Stage::buildDisplay()` 产出 `line_starts[]`；`handle(Advance/SkipToEnd)` 与 auto 推进同步 `c`；换节点写 `vn.line_node_id` 并清零 | 单测：非末页不提交、末页提交、游标随页更新、auto/skip 同步、空块 choice |
| T3 恢复与静默（含句级事件） | `VnView::onAfterRestore` 重新 configure 打字机、绑定校验、按 `c` 分段静默；`cue.h` 新增按行分段静默；`content.h` 解析 `lineEvents` | 单测：往返存档、快照 node_id 匹配/不匹配、零重播回调、`c` 后 cue 保持未触发、无声明兼容 |
| T4 VnView/main 接线 | 读档路径（main.cpp:313 附近）确保 `onAfterRestore` 在 LoadSlotSave+Step 后调用；真机清单补场景块中途存档项；标注真机无回溯 UI | host 往返测试 + 真机清单审查 |
| T5 文档对齐 | 契约/开发指南中声明 `vn.` 前缀保留与作者禁用；运行不变量清单 | 文档审查 |

依赖关系：T1 → T2 → T3 → T4 → T5。T3 与句级事件合并（审查 Important 5：分段静默
必须同时处理 lineEvents，不能拆成可并行的两任务）。每项独立审查。

## 8. 风险与缓解

| 风险 | 缓解 |
|---|---|
| `context` 命名空间被游戏脚本误用 | `vn.` 前缀由表现层保留；不变量 2 保证 core 不认识它；作者指南声明禁用（代码不强制，因 Effect 可写任意键） |
| 旧存档没有游标双键 | `vn.line_node_id` 缺失视为不匹配 → `c=0`（块首），与现有行为一致；不报错、不提升 `format_version` |
| 快照携带旧块游标 | 双键 node_id 绑定校验（§5.5）；不匹配即清零，测试覆盖匹配/不匹配两路 |
| 行号与 content 版本不一致（转换器改了文本） | 行号钳制到 `[0, L)`；最坏情况定位偏移但不崩溃；后续可在存档加 content hash（本轮不做） |
| 19406 行文本每次 parse 的性能 | 块切换时才重建 `line_starts[]`；`SplitLines` 避免重复分配，host 实测 |
| 58 个空文本块的 choice 行为回归 | 不变量 6 专门覆盖；真机清单加空块分支回归项 |
| 真机无回溯 UI 却被误认为支持句级回溯 | §5.5 显式标注范围；验收标准不写真机回溯项 |

## 9. 验收标准

- [ ] host 单测全过，新增用例覆盖不变量 1–9
- [ ] `source/core/` 无表现层行号字段；`tests/CMakeLists.txt` 未改动
- [ ] host 层：槽位存档往返与快照恢复都回到块内同一行，SE/voice/BGM 零重播回调，
      打字机按恢复页重配（不沿用旧 total）
- [ ] host 层：`vn.line_node_id` 匹配/不匹配两路都有测试，空文本 choice 块行为不变
- [ ] Switch 默认构建 EXIT=0，`romfs/` 仅 `.gitkeep`
- [ ] 真机清单补一项：场景块中途存档 → 返回标题 → 读取 → 回到同一行
- [ ] 文档中明确标注：真机 UI 当前无回溯入口，句级回溯仅在 host 层验证

## 10. 与用户前述五项讨论的对应

| 用户议题 | 本方案处理 |
|---|---|
| 节点粒度（一句 vs 场景块） | 块为节点、句为块内行；不改冻结稿的 presentation 节点定义，补写块内语义 |
| choice 优先、绝不自走 auto | 已在 `machine.cpp` 实现；在契约补充为稳定不变量（另案 P0） |
| 快照时点与 entryEffects 只一次 | 本方案不动；在契约补充为正式不变量（另案 P0） |
| 可选扩展不支持 | 继续保持；本方案不引入任何可选扩展 |
| content 解释约定 | `lineEvents` 属表现层版本相关约定，不进核心契约；另文说明 |
