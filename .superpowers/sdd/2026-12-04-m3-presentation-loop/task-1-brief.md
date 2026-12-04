### Task 1: 演出快照结构与持续状态累积

**Files:**
- Modify: `source/presentation/stage.h`（新增 `StagePresentation`、`Stage::presentation()`、private 累积逻辑）
- Test: `tests/test_stage.cpp`（追加 5 个用例 + 一个多节点 helper）

**Interfaces:**
- Consumes: `presentation::ContentView` / `SceneView` / `BgmSpec` / `VoiceSpec` / `TitleCardSpec` / `VideoSpec` / `ScreenEffectSpec` / `CharacterSpec`（`content.h`，均已存在）；`Stage::applyStep` 现有解析路径。
- Produces:
  - `struct StagePresentation`（`stage.h`，字段逐字如下）：
    ```cpp
    struct StagePresentation {
        std::string background_asset_id;   // 空 = 无背景
        std::string cg_asset_id;           // 空 = 无 CG
        std::vector<CharacterSpec> characters;
        bool bgm_active;                   // 默认 false
        std::string bgm_asset_id;
        int bgm_fade_ms;                   // 默认 0
        bool bgm_loop;                     // 默认 true
        TitleCardSpec title_card;          // 当前节点一次性
        VideoSpec video;                   // 当前节点一次性
        VoiceSpec voice;                   // 当前节点一次性
        std::vector<ScreenEffectSpec> screen_effects; // 当前节点一次性
        std::string node_id;
        StagePresentation()
            : bgm_active(false), bgm_fade_ms(0), bgm_loop(true) {}
    };
    ```
  - `const StagePresentation &presentation() const`（`Stage` 公开访问器）。
  - 内部累积规则（Task 2/3 依赖其行为，不依赖其函数名）：持续字段"声明即更新、未声明即保持"；一次性字段每个新节点先清空再按本节点 content 填充；角色按 `slot` 覆盖/追加且保持既有顺序。

- [ ] **Step 1: 追加测试 helper 与 5 个失败用例**

在 `tests/test_stage.cpp` 匿名 namespace 内追加：
```cpp
// 构造链式图 S_01 -> S_02 -> ... -> S_END；每条边 mode=choice，
// 使每个 presentation 节点挂起 NeedChoice，可用 handle(Advance) 逐个推进。
// contents[i] 是第 i 个 presentation 节点的 content JSON 对象文本。
Graph MakeChoiceChain(const std::vector<std::string> &contents);
```
helper 图规则：`entry_node_id=S_01`；节点 id 依次 `S_01`、`S_02`…；末节点 `S_END`（kind=terminal, ending_id=`END_CHAIN`）；每个 presentation 节点 `fallback_target_id=S_END`；边 `e_1..e_N` 为 choice 边，label 递增；`LoadGraph(doc.dump(), graph)` 必须返回 `Status::Ok`（helper 内 `CHECK`）。

追加 5 个用例（断言列全）：
- `stage_snapshot_background_sticky_and_switch`：`contents = [{scene:{background:{assetId:"bg_A"}},dialogue:{text:"a"}}, {dialogue:{text:"b"}}, {scene:{background:{assetId:"bg_B"}},dialogue:{text:"c"}}]`。load 后断言 `presentation().background_asset_id=="bg_A"`；两次 `handle(StageInput::Advance)` 后依次断言 `"bg_A"`（sticky）、`"bg_B"`（切换）。
- `stage_snapshot_cg_and_characters_merge`：节点 1 `scene.cg.assetId="cg_A"` + `characters=[{slot:"A",actorId:"x"}]`；节点 2 `characters=[{slot:"B",actorId:"y"}]`，无 cg。推进到节点 2 后断言 `cg_asset_id=="cg_A"`、`characters.size()==2`、`characters[0].slot=="A"`、`characters[1].slot=="B"`。
- `stage_snapshot_bgm_policy_play_continue_stop`：节点 1 bgm `policy="play",assetId="bgm_A",fadeMs=500,loop=true`；节点 2 `policy="continue"`（可不带 assetId）；节点 3 `policy="stop"`。断言依次为 `bgm_active==true && bgm_asset_id=="bgm_A" && bgm_fade_ms==500 && bgm_loop==true` → 节点 2 全部保持 → 节点 3 `bgm_active==false`。
- `stage_snapshot_unknown_policy_is_noop`：第一节点 bgm `policy="play",assetId="bgm_A"`，第二节点 `policy="mystery",assetId="bgm_B"`。推进后断言 `bgm_active==true && bgm_asset_id=="bgm_A"`（未知值保持），且 `stage.error().empty()`。
- `stage_snapshot_one_shot_events_reset_per_node`：节点 1 带 `media.titleCard={text:"T1",durationMs:800}` 与 `audio.voice={assetId:"v1",actorId:"a1"}`；节点 2 无这两块。断言节点 1 `title_card.present && title_card.text=="T1" && voice.present && voice.asset_id=="v1"`；推进后断言 `!title_card.present && !voice.present`。

所有用例的 `Stage` 用现有 5 参数构造 `Stage(StageLayout{100,14,5}, FixedMeasure, nullptr, RecordPlay, &plays)`（本任务不改构造签名）。

- [ ] **Step 2: 运行测试确认 RED**

Run: host 命令（见 Global Constraints）
Expected: 编译失败——`StagePresentation` / `presentation()` 未定义。

- [ ] **Step 3: 在 `stage.h` 实现快照与累积**

新增 `StagePresentation`（字段逐字照 Interfaces）、`Stage::presentation()`；在 `Stage` 内新增成员 `StagePresentation mPresentation` 与 private 方法 `void accumulateSnapshot(const ContentView &content)`。

`accumulateSnapshot` 规则（按字段）：
- `content.scene.background.present` → 更新 `background_asset_id`（含空串清屏）；`transition` 不写入快照。
- `content.scene.cg_present` → 更新 `cg_asset_id`。
- `content.scene.characters` 非空 → 按 `slot` 覆盖同槽字段、新槽追加到末尾；空列表不清空。
- `content.audio.bgm.present` 且 `policy=="play"` → active=true 并更新 asset/fade/loop；`policy=="stop"` → active=false；其他值（含 `"continue"`、未知、未声明）保持。
- 一次性字段：每次调用先把 `title_card` / `video` / `voice` 置为默认构造、`screen_effects.clear()`，再按 `content.media` / `content.audio.voice` / `content.scene.screen_effects` 的 present 状态填充。
- `node_id` 始终写当前 `mStep.node_id`。

`load` 里重置 `mPresentation = StagePresentation()`；`applyStep` 在 `parseContent` 成功后调用 `accumulateSnapshot(mContent)`（位置：`mCues.configure` 之前均可）。**本任务不改 cue 触发与回调行为**。

- [ ] **Step 4: 运行测试确认 GREEN**

Run: host 命令
Expected: 145 个用例、0 失败（140 + 5）。

- [ ] **Step 5: 提交**

```bash
git add source/presentation/stage.h tests/test_stage.cpp
git commit -m "feat: add accumulated presentation snapshot to Stage"
```

---

