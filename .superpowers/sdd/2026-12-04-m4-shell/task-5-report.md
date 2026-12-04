# Task 5 报告：Stage 非推进挂载入口

## 实现内容

- `source/presentation/stage.h`：新增 `void Stage::attach(const Graph &graph)`。它把原 `load()` 中除 `applyStep` 外的初始化块**逐行原样抽出**：重置 `mSession` 并把 `graph` 指针挂到 `mSession.graph`，恢复 `diag=nullptr`、`silent_steps=0`、`max_silent_steps=64`、`suspend_kind=None`；清空 cue dispatcher / content / presentation / display / 分页 / 选项索引 / 完成态 / 错误串。它不触碰 `mStep`，因此不推进核心、不解析 content、不调用任何 SE / BGM 播放回调。注释重申 `Graph` 必须活得比 `Stage` 久的裸指针契约。
- `load()` 改为 `attach(graph); return applyStep(StepUntilSuspendOrEnd(mSession));`，`applyStep` 一行保持原样，`load` 对外的可观察行为不变。
- `source/vnview.h`：新增公开访问器 `presentation::Stage &stage() { return mStage; }`，供后续 `main` 在回溯后调用 `attach` + `onAfterRestore`。
- 未改 `handle`、`onAfterRestore`、任何核心 API、CMake / test_main 接线。C++11、`-fno-exceptions -fno-rtti`（MSVC `/EHs-c- /GR-`）约束不变，`source/presentation/` 未新增任何 include。

## 测试与结果

新增 2 个用例（均在 `tests/test_stage.cpp`，由 `test_main.cpp` 既有 include 纳入，无新 target）：

- `stage_attach_does_not_advance_or_play`：`MakeChoiceChain` 单节点图带 immediate SE 与 play BGM，注入记录回调后调用 `attach(graph)`；断言 `session().graph == &graph`、history 为空、挂起类型为 None，SE/BGM 记录为空，`kind() == StepResult::Kind::Error`（默认未推进结果）。
- `stage_attach_then_restore_is_silent`：三节点 choice 链（S_01 bg_A/bgm_A/se_1 → S_02 bg_B/bgm_B/se_2 → S_03 stop）。**不经过 `load`**：`attach` 后直接对 `stage.session()` 调用 `StepUntilSuspendOrEnd` / `SubmitPlayerChoice` 驱动核心并记录检查点，再 `RewindToStep(..., 1, step)` 与 `onAfterRestore(step)`；断言快照按历史重演到 `bg_B` / `bgm_B`、node_id 为 S_02、content 正确，且 SE/BGM 回调全程零调用，恢复后再触发 cue 也保持静默。

| 阶段 | 命令 | 结果 |
| --- | --- | --- |
| 基线（改动前） | `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe` | 172 个测试，0 失败，0 断言失败 |
| RED | `cmake --build tests/build -j 4`（注入 MSVC 环境） | 编译失败：`C2039: "attach": 不是 "presentation::Stage" 的成员`（`test_stage.cpp(733)`、`(762)`）；`BUILD_EXIT=2` |
| GREEN | `cmake --build tests/build -j 4; ./tests/build/core_tests.exe`（PowerShell 中等价顺序执行） | `BUILD_EXIT=0`、`TEST_EXIT=0`；174 个测试，0 失败，0 断言失败；2 个新用例均 PASS |
| 平台头检查 | `grep -rn "SDL\|switch.h\|libnx\|assets.h" source/presentation/` | 仅命中 2 行既有注释（见 Concerns 1），无任何平台头 `#include` |

GREEN 输出节选：
```
[PASS] stage_attach_does_not_advance_or_play
[PASS] stage_attach_then_restore_is_silent
174 个测试，0 个失败，0 处断言失败
```

## TDD 证据

### RED

命令（与 task-2 相同，先 dot-source 临时环境脚本注入 MSVC + SDK）：
```
. 'C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1'; cmake --build tests/build -j 4
```
输出摘要：
```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
FAILED: [code=2] CMakeFiles/core_tests.dir\test_main.cpp.obj
F:\ai\game_dev\tests\test_stage.cpp(733): error C2039: "attach": 不是 "presentation::Stage" 的成员
F:\ai\game_dev\tests\test_stage.cpp(762): error C2039: "attach": 不是 "presentation::Stage" 的成员
ninja: build stopped: subcommand failed.
BUILD_EXIT=2
```
为什么预期失败：测试已写入但 `Stage` 尚无 `attach` 成员，两个测试各有一处调用点，编译期必然报 C2039；这证明测试确实在驱动待实现的行为。

### GREEN

命令（PowerShell 5.1 无 `&&`，按 `$LASTEXITCODE` 顺序执行，语义等价）：
```
. 'C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1'; cmake --build tests/build -j 4; if ($LASTEXITCODE -eq 0) { ./tests/build/core_tests.exe }
```
输出摘要：`test_main.cpp` 编译链接成功；2 个新用例 PASS；`174 个测试，0 个失败，0 处断言失败`；`BUILD_EXIT=0`、`TEST_EXIT=0`。既有 172 用例全部保持绿色。

## 变更文件

- `source/presentation/stage.h`（+7/-1）
- `source/vnview.h`（+3）
- `tests/test_stage.cpp`（+84）

提交：`2c3f825 feat: add non-advancing Stage attach for silent restore`（3 files changed, 93 insertions(+), 1 deletion(-)），仅含上述 3 个文件。

## 自审结论

- 完整性：`attach` 覆盖 brief 列出的全部初始化项（graph 指针、会话默认值、演出/分页/选项/错误状态），`load` 复用且不改 `applyStep` 一行；`VnView::stage()` 已加；两个新用例逐条对应 brief 的断言要求。
- 质量/纪律：`attach` 是 `load` 初始化块的机械抽取，零行为漂移；未改 `handle` / `onAfterRestore` / 核心 API；无新 include、无异常、无 RTTI、无新依赖；裸指针生命周期契约由接口注释重申。
- 测试卫生：恢复用例全程直接驱动 `stage.session()`，不借助 `load`，因此能真正证明 `attach` 独立可用；用 bg_A→bg_B 与 bgm_A→bgm_B 区分「沿历史重演」与「只看入口/当前节点」；SE/BGM 记录回调在 attach、核心推进、恢复、后续 cue 四个时点均断言为空；用例间无共享状态。
- 边界一致性：`attach` 在全新 Stage 上留下默认 `StepResult`（Error），不制造伪成功态；`load` 依旧在 attach 后同步推进，错误态语义不变。

## Concerns

1. brief Step 4 要求 grep「无结果」，但该命令实际命中 2 行**改动前就存在**的注释：`source/presentation/cue.h:3` 与 `source/presentation/stage.h:3`，内容均为「不依赖 SDL / libnx」的声明。它们以否定语气出现、不是 include，零平台头依赖的实质约束成立；为避免超出 brief 指定的 3 个文件范围，未改动这两行注释。
2. brief Step 4 写「总计 171 个用例」，但上下文写「172 个既有测试」；实测基线 172 + 新增 2 = 174 全绿，判断为 brief 总数笔误（与 task-2 报告中 155 vs 157 同类）。
3. `attach` 刻意不重置 `mStep`（原 `load` 也不重置），以严格保持 `load` 语义与「机械抽取」约束。若对已 `load` 过的 Stage 再次 `attach` 且尚未调用 `onAfterRestore`，`kind()` 会短暂保留旧 step；后续 main 的预期流程是 `attach` → 核心回溯 → `onAfterRestore`，该窗口内不会据此做决策。
4. 构建仍出现既有 C4530 警告（MSVC STL 在 `/EHs-c-` 下实例化 `std::ostream::write`，源于 `test_file_save_backend.cpp`），以及环境脚本触发的 `reg.exe` 安全策略拦截提示；两者均为环境固有且不影响构建/测试结果。
