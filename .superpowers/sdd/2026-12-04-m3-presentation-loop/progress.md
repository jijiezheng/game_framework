# SDD ledger — plan: docs/superpowers/plans/2026-12-04-m3-presentation-loop.md

## Pre-flight scan

BASE = cea6114（main 上设计+计划已提交，host 基线 140/0）

| 任务对 | 一方产出 / 另一方消费 | 发现 |
| --- | --- | --- |
| Task 1 → Task 2 | T1 产出 `StagePresentation` / `presentation()` / 累积规则；T2 消费并重演 | 顺序依赖，非冲突。`replaySnapshot` 复用 T1 的 `accumulateSnapshot` 语义，T2 不得改 T1 的累积规则。 |
| Task 1 → Task 2 | T1 的 `MakeChoiceChain` helper（同一 `test_stage.cpp` 匿名 namespace）；T2 复用 | 合法：两任务改同一文件、同一 namespace，T2 直接调用 T1 已定义的 helper。但 T2 的 dispatch 必须提醒该 helper 已存在，不得重名重定义。 |
| Task 1 → Task 2 | T1 的 5 参数 `Stage` 构造；T2 扩展到 7 参数带默认值 | 顺序依赖。T2 必须给新增两参数默认值，保证 T1 的既有 5 参数调用全部继续编译。 |
| Task 2 → Task 3 | T2 产出 `PlayBgmFn` / `presentation()` / `revealChars` / `onAfterRestore` / `session()`；T3 的 VnView 消费 `presentation()` 与 `PlayBgmFn` | 顺序依赖，非冲突。T3 不改 stage.h。 |
| Task 3 内部 | `main.cpp` 的 `Graph graph;` 必须先于 `VnView view;` | 计划已明确；M2 修过的裸指针生命周期契约，T3 不得回退。 |

逐任务自洽性：
- Task 1：5 个用例与累积规则逐条对应；测试用 5 参数构造与"本任务不改构造签名"一致。
- Task 2：`PlayBgmFn`（5 参数）与构造扩展（7 参数，后两个默认）签名一致；恢复用例的 `RecordCheckpoint(store, state.history.size(), state)` 与源码 `step_index == state.history.size()` 一致（已核对 manager.cpp:496）；`RewindToStep(..., step)` 重载存在（manager.h:97）。`stage_restore_is_silent` 与 `stage_restore_then_new_cue_can_fire` 需在同一恢复 helper 上构造带 after_ms/immediate cue 的图——计划文字已给出 cue 构造值，实施者照抄 `stage_cue_advance_time_fires_after_ms` 的 JSON 写法即可。
- Task 3：三条 Switch 构建命令顺序（默认→样例→默认恢复）与文档要求一致；host 不编译 vnview.cpp/main.cpp，靠构建验证。

### 预检裁定

- Ruling: 沿用原地专用分支 `m3-presentation-loop`，不开 linked worktree — 计划中的 Switch 命令绑定 `F:/ai/game_dev` 绝对路径，linked worktree 会让命令打到错误目录 — 代价：主检出目录被本分支占用。
- Ruling: T2 复用 T1 的 `MakeChoiceChain`，不新建同名 helper — 两任务改同一文件同一 namespace，重定义会编译失败 — 代价：T2 dispatch 需显式提醒 helper 已存在。
- Ruling: 错误画面优先于背景绘制（T3）— 保持 M2 锁定的"错误画面逐字不变"，背景不能盖到 error 分支 — 代价：`render()` 中需先判 Error 再调 `renderBackground()`。

## Progress

- Task 1: complete (commits cea6114..7bc7ba3, review clean)
  - 审查 ⚠️ 已核实：`test_stage.cpp` 由 `tests/test_main.cpp:6` include（M2 时已加，本任务无需改）；`parseContent` 无失败返回路径（`content.h:405`，非法 JSON 返回 `valid=false` 的空 View），无失败分支守卫需要。
  - Minor（deferred，交最终审查分诊）：`tests/test_stage.cpp:325-350` 角色测试只覆盖新槽追加，未覆盖同槽整条覆盖分支（代码 `stage.h:135 *target = in` 正确，仅缺测试保护）；`tests/test_stage.cpp:401-426` 一次性事件只测 titleCard/voice，未测 video/screen_effects 的逐节点清空。
- Task 2: complete (commits 7bc7ba3..2b09e88, review clean)
  - 审查确认两处测试预期修正未削弱断言：`stage_restore_is_silent` 改用默认 skip 策略使 cue 恢复前保持未触发，`stage_restore_then_new_cue_can_fire` 用恢复前计数 `se_count` 断言 `se_count+1`，比绝对 `1` 更严格。
  - Minor（deferred，交最终审查分诊）：`stage.h:360-375` `replaySnapshot` 先写 `mPresentation` 再返回、调用方再自赋值，注释称"纯数据操作"与写入成员的表述不符，无功能缺陷；`test_stage.cpp:600-636` 恢复图形无法区分"重演完整 history"与"只重演入口+当前节点"；`stage.h:148-152` `onAfterRestore` 的 Error 分支无单测（brief 限定 5 例）。
- Task 3: complete (commits 2b09e88..acdb0c1, review clean after 1 concern fix)
  - Ruling（实现者 DONE_WITH_CONCERNS）：`main` 的 `VnView view` 析构晚于 `SDL_DestroyRenderer`，缓存纹理的 `SDL_DestroyTexture` 作用于已释放资源，是真实生命周期违规而非观察项。修复（acdb0c1）用内层作用域 + `script_failed` 标志让 view 先析构、出作用域后统一清理——代价：控制流多一个 bool 与 else 分支；收益：纹理生命周期由作用域边界结构性保证，成功/失败两路径均无重复清理。
  - 审查 ⚠️ 已核实：「main 是 VnView 唯一调用方」由 Switch 全量构建间接佐证（所有编译到的调用点均更新）。
  - Minor（deferred，交最终审查分诊）：`vnview.cpp:320-324` 背景加载失败无负缓存，每帧重复 I/O 与日志；报告"零警告"结论仅由 `tail -3` 推断，证据陈述偏强。
  - 运行时证据：Switch 默认→样例→默认三条 EXIT=0，每次 romfs 干净；样例 `sample_bg.png` 进 nro、默认 nro 不含；受保护文档与外部包未改；最终 host 150/0/0。
- Final review: "With fixes" → fix wave 2 Important (commits acdb0c1..2ad20e7, scoped re-review clean)
  - Ruling（最终审查分诊）：修 2 项 Important——① 恢复重演测试改四节点链，背景声明落在中间节点 S_02，使"入口+当前"实现必然失败，真正守卫 spec Review Focus #1；② `VnView` 加 `std::set<std::string> mFailedAssets` 失败负缓存，避免每帧重复 I/O 与日志刷屏。理由：前者是核心验收点的唯一守卫、后者是真实可见缺陷，成本都低于未来排查。**不修**：其余 Minor（replaySnapshot 自赋值、onAfterRestore Error mStep、video/screen_effects 与同槽覆盖测试、stage.h 行数、构建证据陈述）—— 低危清理，不阻塞合并。代价：多一个修复提交与复审轮；收益：核心语义有回归保护、可见缺陷消除。
  - 复审确认：四节点链的背景声明确实在中间节点、负缓存不毒化 assetId；延后项均未触碰；host 150/0/0、Switch 三构建 EXIT=0 且 romfs 干净。
