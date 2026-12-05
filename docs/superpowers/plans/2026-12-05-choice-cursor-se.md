# 选项焦点移动音效（光标音）Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 为方向键切换菜单选项补一个可配置的焦点移动音效：作者写 `interaction.cursorSe`，焦点实际变化时经既有 `PlaySeFn` 播放一次，恢复路径静默，缺省包行为不变。

**Architecture:** 在 `InteractionView` 新增 `CursorSeSpec`（平台无关解析），`Stage::handle` 的 ChoiceUp/ChoiceDown 分支在索引实际变化时直接调用注入的 `PlaySeFn`（不经过 cue 调度器），避免 `triggered` 标记与快进补播吞掉焦点音。`tests/test_cursor_se.cpp` 由 `test_main.cpp` 直接 include 以复用 helper。core 不动，`content` 原样透传。

**Tech Stack:** C++11，`-fno-exceptions -fno-rtti`，MSVC host 测试 + devkitPro Switch 构建，JSON 经 `json.hpp`。

**Spec:** `docs/superpowers/specs/2026-12-05-choice-cursor-se-design.md`

## Global Constraints

- C++11；`-fno-exceptions -fno-rtti`；错误用 bool + 输出参数，不用异常、不用 RTTI。
- **不改 `source/core/`**：`cursorSe` / `cursor_se` / 焦点音字面不得出现在 core；`format_version` 保持 `1`。
- `source/presentation/`、`source/shell/` 零平台头；播放经注入的 `PlaySeFn`，不直接调 SDL / libnx。
- **不改 `tests/CMakeLists.txt`**：新增测试文件 `tests/test_cursor_se.cpp` 由 `tests/test_main.cpp` 直接 `#include`，**唯一接线点**放在 `#include "test_line_cursor_restore.cpp"` 之后（该文件定义 `SaveAtCursorOne` / `LoadThenRestore` / `RewindAtCursorOne` helper，T3 复用）。T1 一次性加在最终位置，后续任务不得再改 `test_main.cpp`。
- 既有包行为不变：未声明 `cursorSe` / `assetId` 为空时，所有选项操作零播放回调。
- 鼠标悬停不在范围：本轮只实现方向键焦点移动音，文档须诚实声明框架无鼠标输入。
- 测试可独立运行：host 测试构造 Stage 时注入 `RecordPlay` 回调（复用 `test_stage.cpp` 的 `PlayRecord`）。

## Review Focus

以下失败模式不在常规行为覆盖内，但按规范不应破坏程序；对应测试已挂到拥有该代码的任务上：

1. 缺失 / 非对象 `interaction`：`parseInteraction` 直接返回默认视图，写裸 `{"cursorSe":...}` 不生效 → T1 `cursor_se_requires_interaction_object` + T4 文档完整示例。
2. `volume` 越界或非数字：cursorSe 解析期钳到 `[0,1]`，与后端 `switch_backend.cpp:81` 一致 → T1 `cursor_se_volume_clamped` + T2 `cursor_se_callback_params`。
3. 锁定项焦点：`selectable=false` 项可作为焦点并播放光标音，但按 Advance 不提交 core、不额外播放 → T2 `cursor_se_locked_item_focus_but_no_submit`。
4. 恢复静默：`onAfterRestore` 不触发光标音，恢复后首次方向键才播 → T3 `cursor_se_restore_silent_then_input`。
5. 不干扰既有 SE：节点级 `immediate` SE 仍按进入节点时触发，不被光标音影响；光标音不进入 cue 调度器（以「焦点移动不会重新触发节点级 SE」的行为断言验证，`triggeredCount()` 是 `TypewriterCueDispatcher` 私有细节、Stage 不暴露） → T2 `cursor_se_does_not_interfere_with_node_cue`。
5a. `volume` 参数经 `RecordCursorPlay` 验证（T1 的解析钳制 + T2 的回调参数） → T2 `cursor_se_fires_on_focus_change` / `cursor_se_callback_params`（后者即前者中的 `played.volumes[0] == 0.7` 断言，不单独建用例）。
6. 缺省 / 空 assetId 的 Stage 级零播放 → T2 `cursor_se_absent_no_play` / `cursor_se_empty_asset_no_play`。
7. 连续按键：每次焦点变化各播放一次，不做额外去重（去重交后端）→ T2 `cursor_se_repeat_moves_each_fire`。
8. 字段误写位置（`audio` / `menuMap` 根）不生效；鼠标悬停不在本轮范围，文档明确声明 → T4 文档审查。

---

### Task 1: 解析与视图结构

**Files:**
- Modify: `source/presentation/content.h`
- Test: `tests/test_cursor_se.cpp`（新建；本任务一次性接线到 `test_main.cpp` 的最终位置，后续任务只读）

**Interfaces:**
- Produces: `struct CursorSeSpec { std::string asset_id; double volume; bool present; }`（默认 `volume=1.0`, `present=false`）
- Produces: `InteractionView::cursor_se`（`CursorSeSpec` 类型）
- Consumes: `detail::str(*cursor_se, "assetId")`、`detail::number(*cursor_se, "volume", 1.0)`（先 `member(*interaction, "cursorSe")` 取到 cursorSe 对象再读其字段）；沿用 `parseInteraction` 既有容错风格，非法值静默降级

- [ ] **Step 1: 写失败测试并一次性接线**

新建 `tests/test_cursor_se.cpp`（文件头注释说明由 `test_main.cpp` include、复用 `test_stage.cpp` 与 `test_line_cursor_restore.cpp` 的 helper）；**同时**在 `tests/test_main.cpp` 的 `#include "test_line_cursor_restore.cpp"` 之后加入 `#include "test_cursor_se.cpp"`。这是该文件的唯一接线改动，后续任务不得再改 `test_main.cpp`。

```cpp
#include "test_harness.h"
#include <string>
#include "presentation/content.h"
using presentation::ContentView;
using presentation::parseContent;

TEST(cursor_se_absent_keeps_default) {
    ContentView v = parseContent(R"({"interaction":{"choiceStyle":"list"}})");
    CHECK(v.interaction.present);
    CHECK(!v.interaction.cursor_se.present);
    CHECK(v.interaction.cursor_se.asset_id.empty());
    CHECK(v.interaction.cursor_se.volume == 1.0);
}

TEST(cursor_se_parsed_full) {
    ContentView v = parseContent(R"({"interaction":{"choiceStyle":"map","cursorSe":{"assetId":"se_cur","volume":0.6}}})");
    CHECK(v.interaction.cursor_se.present);
    CHECK(v.interaction.cursor_se.asset_id == "se_cur");
    CHECK(v.interaction.cursor_se.volume == 0.6);
}

TEST(cursor_se_requires_interaction_object) {
    ContentView v = parseContent(R"({"cursorSe":{"assetId":"se_cur"}})");
    CHECK(!v.interaction.present);
    CHECK(!v.interaction.cursor_se.present);
}

TEST(cursor_se_non_object_absent) {
    ContentView v = parseContent(R"({"interaction":{"cursorSe":"se_cur"}})");
    CHECK(v.interaction.present);
    CHECK(!v.interaction.cursor_se.present);
}

TEST(cursor_se_empty_asset_id_means_no_play) {
    ContentView v = parseContent(R"({"interaction":{"cursorSe":{"assetId":""}}})");
    CHECK(v.interaction.cursor_se.present);
    CHECK(v.interaction.cursor_se.asset_id.empty());
}

TEST(cursor_se_volume_clamped) {
    ContentView low = parseContent(R"({"interaction":{"cursorSe":{"assetId":"s","volume":-3}}})");
    CHECK(low.interaction.cursor_se.volume == 0.0);
    ContentView high = parseContent(R"({"interaction":{"cursorSe":{"assetId":"s","volume":9}}})");
    CHECK(high.interaction.cursor_se.volume == 1.0);
    ContentView bad = parseContent(R"({"interaction":{"cursorSe":{"assetId":"s","volume":"x"}}})");
    CHECK(bad.interaction.cursor_se.volume == 1.0);
}
```

- [ ] **Step 2: 运行失败测试**

设置 MSVC 环境变量后 `cmake --build tests/build -j 4`，运行 `./tests/build/core_tests.exe` 并**单独检查 EXIT**（不要用会掩盖退出码的管道），确认全部 `cursor_se_*` 用例 FAIL（编译失败亦可，说明符号缺失）。

MSVC 环境变量（每次 bash 会话需导出）：

```bash
VC="H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207"
SDK="C:/Program Files (x86)/Windows Kits/10"; SDKV="10.0.26100.0"
export INCLUDE="$VC/include;$SDK/Include/$SDKV/ucrt;$SDK/Include/$SDKV/shared;$SDK/Include/$SDKV/um;$SDK/Include/$SDKV/winrt"
export LIB="$VC/lib/x64;$SDK/Lib/$SDKV/ucrt/x64;$SDK/Lib/$SDKV/um/x64"
export MSYS_NO_PATHCONV=1
```

- [ ] **Step 3: 实现解析**

在 `content.h` 的 `InteractionView` 前定义 `CursorSeSpec`（字段如上）。在 `InteractionView` 中增 `CursorSeSpec cursor_se;`。在 `parseInteraction`（约 477 行）读 `cursorSe`：仅当 member 存在且为 object 时置 `present=true`，读 `assetId`（`detail::str`）、`volume`（`detail::number` 后钳到 `[0,1]`）。非法值静默降级，不报错。

- [ ] **Step 4: 运行测试转绿**

重建并运行，确认 6 个 `cursor_se_*` 解析用例全 PASS。

- [ ] **Step 5: 审查**

派独立审查子代理核对本任务 diff，重点：字段形状与 spec 一致、`parseInteraction` 无 interaction 时行为不变、volume 钳制正确、无异常/RTTI、core 未改。Critical/Important 必须修复并复审查异。

---

### Task 2: Stage 焦点移动播放

**Files:**
- Modify: `source/presentation/stage.h`
- Test: `tests/test_cursor_se.cpp`（追加）

**Interfaces:**
- Consumes: `InteractionView::cursor_se`、`PlaySeFn mPlay`、`mPlayContext`
- Produces: 无新对外接口；`handle(ChoiceUp/ChoiceDown)` 行为扩展

- [ ] **Step 0: 先建本任务专用 helper（关键）**

`MakeChoiceChain`（`test_stage.cpp:62`）每个节点**只有 1 条 choice 边**（n=1），无法满足焦点移动测试。必须在 `tests/test_cursor_se.cpp` 自建下列 helper（放在匿名 namespace，复用 `test_harness.h` 的 `LoadGraph` / `CHECK` 与 `nlohmann::json`）：

```cpp
// 含 n 条 choice 边的单节点 NeedChoice 图；guards[i] 非空表示第 i 项被锁。
Graph MakeChoiceFanout(const std::string &content_json, int n,
                       const std::vector<std::string> &guards);
// 记录 asset_id + volume 的回调（PlayRecord 只记 id，无法验参数）
struct CursorPlayRecord { std::vector<std::string> ids; std::vector<double> volumes; };
void RecordCursorPlay(const std::string &id, double volume, void *ctx);
```

`MakeChoiceFanout` 结构参照 `MakeChoiceChain`：entry `S_01`（presentation，content 为传入 JSON），`S_END`（terminal），`n` 条 `mode:"choice"` 边从 `S_01` 到 `S_END`，`label` 用 `"0".."n-1"`。

**guard 必须是 JSON 对象，不能是字符串**（`graph.cpp:307-313`：`ParseGuard` 中 `!value->is_object()` 返回 `InvalidGraph`）。用恒假比较对象构造锁定项（参照 `tests/test_validator.cpp:121-128` 的格式）：

```cpp
nlohmann::json g = nlohmann::json::object();
g["id"] = "g_lock_" + std::to_string(i);
g["kind"] = "cmp";
g["left"] = {{"ns", "flag"}, {"key", "never_set"}};
g["op"] = "eq";
g["right"] = {{"value", true}};
edge["guard"] = g;
```

「未设置的 flag」求值为假，故该边 `selectable=false`。不依赖 `test_stage.cpp` 有 guard 示例（它没有）；不依赖 `declarations` 中的变量存在。

- [ ] **Step 1: 写失败测试**

追加到 `tests/test_cursor_se.cpp`，覆盖：

```cpp
TEST(cursor_se_fires_on_focus_change) {
    Graph graph = MakeChoiceFanout(
        "{\"dialogue\":{\"text\":\"a\"},\"interaction\":{\"cursorSe\":{\"assetId\":\"se_cur\",\"volume\":0.7}}}", 3, {});
    CursorPlayRecord played;
    Stage stage(StageLayout{30, 3, 1}, FixedMeasure, nullptr, RecordCursorPlay, &played);
    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(stage.choiceIndex() == 0);
    CHECK(played.ids.empty());

    CHECK(stage.handle(StageInput::ChoiceDown));
    CHECK(stage.choiceIndex() == 1);
    CHECK(played.ids.size() == 1);
    CHECK(played.ids[0] == "se_cur");
    CHECK(played.volumes[0] == 0.7);   // 验参数：PlayRecord 做不到，必须用 RecordCursorPlay
}
```

再补：回绕（`ChoiceUp` 从 0 到 n-1，从末项 `ChoiceDown` 到 0）、单选项零播放（`MakeChoiceFanout(..., 1, {})`）、空 choices 零播放（`MakeChoiceFanout(..., 0, {})`：无 choice 边时不会挂起 NeedChoice，用 `kind()!=NeedChoice` 下的输入断言零播放）、`cursor_se_absent_no_play` / `cursor_se_empty_asset_no_play`（缺省与空 asset）、`cursor_se_repeat_moves_each_fire`（连续两次移动各播一次）、`cursor_se_locked_item_focus_but_no_submit`（带假 guard 的锁定项：焦点移入播放一次；在该项按 Advance 不提交、不额外播放）、`cursor_se_does_not_interfere_with_node_cue`（content 同时含 `audio.seList` immediate 与 cursorSe：进入节点播一次节点级 SE，焦点移动只多播一次光标音，节点级 SE 不重播）。

**实现注意**：`MakeChoiceFanout(..., 0, {})` 没有 choice 边，节点会走 auto/fallback 到 `S_END`，可能直接 `Ended` 而非挂起。若无法构造 NeedChoice 空 choices 状态，则该用例改为「非 NeedChoice 态下 `ChoiceDown` 零播放」，并在测试注释说明这不变量 2 的空 choices 部分由 `handle` 的 `NeedChoice` 分支守卫（`stage.h:273-274`）静态保证。

- [ ] **Step 2: 运行失败测试**

确认新增用例 FAIL（当前 handle 无播放逻辑）。

- [ ] **Step 3: 实现 Stage 接线**

在 `Stage::handle` 的 `StepResult::Kind::NeedChoice` 且 `ChoiceUp`/`ChoiceDown` 分支（约 276-282 行）：

```cpp
const int before = mChoiceIndex;
mChoiceIndex = (mChoiceIndex + dir) % n;
if (mChoiceIndex != before && mPlay != nullptr &&
    mContent.interaction.cursor_se.present &&
    !mContent.interaction.cursor_se.asset_id.empty()) {
    mPlay(mContent.interaction.cursor_se.asset_id,
          mContent.interaction.cursor_se.volume, mPlayContext);
}
return true;
```

不调用 `mCues` 任何方法；光标音不进入 `collectCuesForLine()`，不计入 `triggeredCount()`。

- [ ] **Step 4: 运行测试转绿**

确认全部 T2 用例 PASS，既有 312 个测试不回归。

- [ ] **Step 5: 审查**

派独立审查子代理核对，重点：只在索引实际变化时播放、锁定项语义、不干扰 cue、`mPlay` 空指针保护、无 core 改动。

---

### Task 3: 恢复静默

**Files:**
- Test: `tests/test_cursor_se.cpp`（追加）

**Interfaces:**
- Consumes: `Stage::onAfterRestore`、`LoadSlotSave`、`CommitSlotSave`、`StepUntilSuspendOrEnd`；**参照但不调用** `test_line_cursor_restore.cpp` 的 `LoadThenRestore`（它硬编码断言 `node_id=="S_01"`，与本任务的 n=3 fanout 图相符但存档槽与脚本自建，故按 Step 1 独立写流程）；`MakeChoiceChain` 的 n=1 无法验证恢复后焦点移动

**Goal:** 证明恢复路径不播放光标音，恢复后首次方向键才播。

- [ ] **Step 1: 写失败/补强测试**

用 `MakeChoiceFanout(cursorSe JSON, 3, {})` 构造图；自建存档辅助（仿 `SaveAtCursorOne`，但不推进行游标，直接在 NeedChoice 节点存档）：

```cpp
TEST(cursor_se_restore_silent_then_input) {
    Graph graph = MakeChoiceFanout(
        "{\"dialogue\":{\"text\":\"a\"},\"interaction\":{\"cursorSe\":{\"assetId\":\"se_cur\"}}}", 3, {});
    RoundtripSaveBackend backend;
    {
        CursorPlayRecord played;
        Stage play(StageLayout{30, 3, 1}, FixedMeasure, nullptr, RecordCursorPlay, &played);
        CHECK(play.load(graph));
        CHECK(play.kind() == StepResult::Kind::NeedChoice);
        CHECK(CommitSlotSave(backend, 20, play.session()) == Status::Ok);
    }
    CursorPlayRecord restored_plays;
    Stage restored(StageLayout{30, 3, 1}, FixedMeasure, nullptr, RecordCursorPlay, &restored_plays);
    restored.attach(graph);
    CHECK(LoadSlotSave(backend, 20, restored.session()) == Status::Ok);
    StepResult step = StepUntilSuspendOrEnd(restored.session());
    CHECK(step.kind == StepResult::Kind::NeedChoice);
    CHECK(restored.onAfterRestore(step));
    // 恢复瞬间零播放
    CHECK(restored_plays.ids.empty());
    // 恢复后首次方向键才播放一次
    CHECK(restored.handle(StageInput::ChoiceDown));
    CHECK(restored.choiceIndex() == 1);
    CHECK(restored_plays.ids.size() == 1);
    CHECK(restored_plays.ids[0] == "se_cur");
}
```

若发现 `onAfterRestore` 已天然静默（不调用 handle），此任务为**补强测试**而非改代码——不得为通过测试而往恢复路径加多余的播放或静默逻辑。

- [ ] **Step 2: 运行测试**

确认 PASS；若 FAIL，先判断是实现缺陷还是测试假设错误，再决定改 Stage 还是改测试。

- [ ] **Step 3: 审查**

派独立审查子代理核对：测试真实覆盖恢复静默、没有破坏既有恢复契约、没有为测试而改生产代码语义。

---

### Task 4: 文档对齐

**Files:**
- Modify: `docs/galgame-authoring-guide.md`（新增 §13.8，位于 §13.7 之后、`## 14` 之前）
- Modify: `docs/framework-game-contract.md`（§3.3 表现层字段列举补 `interaction.cursorSe`）
- Modify: `docs/switch-verification-checklist.md`（真机清单补一项）

**Goal:** 文档与实现一致，且诚实声明「方向键焦点音，非鼠标悬停；框架无鼠标输入」。

- [ ] **Step 1: 写作者指南 §13.8**

内容含：完整 JSON 示例（必须有 `interaction` 包装）、字段表（`assetId` / `volume`，默认 1.0，钳制 `[0,1]`）、触发时机（方向键焦点实际变化时）、锁定项行为、恢复静默、与 `audio.seList` 节点级 SE 的区别、鼠标边界声明、`format_version` 不变。

- [ ] **Step 2: 同步契约文档**

`docs/framework-game-contract.md:114` 附近 §3.3 表现层字段列举补 `interaction.cursorSe`，注明核心不解析、原样透传、不提升 format_version。

- [ ] **Step 3: 补真机清单**

在 `docs/switch-verification-checklist.md` 加一项：包内 STITLE 贴图菜单上下切换焦点 → 每次播放光标音；读档恢复后首次按键才播放。

- [ ] **Step 4: 审查**

派独立审查子代理核对文档与代码/spec 一致，无夸大能力、无遗漏边界。

---

### Task 5: 测试接线与约束核对

**Files:**
- Verify: `tests/test_main.cpp` 的 include 已由 T1 一次性加在 `test_line_cursor_restore.cpp` 之后（本任务**只读核验，不再修改**）；`tests/CMakeLists.txt` 未改、`source/core/` 无表现层字面

**Goal:** 核验接线与所有约束成立。

- [ ] **Step 1: 核验 include 位置**

确认 `tests/test_main.cpp` 中 `#include "test_cursor_se.cpp"` 恰好出现一次，且位于 `#include "test_line_cursor_restore.cpp"` 之后（helper 可见）。若缺失或位置错误，说明 T1 未完成，退回 T1 修复，本任务不自行改动。

- [ ] **Step 2: 约束 grep**

```bash
grep -rn 'cursorSe\|cursor_se\|焦点音' source/core/ || echo "core clean"
git diff --exit-code tests/CMakeLists.txt && echo "CMakeLists unchanged"
```

- [ ] **Step 3: 全量 host 测试**

设置 MSVC 环境变量，运行 `./tests/build/core_tests.exe` 并单独检查退出码，确认所有测试（含新增）通过、EXIT=0。

- [ ] **Step 4: 审查**

派独立审查子代理核对：include 位置正确（helper 可见）、CMakeLists 未改、core 未污染、测试全过。

---

## Final Verification（全部分支完成后由主代理执行）

- 全分支终审：对所有改动 diff 做一次综合审查，修复所有 Critical/Important 并复审查异
- host 全量测试：确认 EXIT=0、测试数增加且零失败
- Switch 干净全量构建：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"`，EXIT=0，RomFS 仅 `.gitkeep`
- 本地合并 main 并推送（沿用用户已授权的推送偏好）
- 更新 `docs/superpowers/sdd/<date>-choice-cursor-se/` 进度文件与工作区当日日志
