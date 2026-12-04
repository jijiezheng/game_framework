# SDD ledger — plan: F:/ai/game_dev/docs/superpowers/plans/2026-12-04-m4-shell.md

## Setup

- Branch: `m4-shell`（原地专用分支，用户明确要求按 M2 既有做法；不使用 worktree，因为计划使用绝对路径）。
- Base: `f55af43`（main，计划提交）。
- Spec: `docs/superpowers/specs/2026-12-04-m4-shell-design.md`（用户已批准）。
- Execution: subagent-driven；每个任务新实现子代理 + 独立任务审查 + 最终全分支审查。

## Pre-flight scan（Task 1 前执行）

| 任务对 / 任务 | 共享文件或接口 | 检查结果 / 裁定 |
| --- | --- | --- |
| Task 1 ↔ Task 3 | `CreditLine` 定义于 `manifest.h`；Task 3 的 `PackDescriptor` 消费 | 无冲突；Task 3 必须 include `manifest/manifest.h`，不得另定义同名字段 |
| Task 1 ↔ Task 4 | `CreditLine` / `Manifest::credits` | 无冲突；Task 4 只读取 |
| Task 2 ↔ Task 3 | `SaveBackend` 接口；Task 2 实现文件后端，Task 3 通过注入接口消费 | 无冲突；Task 3 单测用内存实现，不依赖文件后端 |
| Task 2 ↔ Task 6 | `FileSaveBackend(file_path, key_prefix)` | 无冲突；Task 6 按包 ID 构造不同前缀实例 |
| Task 3 ↔ Task 4 | 同一文件 `shell.h` | 无冲突；Task 4 只追加字段/行为，保留 Task 3 的 `Shell` / `ShellView` / `ShellAction` 命名 |
| Task 3 ↔ Task 6 | `Shell` / `ShellView` / `LoadPackIndex` / `ChooseShellFont` / `PackIdFromRoot` | 无冲突；Task 6 只消费 |
| Task 4 ↔ Task 6 | `setGlobalState` / `setSlotOccupancy` / `ShellView` | 无冲突；Task 6 在选中包后调用 |
| Task 5 ↔ Task 6 | `Stage::attach` / `VnView::stage()` | 无冲突；Task 6 读档路径使用 |
| Task 1 ↔ Task 6 | 文档 | 无冲突；Task 1 改契约，Task 6 改作者指南与 README |
| Task 1 自洽 | 测试断言与实现一致 | 通过：credits 解析 + 旧包空值，契约文档同步 |
| Task 2 自洽 | 5 个用例、单文件存储、计数 155 | 通过 |
| Task 3 自洽 | 8 个用例、模式分流、计数 163 | 通过 |
| Task 4 自洽 | 6 个用例、设置/鉴赏/credits、计数 169 | 通过 |
| Task 5 自洽 | 2 个用例、`attach` 不推进、计数 171 | 通过 |
| Task 6 自洽 | 无新增 host 用例、三次 Switch 构建、计数 171 | 通过 |

裁定：预检无需额外裁定；计划文本内部一致，按 Task 1 → 6 顺序执行。

## Tasks

Task 1: complete (commits f55af43..6fb1b14, review clean)
- Reviewer ⚠️ 项已核对：测试证据在 `task-1-report.md` 完整存在（RED C2039 / GREEN 152/152）；未覆盖的 `format_version` 报错与 `FindMember` 位于未改动上下文，非本任务缺口。Minor 建议（边界用例、示例 JSON、迭代器风格）不阻塞。
- 环境注记：host 测试需手工注入 MSVC + Windows SDK 环境；详见 `task-1-report.md`。

Task 2: fix round 1/5 (1 addressed, 0 open — ReadStore 把打不开当作不存在；commits a0ef07a..2e15465)
Task 2: minor (deferred): Save 非原子写（trunc 后写失败会留下半写文件）；brief 计数 155 为笔误（实际 158）；MSVC `/EHs-c-` 下 STL C4530 警告；空但存在的文件按损坏处理；窄字符路径的 UTF-8 限制。
Task 2: complete (commits 6fb1b14..2e15465, review clean after fix)
- Ruling: 实现者报告的计数差异按实际 158 采纳，不改代码；IO 错误复用 `InvalidSessionState` 是冻结 `Status` 下的可接受选择，core 只特判 `NodeNotFound`。
- Reviewer ⚠️ 项已核对：TDD 证据在 `task-2-report.md`（RED 缺键误报 / GREEN 158/158），非真实缺口。

Task 3: complete (commits 2e15465..7f1c214, review clean)
- Ruling: PackSelect 菜单按索引声明顺序展示，不按字符串排序——设计文档明确“菜单光标循环顺序按声明顺序”，排序约束针对集合展示（GlobalState），不是菜单项。
- Ruling: `packs/index.json` 的 `font` 非字符串时静默忽略，与其他契约字段“未知/类型不符忽略”一致，不报错。
- Reviewer ⚠️ 项已核对：`task-3-report.md` 有 RED 缺头编译失败与 GREEN 166/166 输出；brief 计数 163 为笔误（158+8=166）。

Task 4: Ruling: plan-mandated 测试名 `shell_slot_occupancy_and_pack_isolation` 声称跨包隔离但只断言槽位文案 — 设计中的跨包隔离由 Task 2 前缀隔离测试锁住；测试名属计划笔误而非行为缺口，按最小改动重命名为 `shell_slot_occupancy_display`，断言不变，并记入修复轮。
Task 4: minor (deferred): `SaveSettings()` 丢弃 Save 的 Status（设置尚未被消费，落盘失败影响低）；构造函数冗余调用 `RefreshSettingsItems()`；损坏设置仅测 `"{"` 一种形态；brief 计数 169 为笔误（166+6=172）。

Task 4: fix round 1/5 (1 addressed, 0 open — plan-mandated 测试名改名；commits d6efc34..35e1cf3)
Task 4: minor (deferred): 计划文档中仍引用旧测试名 `shell_slot_occupancy_and_pack_isolation`，最终文档同步时改为 `shell_slot_occupancy_display`。
Task 4: complete (commits 7f1c214..35e1cf3, review clean after fix)
- Reviewer ⚠️ 项已核对：`task-4-report.md` 有 RED 6 用例失败与 GREEN 172/172；编译约束由源码与既有 CMake 保证。

Task 5: complete (commits 35e1cf3..2c3f825, review clean)
- Ruling: 平台头 grep 命中的是改动前既有的否定式注释（"不依赖 SDL/libnx"），M2 设计明确注释不算代码依赖；无 include 违规。brief 计数 171 为笔误（172+2=174）。
- Ruling: `attach` 不重置 `mStep` 是机械抽取 `load` 初始化块的必然结果；Task 6 读档路径必须新建 VnView、先 attach 后 restore，不得先 load。
- Task 5: minor (deferred): 恢复用例未恰好使用 `PrepareRestoreStage`（语义等价）；恢复后 `revealChars`/`advanceTime` 冗余断言（图无定时 cue）。
- Reviewer ⚠️ 项已核对：`task-5-report.md` 有 RED C2039 与 GREEN 174/174。

Task 6: Ruling: const-cast 写 `view().hint` 是计划文件清单限制下的权宜之计，但破坏封装 — 允许本轮修改 `source/shell/shell.h`，追加 `void setHint(const std::string&)`，main 改走 setter 并加一个 host 用例锁定接口；代价是多一个公开方法。
Task 6: Ruling: 无字体时 Fatal 只画纯色并写日志是设计文档明文决定，接受该 plan-mandated 行为，不改。
Task 6: minor (deferred): warning 永久粘滞（切包后不清除）；配置字体但文件缺失只写日志；`SaveSettings()` 忽略 Save 状态（Task 4 既有推迟项）。

Task 6: fix round 1/5 (3 addressed, 0 open — 空索引回退 / const-cast / 文档不一致；commits 89ff185..c2ee6c0)
Task 6: complete (commits 2c3f825..c2ee6c0, review clean after fix)
- Reviewer ⚠️ 项：host/Switch 结果来自报告；最终审查阶段做一次独立 host 验证。
- 控制器独立复验：host 175/175 通过（`core_tests.exe` 末行）。

## Final review

Task 6: Ruling: 最终审查的 Critical 1（包字体按容器根解析）与 Critical 2（空字体仍进游戏）是 load-bearing 缺陷，merge 前必须修；Important 3（Confirm 不调整数值设置）与 Important 4（boot 未重置 global）同批修。
Task 6: Ruling: Minor 5-8（SaveSettings 状态、warning 粘滞、非原子写、Shell 层槽位用例）确认为真实但低风险，推迟到后续里程碑；非原子写的爆炸半径在最终审查中已重新评估，仍列推迟但需在选择器中向用户明示。

Final review: clean after one fix wave (c2ee6c0..19d0d50, 4 findings addressed, 0 open)
- 控制器独立复验：host 178/178；Switch 默认/样例/默认 EXIT=0，`romfs/` 仅 `.gitkeep`。
- 分支 `m4-shell` 未合并；下一步由用户选择。
