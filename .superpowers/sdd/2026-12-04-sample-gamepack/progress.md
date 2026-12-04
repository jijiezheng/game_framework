# SDD ledger — plan: F:/ai/game_dev/docs/superpowers/plans/2026-12-04-sample-gamepack.md

## 执行环境

- 分支：`sample-gamepack`（从 `main` @e14cd1f 新建）。
- 基线提交：`e14cd1f`。工作区在执行前有未跟踪文件（*.obj、zip、计划/规格文档），均不属于本计划范围，不提交。
- 工作目录：`F:/ai/game_dev` 原地工作，未建 linked worktree。
  Ruling: 计划把 host 测试、Switch 构建、字体子集路径全部写成 `F:/ai/game_dev` 绝对/仓库根相对路径，linked worktree 会使命令指向错误目录；沿用上次 M0-M1 的同类裁定，用专用分支隔离。代价是主检出目录被本分支占用，收益是计划原文命令可直接使用。
- Spec：`docs/superpowers/specs/2026-12-04-sample-gamepack-design.md`（已批准）。
- 基线测试：123 个测试，0 个失败，0 处断言失败。

## 变更前扫描（pre-flight）

共享文件/接口的任务对：

| 任务对 | 一方产出 / 另一方消费 | 发现 |
| --- | --- | --- |
| Task1 ↔ Task2 | Task1 产出 `tests/test_sample_pack.cpp`、样例包根、manifest 与资源；Task2 追加三个用例并消费包根与加载器 | 路径与接口一致；顺序执行、分别提交。Task2 的 RED 来自缺 `script/story.graph.json`，`LoadGamePack` 不读脚本，Task1 的 GREEN 不受影响。无冲突。 |
| Task1 ↔ Task3 | Task1 产出 `examples/sample_gamepack/`；Task3 用 `ROMFS=examples/sample_gamepack` 打包并写仓库根 `README.md` | Task1 写的是包内 `README.md`，Task3 写仓库根 `README.md`，路径不重叠。`Makefile:47 ROMFS := romfs` 为普通赋值，命令行 `make ROMFS=...` 可覆盖；`Makefile:157` 据此设置 `--romfsdir`。无冲突。 |
| Task2 ↔ Task3 | Task2 产出 `script/story.graph.json`；Task3 打包该文件并更新文档 | 顺序执行；Task3 的 Switch 验证必须在 Task2 提交之后。无冲突。 |
| 三项 ↔ 既有测试 | 三项共用 `tests/test_main.cpp`（仅 Task1 修改）与 host 套件 | 仅 Task1 追加 `#include "test_sample_pack.cpp"`；逐任务 BASE→HEAD 计算审查范围，无冲突。 |

单任务自洽检查：

| 任务 | 检查 | 发现 / 裁定 |
| --- | --- | --- |
| Task1 | Step 1 写 `tests/test_sample_pack.cpp`，Step 2 要求两个新用例 `[FAIL]`，但 Step 5 才把 include 加进 `tests/test_main.cpp` | **冲突**：不接入 include 则新用例根本不参与编译，RED 看不到它们。Ruling: Step 1 写测试文件时同步加入 include，Step 2 的 RED 因此可见；Step 5 退化为确认 GREEN。代价：include 改动与测试同属一个提交，符合 TDD 精神。 |
| Task1 | 字体来源与工具 | 已核实 `F:/ai/game_dev-gamepack/font/NotoSansSC.otf` 存在、`/d/Program Files/Python314/Scripts/pyftsubset.exe` 存在、Python 3.14.2 可用；来源包无现成 LICENSE，需按计划从 GitHub 取 OFL 1.1 全文。若网络不可用须在报告中说明，不得省略许可文件。 |
| Task1 | `LoadGamePack` 契约 | 已核实 `LoadGamePack` 只读 manifest，不读 entry；缺 `script/story.graph.json` 不影响 Task1 两个用例的 GREEN。 |
| Task2 | `content_raw` 断言 vs 解析器 | 已核实 `content.h` 读 camelCase `assetId` / `seList` / `charIndex` / `onSkipPolicy` / `choiceStyle` / `saveEnabled` / `titleCard`，`trigger.mode="at_char"` 映射到 `AtChar`；计划字段名一致。 |
| Task2 | 校验器告警 | 已核实 `CheckLockedHints` 对非字面真 guard 的 choice 要求 `locked_hint`；计划给 `e_sample_take` / `e_sample_lock` 均写明，隐藏选项无 guard。`ROUTER_WITHOUT_FALLBACK` / `MULTIPLE_UNCONDITIONAL_AUTO` 由节点分散与 guard 规避。 |
| Task2 | 选项排序与锁定提交 | 已核实 `machine.cpp` 按 priority 降序；锁定选项 `SubmitPlayerChoice` 返回错误且不清挂起态，故再次 step 仍在 NeedChoice。计划断言自洽。 |
| Task3 | Switch 打包与工作区 | `Makefile` 命令行覆盖有效；计划要求 `git status --short romfs` 为空（仅 `.gitkeep`）。若 `ROMFS` 覆盖在本机 libnx 规则下失效，按 spec 允许临时暂存脚本并在结束时清理。 |

## 进度

- Task 1: complete (commits e14cd1f..fe13d0e, review clean)
  - RED 证据在报告中（125 用例、2 失败、17 处断言失败）；GREEN 为 125/0/0。
  - 预检include 裁定已执行；OFL.txt 按 URL 取得全文并补版权声明。
  - 审查 ⚠️ 三项已核实：字体源 `NotoSansSC.otf` mtime 仍为 2026-12-02 03:35（未改）；`H:/code/rea/smjre/` git status 干净；`tests/test_manifest.cpp:84 manifest_without_assets_still_loads` 在 GREEN 125/0 中通过。
  - Minor（未修）：包内 `README.md` 中文、`OFL.txt` 含 © —— Ruling: "文本用 ASCII" 约束针对样例剧本/渲染文本，文档不受限；brief 自身也要求许可含版权声明。
  - Minor（未修）：`tools/make_sample_assets.py` 两处 `os.makedirs(..., exist_ok=True)` 重复 —— 无害，不值得单独提交。

- Task 2: fix round 1/5 — spec ❌：Review Focus 要求断言 `content_raw` 原始串含 `seList` / `dialogue`，实现只断言 `parseContent` 解析结果（`test_sample_pack.cpp:109`）。
  - Ruling: 计划 Review Focus 与 spec 的“`content_raw` 原样透传”目标均明确要求此断言，审查意见成立；补两条 `CHECK(...find(...) != npos)`。代价是两行测试代码，不改产品行为。
  - 修正前 HEAD：3354908；修正后 HEAD：7c31ab2（新增两行原始串断言，报告已附覆盖用例与 128/0/0 输出）。
- Task 2: fix round 1/5 复审查阅通过：finding ADDRESSED，无新增 Critical/Important，无 out-of-scope 观察。
- Task 2: complete (commits fe13d0e..7c31ab2, review clean after 1 fix round)
  - RED 证据在报告中（三个新用例 FAIL）；GREEN 128/0/0；`ValidateGraph` 零错误零告警。
  - 审查 ⚠️ 已核实：运行时 PASS 状态与零告警由实现者报告中的原始输出给出，复审查阅已核对。

- Task 3: complete (commits 7c31ab2..da02eba, review clean)
  - 审查 ⚠️ 已核实：报告含 `make ROMFS=examples/sample_gamepack` 与默认构建的退出码 0、8 个样例包文件写入 RomFS 的日志、默认版仅 `.gitkeep`、nro 体积回落 9,572,013→9,501,541 B、host 128/0/0；控制器复核当前 `git status --short romfs` 为空。
  - 审查 ⚠️ 已核实：外部字体源 mtime 仍为 2026-12-02 03:35；`H:/code/rea/smjre/` 为普通目录（非 git 仓库），本计划 git diff 不含其路径；受保护规格文档无改动。
  - 文档含 README“验证样例包”两命令、指南 §10 样例资源包（目录/流程/M1 边界/命令），与 `story.graph.json` 逐项一致。

## 最终全分支审查（final review）

- 审查范围：`e14cd1f..da02eba`（4 提交），审查包 30,930 B。结论：Ready to merge = With fixes；无 Critical / Important。
- 唯一新 Minor：包内 README 仍称剧本「暂不提供」且目录树缺 `script/`，与 Task 2 产物和作者指南 §10 矛盾 —— 已派单个修正子代理，提交 `b628c8b`（`docs: update sample gamepack README to reflect bundled script`），单文件 +3/-2；报告附 128/0/0 无回归证据。
- 修正范围复审（`da02eba..b628c8b`）：finding ADDRESSED，无新增 Critical/Important，无 out-of-scope 观察。最终结论：Ready to merge = Yes。
- Ledger minor 分诊：README 中文/OFL ©、`os.makedirs` 重复、`make_wav` 重复建目录均无需修复即可合并。
