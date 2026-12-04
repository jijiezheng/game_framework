# Task 1 报告：演出快照结构与持续状态累积

- 分支：`m3-presentation-loop`
- BASE：`cea6114`
- 提交：`7bc7ba3 feat: add accumulated presentation snapshot to Stage`

## 一、实现内容

在平台无关的 `Stage` 内新增跨节点累积的"演出快照"，承载持续状态（背景 / CG / 角色 / BGM）与当前节点一次性事件（titleCard / video / voice / 屏幕特效）。Task 2 可直接复用 `StagePresentation` 与 `presentation()`，并依赖 `accumulateSnapshot` 的语义实现 `onAfterRestore` 重演。

### 文件清单

| 文件 | 改动 |
| --- | --- |
| `source/presentation/stage.h` | 新增 `StagePresentation`（字段逐字照 brief）、`Stage::presentation()`、private `accumulateSnapshot(const ContentView&)`、成员 `mPresentation`；构造函数初始化 `mPresentation()`；`load()` 里重置 `mPresentation = StagePresentation()`；`applyStep()` 在 `parseContent` 成功后、`mCues.configure` 前调用 `accumulateSnapshot(mContent)`。未改 cue 触发与回调行为，未改构造签名。 |
| `tests/test_stage.cpp` | 匿名 namespace 内新增 `MakeChoiceChain` helper（S_01→S_02→…→S_END，choice 边 e_1..e_N，label 递增，fallback=S_END，terminal ending_id=END_CHAIN，helper 内 `CHECK(LoadGraph(... ) == Status::Ok)`）；追加 5 个用例：`stage_snapshot_background_sticky_and_switch`、`stage_snapshot_cg_and_characters_merge`、`stage_snapshot_bgm_policy_play_continue_stop`、`stage_snapshot_unknown_policy_is_noop`、`stage_snapshot_one_shot_events_reset_per_node`。 |

### 累积规则落地（逐字段，与 brief 一致）

- `scene.background.present` → 更新 `background_asset_id`（含空串清屏）；`transition` 不写入快照。
- `scene.cg_present` → 更新 `cg_asset_id`。
- `scene.characters` 非空 → 按 `slot` 覆盖同槽全字段、新槽追加末尾并保持既有顺序；空列表不清空。
- `audio.bgm.present` 且 `policy=="play"` → `bgm_active=true` 并更新 asset/fade/loop；`policy=="stop"` → `bgm_active=false`（其余字段保持）；`continue` / 未知 / 未声明 → 全部保持。
- 一次性字段：每次调用先 `title_card = TitleCardSpec()`、`video = VideoSpec()`、`voice = VoiceSpec()`、`screen_effects.clear()`，再按 `content.media` / `content.audio.voice` / `content.scene.screen_effects` 的 present（非空）状态填充。
- `node_id` 始终写当前 `mStep.node_id`。

## 二、TDD 证据

### Step 2 — RED（编译失败）

命令（每个 shell 显式导出环境变量）：

```
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

原始输出片段：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
FAILED: [code=2] CMakeFiles/core_tests.dir/test_main.cpp.obj
F:\ai\game_dev\tests\test_stage.cpp(378): error C2882: "presentation": 在表达式中禁止使用命名空间标识符
F:\ai\game_dev\tests\test_stage.cpp(383): error C2882: "presentation": 在表达式中禁止使用命名空间标识符
F:\ai\game_dev\tests\test_stage.cpp(388): error C2882: "presentation": 在表达式中禁止使用命名空间标识符
...
F:\ai\game_dev\tests\test_stage.cpp(491): error C2882: "presentation": 在表达式中禁止使用命名空间标识符
ninja: build stopped: subcommand failed.
```

（编译器把 `stage.presentation()` 中的 `presentation` 解析为 `presentation` 命名空间，因 `Stage::presentation()` 尚不存在；共 34 处该错误，全部位于新增用例的 `stage.presentation()` 行。）

### Step 4 — GREEN（145 通过 / 0 失败）

同一命令，原始输出片段（新增用例部分与汇总行）：

```
[PASS] stage_snapshot_background_sticky_and_switch
[PASS] stage_snapshot_bgm_policy_play_continue_stop
[PASS] stage_snapshot_cg_and_characters_merge
[PASS] stage_snapshot_one_shot_events_reset_per_node
[PASS] stage_snapshot_unknown_policy_is_noop
145 个测试，0 个失败，0 处断言失败
```

（基线 140 + 新增 5 = 145；链接成功，退出码 0。）

## 三、自审（读自己的 diff）

审过的 diff：`git diff -- source/presentation/stage.h tests/test_stage.cpp`（261 行新增，无删除）。

1. **完整性**：`StagePresentation` 12 个字段与默认构造初始化列表逐字匹配 brief；`presentation()` 为 `const StagePresentation &` 公开访问器；`load` 重置、`applyStep` 在 `parseContent` 成功后 `mCues.configure` 前调用累积；构造函数 initializer 顺序与成员声明顺序一致（`mPresentation` 紧跟 `mContent`），无 `-Wreorder` 风险。
2. **语义正确性**：持续字段"声明即更新、未声明即保持"；角色同槽覆盖、新槽追加、顺序稳定、空列表不清空；BGM `stop` 只关 `active` 不动 asset/fade/loop，`continue` 与未知值全保持；一次性字段先重置后填充；`node_id` 每步写入当前节点。
3. **不过度构建**：未改 cue 触发与回调行为，未改 `Stage` 构造签名，未拆出额外 helper/抽象，未引入计划外字段；实现仅在 `stage.h` 内完成。
4. **测试真的验证行为**：5 个用例分别覆盖背景 sticky/切换、CG 持续 + 角色合并顺序与字段、BGM 三态策略、未知策略 noop 且无错误、一次性事件逐节点清空；所有断言读取的是 `stage.presentation()` 的真实快照值，并通过 `nodeId()` 确认已推进到目标节点，非空依赖。5 个 `Stage` 均按 brief 用 `Stage(StageLayout{100,14,5}, FixedMeasure, nullptr, RecordPlay, &plays)` 构造。
5. **自审发现**：无问题。未发现需要修改或返工之处。

## 四、问题

无。未遇到架构决策困难，未需要 `BLOCKED` / `NEEDS_CONTEXT`。

## 五、交付状态

- 状态：DONE
- 测试：145 个测试，0 个失败，0 处断言失败
- 提交：`7bc7ba3 feat: add accumulated presentation snapshot to Stage`
