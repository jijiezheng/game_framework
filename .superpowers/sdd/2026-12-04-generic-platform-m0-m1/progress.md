# SDD ledger — plan: F:/ai/game_dev/docs/superpowers/plans/2026-12-04-generic-platform-m0-m1.md

## 执行环境

- 分支：`platform-m0-m1`（从 `main` @25fc7b7 新建）。
- 基线提交：`d5c1e28`（`chore: snapshot platform baseline before M0-M1 refactor`），包含计划批准前已有的全部未提交改动；计划执行从该提交起算。
- 工作目录：`F:/ai/game_dev` 原地工作，未建 linked worktree。
  Ruling: 计划把主机测试命令、Switch 构建命令、游戏包迁出目标全部写成绝对路径（`F:/ai/game_dev`、`F:/ai/game_dev-gamepack`），linked worktree 会使这些命令指向错误目录；用专用分支隔离替代目录隔离，成本是主检出目录被本分支占用，收益是计划原文命令可直接使用。
- 用户拥有的 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md` 已在基线提交中包含计划批准前的既有修改；本计划执行期间不得再改。
- Spec：`docs/superpowers/specs/2026-12-04-generic-platform-design.md`（已批准）。

## 变更前扫描（pre-flight）

共享文件/接口的任务对：

| 任务对 | 一方产出 / 另一方消费 | 发现 |
| --- | --- | --- |
| Task1 ↔ Task3 | Task1 产出 `Manifest` / `LoadManifest` / `ResolveAsset` / `JoinPath`；Task3 消费 | 签名一致；fixture manifest 含 `assets`，坏包 fixture 缺 `assets` 属合法旧包。Ruling: Task3 坏包缺 `assets` 不得视为错误。 |
| Task2 ↔ Task3 | Task2 产出 `IResourceProvider::read`；Task3 消费 | 签名一致。Task2 测试读 `docs/framework-game-contract.md`，Task1 只追加字段行，仍含 `format_version`。无冲突。 |
| Task1、2、3 ↔ 构建文件 | 三者都修改 `Makefile` 与 `tests/CMakeLists.txt` | 顺序执行、各自 commit 累积改动；审查以各任务 BASE→HEAD 计算，无冲突。 |
| Task3 ↔ Task4 | Task3 建立 fixture；Task4 迁出真实 `romfs/` 数据 | 路径不重叠；Task4 的 `git add -A romfs` 只提交删除。无冲突。 |
| Task4 ↔ Task5 | Task4 改 `main.cpp` 与开发指南；Task5 只读检查 | 一致。 |
| Task1 ↔ 契约文档 | Task1 修改 `docs/framework-game-contract.md` | 该文件非用户拥有的旧规格文档，允许修改。 |

单任务自洽检查：

| 任务 | 检查 | 发现 / 裁定 |
| --- | --- | --- |
| Task1 | 7 个测试 vs 解析器规则 | 自洽；`format_version` 非整数/≠1 → `UnsupportedVersion`，`title`/`entry` 缺失/非字符串/空 → `MissingField`。 |
| Task2 | 2 个测试 vs 文件实现 | 自洽；测试用仓库根相对路径，与“不依赖绝对工作目录”不冲突。 |
| Task3 | fixture 规格 vs `gamepack_graph_preserves_content_raw` | **冲突**：测试断言 `content_raw` 含 `"speaker"`，但 fixture 规格只定义 `dialogue.text`。Ruling: fixture 的 `content` 追加 `"speaker":"fixture"`（fixture 专有合成值，不含真实游戏名），测试按计划原文保留。代价：fixture 比计划文字多一个字段，若审查判为超范围，在 fix loop 中改测试而非改 fixture。 |
| Task3 | `LoadGraph` 调用 | 实测 `Status LoadGraph(const std::string&, Graph&)`；`GamePack` 加载器需把 `Status` 转成 bool + error。 |
| Task4 | 数据迁出 | 用户已授权；执行顺序为复制 → 核对 → 删除，不动 `H:/code/rea/smjre/`。 |
| Task5 | grep 边界检查 | `source/main.cpp` 允许 SDL/Switch 头；检查范围只限 `source/core` 与 `source/presentation`。 |

## 进度

- Task 1: complete (commits d5c1e28..7d97224, review clean)
  - 审查 ⚠️ 两项已核实：117 个测试证据在报告中（110+7）；Makefile:59 与 tests/CMakeLists.txt:15 均带 `-fno-exceptions -fno-rtti`，host CMake 亦为 C++11 构建。
  - Minor（未修）：`JoinPath` 无独立单测，交由 Task 2/3 消费侧覆盖。
- Task 2: complete (commits 7d97224..fe63d83, review clean)
  - DONE_WITH_CONCERNS 已裁定：RED 在 CMake 生成阶段失败仍为有效 RED；`_CRT_SECURE_NO_WARNINGS` 用于消除 MSVC C4996、保持测试输出干净，接受；相对路径测试按计划从仓库根运行；Switch 构建由 Task 4/5 执行。
  - 审查 ⚠️ 已核实：`docs/framework-game-contract.md` 确含 `format_version`；编译标志由 Makefile:59 / tests/CMakeLists.txt:15 保证。
- Task 3: complete (commits fe63d83..6f454cb, review clean)
  - DONE_WITH_CONCERNS 已裁定：brief 的 git add 行遗漏 `tests/fixture_game_bad`，但该目录是缺脚本用例的必需依赖，补进同一提交正确；RED 在 CMake 生成阶段失败仍属有效 RED。
  - 审查 ⚠️ 已核实：测试证据在报告中（123/0，110+7+2+4）；编译标志同上。
  - Minor（未修）：`LoadGamePack` 的 manifest 损坏路径无独立用例，任务 1 的 `LoadManifest` 测试已覆盖该行为。
- Task 4: complete (commits 6f454cb..3e0d767, review clean)
  - DONE_WITH_CONCERNS 已裁定：`VnView::load(path)` 保留且路径来自 manifest，符合 brief Step 4 的 M1 许可；nro 不含游戏包数据属预期；`story.json` 实际已被 git 跟踪，无影响。
  - 审查 ⚠️ 已核实：控制器已验证 `F:/ai/game_dev-gamepack/` 八个文件（含 manifest）齐全、七个迁出文件字节大小一致；`romfs/` 仅余 `.gitkeep`；`source/` 下 grep 无 `kScriptPath` / `story.v31.graph.json`。
  - 审查包说明：完整 diff 9.6 MB（ deleted 8 MB JSON），审查使用同内容的 curated 版本（剔除七个数据文件 diff 体，保留提交列表、stat 与代码/文档 hunk）。
- Task 5: minor (deferred): 探针首次编译的 C4530 警告留在报告中，已标注为废弃尝试；host 构建为 `ninja: no work to do`，但 Task 4 刚完成全量构建与 123/0 验证；探针在仓库根生成未跟踪 `*.obj`，后续可用 `/Fo` 指向临时目录。
- Task 5: fix round 1/5 (1 addressed, 0 open — raw verification evidence appended, SUPERSEDED markers kept; commits none, HEAD 4c37b3d)
- Task 5: complete (commits 3e0d767..4c37b3d, review clean after 1 fix round)
  - 审查 ⚠️ 已核实：控制器已核对 `git log -1 --format=%B` 与 `F:/ai/game_dev-gamepack/manifest.json`；`H:/code/rea/smjre/` 与旧规格文档未被本计划改动。

## 最终全分支审查（final review）

- 审查范围：`d5c1e28..4c37b3d`，5 个提交；curated 审查包 45 KB（完整包 9.6 MB 仅多七个已迁出数据文件的删除体）。结论：Ready to merge = Yes；无 Critical / Important。
- Deferred minor 分诊结论：`JoinPath` 无独立单测、`LoadGamePack` 坏 manifest 无独立用例、C4530 首次探针警告、`ninja: no work to do` 证据、未跟踪 `*.obj` 均可延期——后者不进提交，且 Task 4 已完成全量 Switch 构建与 123/0 验证；无一项必须修复才能合并。
- 最终审查新增 Minor 的处理：
  - `format_version` 缺失被归为 `UnsupportedVersion` 而非 `MissingField` — Ruling: 保持 M1 现状，计划 Task 1 Step 4 明文规定「非整数或不等于 1 → UnsupportedVersion」且 7 个用例不含缺失分支；把它记为计划措辞缺口，下一里程碑连同契约字段校验一起修。代价：缺失字段的诊断文案仍会误报为版本不支持。
  - `ParseError` 无直接单测 — Ruling: 延期，`LoadManifest` 的 no-throw parse 分支只有 2 行且 `LoadGamePack` 会原样透传错误；代价：manifest 损坏的直接回归保护缺失，建议 M2 与 `JoinPath` 测试一并补。
  - `LoadGraph` 的 `Status` 被折叠为泛化 error 字符串 — Ruling: 延期，计划只要求 bool + 非空 error；代价：剧本校验失败时诊断粒度不足。
  - 开发指南仍以“当前”指代已迁出数据 — Ruling: 延期，属文案；代价：读者可能误判数据仍在框架仓库。
  - `framework_min` 校验与 manifest 无 `font` 时的内置字体回退 — Ruling: 明确划入后续里程碑（前者需独立契约与测试，后者依赖 VnView 平台化解耦 M2）；代价：M1 只按字段存在性读取，不满足契约中可选的语义承诺。
- 工作区处理 Ruling: 本仓库 `.gitignore` 注释明确要求 `progress.md` / `task-*-brief` / `task-*-report` 入库随代码演进；把这些决策记录提交进仓库并把大型 review diff 留在被忽略的 scratch 目录，而不是按通用流程删除整个工作区。代价：`.superpowers/` 中保留未跟踪的审查 diff（约 20 MB），可随时清理。
