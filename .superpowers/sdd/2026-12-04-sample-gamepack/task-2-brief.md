### Task 2: 样例剧本与完整流程冒烟测试

**Files:**
- Create: `examples/sample_gamepack/script/story.graph.json`
- Modify: `tests/test_sample_pack.cpp`

**Interfaces:**
- Consumes: `LoadGraphFromPack(pack, provider, graph, error)`、`ValidateGraph(graph)`、`Session`、`StepUntilSuspendOrEnd` / `SubmitAdvance` / `SubmitPlayerChoice`、`presentation::parseContent`。
- Produces: 固定节点 `SMP_01`（presentation，入口）、`SMP_CHOICE`（presentation）、`SMP_ROUTER`（router，带 `fallback_target_id`）、`SMP_02`（presentation）、`SMP_END`（terminal，`ending_id="END_SAMPLE"`）；固定边 `e_sample_1`（auto）、`e_sample_take`（choice，priority 2）、`e_sample_lock`（choice，priority 1）、`e_sample_hidden`（choice，`visibility_guard` 为假）、`e_sample_route`（auto，带 guard）、`e_sample_2`（auto）。

- [ ] **Step 1: 写失败测试**

在 `tests/test_sample_pack.cpp` 追加三个用例；断言值如下：

```cpp
TEST(sample_pack_graph_validates_clean) {
    // LoadGamePack + LoadGraphFromPack 成功后：
    const ValidationReport report = ValidateGraph(graph);
    CHECK(!report.HasError());
    CHECK(report.issues.empty());
}

TEST(sample_pack_flow_covers_choice_guard_and_ending) {
    // 初始 step：Kind::NeedAdvance、node_id=="SMP_01"
    // parseContent(step.content_raw) 断言：
    //   valid；dialogue.text=="SAMPLE line one"；
    //   scene.background.asset_id=="bg_sample"；audio.bgm.asset_id=="bgm_sample"；
    //   audio.se_list.size()==1；se_list[0].asset_id=="se_click"；
    //   se_list[0].mode==SeTriggerMode::AtChar；se_list[0].char_index==3
    //   media.title_card.present；interaction.choice_style=="list"；system_flags.save_enabled
    // SubmitAdvance -> NeedChoice，node_id=="SMP_CHOICE"，choices.size()==2
    //   choices[0].edge_id=="e_sample_take"，selectable
    //   choices[1].edge_id=="e_sample_lock"，!selectable，locked_hint=="LOCKED"
    // SubmitPlayerChoice("e_sample_lock") -> Kind::Error，且再次 StepUntilSuspendOrEnd 仍 NeedChoice
    // SubmitPlayerChoice("e_sample_take") -> NeedAdvance，node_id=="SMP_02"
    //   session.state.flags["took_path"]==true；collections["items"].count("sample_item")==1
    // SubmitAdvance -> Ended，ending_id=="END_SAMPLE"
}
```

第三个用例 `sample_pack_hidden_choice_not_presented` 复用同步流程，断言 `e_sample_hidden` 不在 `choices` 中（`choices.size()==2`）。实现时把测试写成实际 `CHECK` 语句，不要留下注释式断言。

- [ ] **Step 2: 确认 RED**

Run: host 测试命令。Expected: 三个新用例 `[FAIL]`（缺剧本文件）。

- [ ] **Step 3: 实现样例图**

创建 `examples/sample_gamepack/script/story.graph.json`，`version="3.1"`、`entry_node_id="SMP_01"`、`global_fallback_target_id="SMP_END"`。结构与关键字段：

| 节点 | kind | content | fallback_target_id |
| --- | --- | --- | --- |
| `SMP_01` | presentation | 六模块齐全的样例 content（见下） | `SMP_END` |
| `SMP_CHOICE` | presentation | `dialogue.text="SAMPLE choose"` | `SMP_END` |
| `SMP_ROUTER` | router | 无 content | `SMP_END` |
| `SMP_02` | presentation | `dialogue.text="SAMPLE final line"` | `SMP_END` |
| `SMP_END` | terminal | 无 content，`ending_id="END_SAMPLE"` | — |

`SMP_01.content` 用 v3.1 字段名：`dialogue.speaker="SAMPLE"`、`dialogue.text="SAMPLE line one"`、`scene.background.assetId="bg_sample"`（含 `transition`）、`audio.bgm.assetId="bgm_sample"`（含 `policy`/`fadeMs`/`loop`）、`audio.seList[0].assetId="se_click"` 且 `trigger.mode="at_char"` / `charIndex=3` / `onSkipPolicy="play_all"`、`media.titleCard`、`interaction.choiceStyle="list"`、`systemFlags.saveEnabled=true`。不写任何旧式字段。

`declarations` 写 `flags:["took_path"]`、`vars:{"affinity":0}`、`collections:["items"]`。边字段：

- `e_sample_1`: auto `SMP_01 → SMP_CHOICE`。
- `e_sample_take`: choice `SMP_CHOICE → SMP_ROUTER`，`label="Take the path"`、`priority=2`、`locked_hint="OPEN"`，`guard` 用 `flag took_path == false`（缺省值 false），`effects` 为 `set_flag took_path=true` 与 `add_item items="sample_item"`。`locked_hint` 必填：校验器对任何非字面真 guard 的选项都要求锁定提示，即使它当前可选。
- `e_sample_lock`: choice `SMP_CHOICE → SMP_END`，`label="Locked path"`、`priority=1`、`locked_hint="LOCKED"`，`guard` 用 `var affinity >= 5`。
- `e_sample_hidden`: choice `SMP_CHOICE → SMP_END`，`label="Hidden path"`，`visibility_guard` 用 `flag took_path == true`（初始为假）。
- `e_sample_route`: auto `SMP_ROUTER → SMP_02`，`guard` 用 `flag took_path == true`。
- `e_sample_2`: auto `SMP_02 → SMP_END`。

guard 写法沿用仓库既有格式，例如：

```json
{"id":"g_take","kind":"cmp","left":{"ns":"flag","key":"took_path","default_value":false},"op":"eq","right":{"is_ref":false,"value":false}}
```

effect 写法：`{"op":"set_flag","key":"took_path","value":true}`、`{"op":"add_item","key":"items","value":"sample_item"}`。比较符只用 `eq` / `ge`。

- [ ] **Step 4: 确认 GREEN**

Run: host 测试命令。Expected: 三个新用例 `[PASS]`；`sample_pack_graph_validates_clean` 的 `issues.empty()` 成立（不能有 `LOCKED_WITHOUT_HINT`、`ROUTER_WITHOUT_FALLBACK`、`MULTIPLE_UNCONDITIONAL_AUTO` 等告警）。

- [ ] **Step 5: 提交**

```bash
git add examples/sample_gamepack/script/story.graph.json tests/test_sample_pack.cpp
git commit -m "feat: add sample story graph and end-to-end smoke tests"
```

---

