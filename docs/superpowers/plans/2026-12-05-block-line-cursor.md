# 块句结合行游标实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**目标**：presentation 节点保持场景块粒度，块内台词行号存进 `State.context` 的表现层私有键，使槽位存档与快照恢复回到块内同一行；补可选句级资源事件；核心、存档格式、外部转换器全部不动。

**架构**：行切分与行↔折行页映射放 header-only `presentation/block_lines.h`（host 可测）；`Stage` 持有行视图与游标，是唯一读写 `vn.*` context 键的模块；`cue.h` 增加按行分段静默；`VnView::onAfterRestore` 按恢复页重配打字机；`main.cpp` 读档路径已是单入口，不改调用顺序。

**技术栈**：C++11、CMake host 测试、devkitPro Switch 构建。

**规格**：`docs/superpowers/specs/2026-12-05-block-line-cursor-design.md`（起草 + 独立审查修正完成，提交 `196005c`）。

## 全局约束

- C++11；`-fno-exceptions -fno-rtti`；错误用 `Status` / bool + 输出参数，不用异常。
- `source/core/`、`source/presentation/`、`source/shell/` 零平台头；不改 `main.cpp` 恢复顺序；`switch_backend.cpp` 仍是唯一 include `<switch.h>` 的运行时实现。
- **不改 `source/core/` 任何一行**；不变量 2 在验收时用 grep 与 context 键名扫描确认。
- 不改 `tests/CMakeLists.txt`；新单测由 `tests/test_main.cpp` 直接 `#include`，插入位置固定：在 `test_restore_roundtrip.cpp` 之后、`test_background_fade.cpp` 之前，三个新文件按 `test_block_lines.cpp` → `test_line_cursor.cpp` → `test_line_cursor_restore.cpp` 顺序。
- 测试总数 220 → **247**（新增 27 例：T1 10 / T2 8 / T3 9）；按名称排序执行，最终以实际输出为准并在报告中记录差异。
- `vn.line_node_id`（string）/ `vn.line_cursor`（number）是表现层保留键；`source/core/` 中不出现这些字符串；游戏作者不得用 `vn.` 前缀写 `set_context`（Effect 可写任意键，代码不强制，靠文档约定）。
- 台词行号是**逻辑行**（`\n` 切分），`Stage::mPage` 是**折行页**（`displayLines()` 下标）。两者必须经 `line_starts[]` 映射，不得混用。
- `\n` 是唯一切分依据；禁止按中文标点二次断句。空文本块 `L=0`、`c=0`、`pageCount()=1`，choice 行为不变。
- 恢复静默：`c` 及之前行（`line <= c`）的 cue 标记 triggered 但不播放；`c` 之后（`line > c`）保持未触发；`markAllTriggeredSilently()` **不得**用于行游标恢复（会吞掉 c 之后的 lineEvents）。游标指向的当前行已被玩家看到，其 cue 必须一并静默，否则 `revealAllText()` 内的 `revealChars()` 会重播该行 at_char 音效。
- 不得提升 `format_version`；旧存档缺双键时视为 `c=0`。
- Switch 构建唯一可靠入口：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make"`。
- 每个任务独立实施、独立审查、独立提交；提交前跑 host 测试，最后任务跑 Switch 全量构建。

## 审查重点

- **折行页 ≠ 台词行**：T1 必须有 `block_lines_line_page_mapping` 锁双向换算；T2 验收 grep `line_starts` 在 `buildDisplay()` 内写入。若一次 Advance 被误做成一句，现有 `body_lines=14` 的排版会崩。
- **快照时点错块**：`RewindRecorder` 在 `ConsumeEdge` 采快照时 `current_node_id` 已是目标节点而游标仍是旧块 → T2 换节点必须写 `vn.line_node_id`，T3 读游标必须比对 node_id，测试覆盖匹配/不匹配两路。
- **打字机 total 沿用旧值**：`VnView::onAfterRestore` 必须按恢复页重新 `configure(PageCharCount(...))` 再 `revealAll()` → T3 验收 grep `onAfterRestore` 内 `configure` 调用在 `revealAllText()` 之前。
- **恢复静默吞 cue**：`cue.h:98-101` 的全量标记会标记 c 之后的 cue → T3 必须新增按行分段版本，测试断言 c 之后 `triggered=false` 且播放回调计数为 0。
- **lineEvents 影响块级 cue**：块级 `seList` 的 `at_char` 以整块为基准；T3 不得改其语义，行级事件只按行号索引，未声明时行为完全一致。
- **auto/skip 游标不同步**：auto 走 `Stage::handle(Advance)` 同一路径（vnview.cpp:180），T2 只需保证 handle 内同步；`SkipToEnd` 必须单独设 `c=L-1`（T2 测试覆盖）。
- **真机无回溯入口**：`main.cpp` 无 `RewindToStep`；文档与验收标准只能写「host 层句级回溯」，不得声称真机支持。

---

### Task 1: 行切分与行↔页映射纯逻辑

**Files:**
- Create: `source/presentation/block_lines.h`
- Create: `tests/test_block_lines.cpp`
- Modify: `tests/test_main.cpp`（在 `test_restore_roundtrip.cpp` 之后插入 include）

**Interfaces:**
- Produces（全部 `inline`，namespace `presentation`，仅 include `<cstddef>` / `<string>` / `<vector>`，零平台头）：
  - `std::vector<std::string> SplitLines(const std::string &text)` — 只按 `\n` 切；**保留空段**（`"a\n"` → `["a", ""]`；`""` → `[]`）。
  - `std::size_t ClampLineCursor(std::size_t cursor, std::size_t line_count)` — `line_count==0` 返回 0；否则钳到 `[0, line_count-1]`。
  - `std::size_t LineToPage(const std::vector<std::size_t> &line_starts, std::size_t cursor, std::size_t page_size)` — `line_starts[cursor] / page_size`；`page_size==0` 或空数组返回 0。
  - `std::size_t PageToLine(const std::vector<std::size_t> &line_starts, std::size_t display_index)` — 返回最后一个 `line_starts[k] <= display_index` 的 `k`；空数组返回 0。
- 不产生 `BuildLineStarts` 独立 API：`line_starts[]` 由 `Stage::buildDisplay()` 在断段时顺带构建（见 Task 2）。

- [ ] **Step 1: 写 10 个失败测试并接入入口**

在 `tests/test_block_lines.cpp` 写下列用例（用 `test_harness.h` 的 `TEST` / `CHECK`），并在 `tests/test_main.cpp` 的 `test_restore_roundtrip.cpp` include 之后插入 `#include "test_block_lines.cpp"`：

```cpp
TEST(block_lines_split_on_newline_only) {
    std::vector<std::string> v = presentation::SplitLines("甲。乙……\n丙！丁？");
    CHECK(v.size() == 2);
    CHECK(v[0] == "甲。乙……");
    CHECK(v[1] == "丙！丁？");
}
TEST(block_lines_empty_text_is_zero_lines) {
    CHECK(presentation::SplitLines("").empty());
}
TEST(block_lines_preserves_empty_segments) {
    std::vector<std::string> v = presentation::SplitLines("a\n\nb");
    CHECK(v.size() == 3);
    CHECK(v[1].empty());
}
TEST(block_lines_trailing_newline_creates_empty_line) {
    std::vector<std::string> v = presentation::SplitLines("a\n");
    CHECK(v.size() == 2);
    CHECK(v[1].empty());
}
TEST(block_lines_clamp_cursor) {
    CHECK(presentation::ClampLineCursor(7, 3) == 2);
    CHECK(presentation::ClampLineCursor(0, 0) == 0);
    CHECK(presentation::ClampLineCursor(1, 5) == 1);
}
TEST(block_lines_line_to_page_basic) {
    std::vector<std::size_t> starts = {0, 3, 7};
    CHECK(presentation::LineToPage(starts, 0, 4) == 0);
    CHECK(presentation::LineToPage(starts, 1, 4) == 0);
    CHECK(presentation::LineToPage(starts, 2, 4) == 1);
    CHECK(presentation::LineToPage(starts, 0, 0) == 0);
}
TEST(block_lines_page_to_line_picks_containing_line) {
    std::vector<std::size_t> starts = {0, 3, 7};
    CHECK(presentation::PageToLine(starts, 0) == 0);
    CHECK(presentation::PageToLine(starts, 3) == 1);
    CHECK(presentation::PageToLine(starts, 6) == 1);
    CHECK(presentation::PageToLine(starts, 7) == 2);
}
TEST(block_lines_page_to_line_empty_is_zero) {
    CHECK(presentation::PageToLine(std::vector<std::size_t>(), 9) == 0);
}
TEST(block_lines_utf8_is_not_split_by_byte) {
    std::vector<std::string> v = presentation::SplitLines("你好，世界\n再见");
    CHECK(v.size() == 2);
    CHECK(v[0] == "你好，世界");
}
TEST(block_lines_large_script_shape) {
    std::string text;
    for (int i = 0; i < 19406; ++i) {
        if (i != 0) text += '\n';
        text += "台词";
    }
    CHECK(presentation::SplitLines(text).size() == 19406);
}
```

- [ ] **Step 2: 确认 RED**

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4
```
Expected: 编译失败，找不到 `presentation/block_lines.h`。把输出记入报告。

- [ ] **Step 3: 实现 `source/presentation/block_lines.h`**

按 Interfaces 实现。`SplitLines` 用 `find('\n')` 循环，**空输入返回空 vector，尾随换行产生末个空串**；不调用任何测宽/标点判断。`PageToLine` 线性扫描 `line_starts`，`<= display_index` 时更新答案，遇更大值可提前 break（数组升序）。`LineToPage` 在 `line_starts.empty() || page_size==0` 时返回 0，否则不额外钳制（由调用方按 `pageCount()` 钳）。

- [ ] **Step 4: 确认 GREEN**

同 Step 2 的 build，随后：
```bash
cd "F:/ai/game_dev" && ./tests/build/core_tests.exe | tail -n 3
```
Expected: `230 个测试，0 个失败，0 处断言失败`。

- [ ] **Step 5: 提交**

```bash
cd "F:/ai/game_dev" && git add source/presentation/block_lines.h tests/test_block_lines.cpp tests/test_main.cpp && git commit -m "feat: add deterministic block line split and line-page mapping"
```

---

### Task 2: Stage 行游标接入与写入

**Files:**
- Modify: `source/presentation/stage.h`
- Create: `tests/test_line_cursor.cpp`
- Modify: `tests/test_main.cpp`（在 `test_block_lines.cpp` include 之后）

**Interfaces:**
- Consumes: Task 1 的四个 `inline` 函数。
- Produces:
  - `Stage` public: `std::size_t lineCount() const`, `std::size_t lineCursor() const`, `const std::vector<std::size_t> &lineStarts() const`。`lineCursor()` **直接读** `mSession.state.context`（校验 `vn.line_node_id == mStep.node_id`，再 `ClampLineCursor`），不另设内部缓存——测试也走同一真实路径。
  - `Stage` private: `void writeLineCursor(std::size_t cursor)`（写 `vn.line_node_id` = `mStep.node_id`、`vn.line_cursor` = number 到 `mSession.state.context`）、`void syncLineCursorFromPage()`（`PageToLine(mLineStarts, mPage*mPageSize)` → `writeLineCursor`）。
  - `Stage` private 成员: `std::vector<std::size_t> mLineStarts;`。
  - 常量放 `presentation` namespace：`extern` 不用（header-only）→ `inline const char *LineCursorNodeKey()` / `LineCursorIndexKey()` 返回字面量，或 `static const char*`；**字面量只允许出现在 `stage.h` 与测试中断言用**。

- [ ] **Step 1: 写 8 个失败测试**

在 `tests/test_line_cursor.cpp` 写下列用例（复用 `test_stage.cpp` 匿名 namespace 的 `MakeChoiceChain` / `FixedMeasure`；含 `presentation/stage.h` 与 `presentation/block_lines.h`）：

```cpp
TEST(stage_line_cursor_written_on_load) {
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"甲\\n乙\"}}"});
    Stage s(StageLayout{100, 14, 5}, FixedMeasure, nullptr);
    CHECK(s.load(g));
    CHECK(s.lineCount() == 2);
    CHECK(s.lineCursor() == 0);
    std::map<std::string, Value>::const_iterator it =
        s.session().state.context.find("vn.line_node_id");
    CHECK(it != s.session().state.context.end());
    CHECK(it->second.type == Value::Type::String && it->second.str == "S_01");
}
TEST(stage_advance_page_updates_cursor_without_stepping_core) {
    // text_width=30、FixedMeasure 每 ASCII 字符 10px："aaa" 与 "bbb" 各占一段、各一折行
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"aaa\\nbbb\"}}",
                               "{\"dialogue\":{\"text\":\"end\"}}"});
    Stage s(StageLayout{30, 1, 1}, FixedMeasure, nullptr);
    CHECK(s.load(g));
    CHECK(s.pageCount() == 2);
    CHECK(s.lineCursor() == 0);
    CHECK(s.handle(StageInput::Advance));
    CHECK(s.nodeId() == "S_01");             // 非末页不提交核心边
    CHECK(s.page() == 1);
    CHECK(s.lineCursor() == 1);
}
TEST(stage_advance_last_page_submits_core_and_resets_cursor) {
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"aaa\\nbbb\"}}",
                               "{\"dialogue\":{\"text\":\"end\"}}"});
    Stage s(StageLayout{30, 1, 1}, FixedMeasure, nullptr);
    CHECK(s.load(g));
    CHECK(s.handle(StageInput::Advance));
    CHECK(s.handle(StageInput::Advance));
    CHECK(s.nodeId() == "S_02");
    CHECK(s.lineCursor() == 0);
    std::map<std::string, Value>::const_iterator it =
        s.session().state.context.find("vn.line_node_id");
    CHECK(it->second.str == "S_02");
}
TEST(stage_skip_to_end_sets_last_line) {
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"aaa\\nbbb\\nccc\"}}"});
    Stage s(StageLayout{30, 1, 1}, FixedMeasure, nullptr);
    CHECK(s.load(g));
    CHECK(s.handle(StageInput::SkipToEnd));
    CHECK(s.lineCursor() == 2);
    CHECK(s.nodeId() == "S_01");              // SkipToEnd 不推进核心
}
TEST(stage_empty_text_block_choice_unchanged) {
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"\"}}",
                               "{\"dialogue\":{\"text\":\"end\"}}"});
    Stage s(StageLayout{100, 14, 5}, FixedMeasure, nullptr);
    CHECK(s.load(g));
    CHECK(s.lineCount() == 0);
    CHECK(s.lineCursor() == 0);
    CHECK(s.pageCount() == 1);
    CHECK(s.kind() == presentation::StepResult::Kind::NeedChoice);
    CHECK(s.handle(StageInput::Advance));
    CHECK(s.nodeId() == "S_02");
}
TEST(stage_line_starts_track_display_folds) {
    // text_width=10、FixedMeasure 每字符 10px："aaa" / "bbb" 各折成 3 个 display 行
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"aaa\\nbbb\"}}"});
    Stage s(StageLayout{10, 1, 1}, FixedMeasure, nullptr);
    CHECK(s.load(g));
    CHECK(s.lineStarts().size() == 2);
    CHECK(s.lineStarts()[0] == 0);
    CHECK(s.lineStarts()[1] == 3);
    CHECK(s.displayLines().size() == 6);
}
TEST(stage_cursor_reads_context_and_clamps) {
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"a\\nb\"}}"});
    Stage s(StageLayout{100, 14, 5}, FixedMeasure, nullptr);
    CHECK(s.load(g));
    // 直接按真实存档形状写 context，验证读取路径的绑定校验与钳制
    s.session().state.context["vn.line_node_id"] =
        Value(Value::Type::String, false, 0.0, "S_01");
    s.session().state.context["vn.line_cursor"] =
        Value(Value::Type::Number, false, 99.0, "");
    CHECK(s.lineCursor() == 1);
    s.session().state.context["vn.line_node_id"] =
        Value(Value::Type::String, false, 0.0, "S_WRONG");
    CHECK(s.lineCursor() == 0);   // node_id 不匹配视为 0
}
TEST(stage_choice_page_advances_before_submit) {
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"aaa\\nbbb\"}}",
                               "{\"dialogue\":{\"text\":\"end\"}}"});
    Stage s(StageLayout{30, 1, 1}, FixedMeasure, nullptr);
    CHECK(s.load(g));
    CHECK(s.kind() == presentation::StepResult::Kind::NeedChoice);
    CHECK(s.handle(StageInput::Advance));
    CHECK(s.nodeId() == "S_01");      // 非末页先翻页，选项仍在本节点
    CHECK(s.lineCursor() == 1);
}
```

- [ ] **Step 2: 确认 RED**（命令同 Task 1 Step 2）Expected: 编译失败，`Stage` 无 `lineCount` 等成员。

- [ ] **Step 3: 实现 Stage 接入**

1. `#include "presentation/block_lines.h"`；在 `buildDisplay()` 中按 `\n` 外层断段、段内沿用现有测宽折行逻辑（保留 `width==0` 逐字符终止保护），**每段开始时** `mLineStarts.push_back(mDisplay.size())`；函数开头 `mLineStarts.clear()`；空文本时 `mLineStarts` 为空，`mDisplay` 为空（`pageCount()` 仍为 1）。
2. `applyStep()`：保留现有 BGM/voice/cue 触发顺序，在 `buildDisplay()` 之后调用 `writeLineCursor(0)`（新节点游标归零并绑定 `mStep.node_id`）。
3. `handle(StageInput::Advance)`：`NeedAdvance` 与 `NeedChoice` 两处的 `if (!onLastPage()) { ++mPage; ... }` 改为 `++mPage; syncLineCursorFromPage(); return true;`。末页分支不动（仍 `SubmitAdvance` / `SubmitPlayerChoice`）。
4. `handle(StageInput::SkipToEnd)`：两处 `mPage = pageCount()-1;` 之后加 `writeLineCursor(lineCount() ? lineCount()-1 : 0)`；`mCues.onInstantReveal(true)` 保持在前。
5. `writeLineCursor` 写 `Value(Value::Type::String, false, 0.0, mStep.node_id)` 与 `Value(Value::Type::Number, false, static_cast<double>(cursor), "")`；先 `ClampLineCursor(cursor, lineCount())`。
6. `lineCursor()` 读 context：`vn.line_node_id` 缺失 / 非 String / `!= mStep.node_id` → 0；匹配时读 `vn.line_cursor`（Number，否则 0）→ `ClampLineCursor`；不设内部缓存。
7. `syncLineCursorFromPage`：`PageToLine(mLineStarts, mPage * mPageSize)` → `writeLineCursor`；若 `mLineStarts` 为空则写 0。
8. `onAfterRestore()` 本任务**不改游标逻辑**（Task 3 处理），仅保证 `buildDisplay()` 后 `mLineStarts` 已就绪，避免中间态测试失败。

- [ ] **Step 4: 确认 GREEN**：同 Step 2 build + `./tests/build/core_tests.exe | tail -n 3` → `238 个测试，0 个失败`。另外 grep 确认 `source/core/` 无 `vn.line_` 字面：
```bash
grep -rn 'vn\.line_\|lineEvents' source/core/ || echo "core clean"
```

- [ ] **Step 5: 提交**

```bash
cd "F:/ai/game_dev" && git add source/presentation/stage.h tests/test_line_cursor.cpp tests/test_main.cpp && git commit -m "feat: track in-block line cursor in Stage via presentation-private context keys"
```

---

### Task 3: 句级事件、分段静默与恢复定位

**Files:**
- Modify: `source/presentation/content.h`
- Modify: `source/presentation/cue.h`
- Modify: `source/presentation/stage.h`
- Modify: `source/vnview.cpp`（`onAfterRestore`）
- Create: `tests/test_line_cursor_restore.cpp`
- Modify: `tests/test_main.cpp`（在 `test_line_cursor.cpp` include 之后）

**Interfaces:**
- Consumes: Task 1 / Task 2 全部接口；既有 `RoundtripSaveBackend`、`RestoreFixture`、`PrepareRestoreStage`（`test_restore_roundtrip.cpp` / `test_stage.cpp` 匿名 namespace，同一 TU 可见）。
- Produces:
  - `presentation::LineEventView { long long line = -1; std::vector<SeCue> se_list; bool voice_present; VoiceSpec voice; bool bgm_present; BgmSpec bgm; bool cg_present; std::string cg_asset_id; }`；`DialogueView` 新增 `std::vector<LineEventView> line_events`（放在 `DialogueView` 定义之前，复用既有 `VoiceSpec` / `BgmSpec` 解析器）。
  - `SeCue` 新增 `long long line = -1;`（`-1` = 节点级 cue，其余为 `lineEvents` 声明的 0 基行号）。
  - `TypewriterCueDispatcher` 新增 `void onLineEntered(long long line)`、`void markTriggeredSilentlyBeforeLine(long long cursor)`、`void setCurrentLine(long long line)`；私有 `long long current_line_ = -1`。
  - `Stage::onAfterRestore` 内按 `vn.line_node_id` 校验 + `ClampLineCursor` + `LineToPage` + `markTriggeredSilentlyBeforeLine`。

- [ ] **Step 1: 写 9 个失败测试**

在 `tests/test_line_cursor_restore.cpp` 写下列用例（复用 helper；JSON 文本中 `lineEvents` 形如 `"lineEvents":[{"line":1,"audio":{"seList":[{"assetId":"se_line","trigger":{"mode":"immediate"}}]}}]`）：

1. `line_cursor_slot_roundtrip_preserves_position` — 在块内第 1 行存档 → 新 Stage attach → `LoadSlotSave` → `StepUntilSuspendOrEnd` → `onAfterRestore(step)` → `lineCursor()==1`、`nodeId()` 不变。
2. `line_cursor_restore_snapshot_node_match_keeps_cursor` — `RecordCheckpoint` 在块内第 1 行采快照 → `RewindToStep` → `onAfterRestore` → `lineCursor()==1`。
3. `line_cursor_restore_snapshot_node_mismatch_resets_cursor` — 手工把快照 `state.context["vn.line_node_id"]` 改成 `"S_WRONG"` → 恢复 → `lineCursor()==0`，不崩溃。
4. `line_cursor_restore_before_cues_silent` — 块级 immediate SE + 第 0 行 lineEvent SE；游标停在 1；恢复后 `RecordPlay.ids` 为空，且 `triggeredCount()` 覆盖已过行。
5. `line_cursor_restore_after_cues_remain_untriggered` — 同 4，断言第 2 行 lineEvent cue `triggered=false`（可用 dispatcher 访问器或 `onCharRevealed` 后播放回调计数验证）；**这是必须防的回归点**。
6. `line_cursor_restore_page_maps_to_saved_line` — `StageLayout{30,1,1}` 使 `"aaa\nbbb"` 为 2 页，游标 1 → 恢复后 `page()==1`。
7. `line_events_absent_keeps_legacy_behavior` — 无 `lineEvents` 的节点解析后 `line_events.empty()`，load/Advance 与当前一致。
8. `line_events_fire_only_on_declared_line` — 第 1 行 immediate SE；load 时不播，推进到第 1 行时播一次，再推进不重播。
9. `line_events_after_ms_resets_on_line_enter` — 第 1 行 `after_ms` cue；进入第 1 行后才按该行基准计时触发。

> 若测试 5 需要访问 cue 内部状态，可在 `TypewriterCueDispatcher` 增加只读 `bool lineTriggered(long long line) const`；不得暴露可写接口。

- [ ] **Step 2: 确认 RED**（同 Task 1 Step 2）Expected: 编译失败，`LineEventView` / `onLineEntered` 不存在。

- [ ] **Step 3: 实现 `content.h` 的 lineEvents 解析**

在 `DialogueView` 前定义 `LineEventView`（字段见 Interfaces）。`parseDialogue` 内读 `dialogue.lineEvents`（数组）：逐元素取 `line`（`is_number` 且 `>=0` 才接受，否则跳过该元素），`audio.seList` 复用既有 `detail::parseSeList`（把每条 cue 的 `line` 设为该 `line`），`voice` / `bgm` / `scene.cg` 复用既有子解析器；未知键忽略。缺 `lineEvents` 或元素非法时**静默跳过**、不报错、不提升 `format_version`。

- [ ] **Step 4: 实现 `cue.h` 的按行分段语义**

1. `SeCue` 增 `long long line = -1`。
2. `onEnter()`：只触发 `cue.line < 0 || cue.line == 0` 的 immediate（保留节点级立即 cue 的现有语义）。
3. `advanceTime()` / `onCharRevealed()`：增加条件 `cue.line < 0 || cue.line == current_line_` 才参与触发。
4. `onLineEntered(long long line)`：设 `current_line_ = line`、`elapsed_ms_ = 0`；触发 `cue.line == line` 的 immediate。
5. `markTriggeredSilentlyBeforeLine(long long cursor)`：遍历全部 cue——`cue.line < 0`（节点级）或 `0 <= cue.line <= cursor` 的标记 `triggered=true`，**不播放**；`cue.line > cursor` 保持原值（含当前行，防止 `revealChars()` 重播 at_char）。
6. `setCurrentLine(long long line)` 只设 `current_line_`，不改 `elapsed_ms_`。
7. `configure()` 把 `current_line_` 重置为 -1（待 `onEnter` / `onLineEntered` 设置）。

- [ ] **Step 5: 实现 `Stage` 恢复路径**

`onAfterRestore()` 在 `buildDisplay()` 之后：
1. 读 `mSession.state.context["vn.line_node_id"]`：类型非 String 或值 != `step.node_id` → `c=0`；匹配则读 `vn.line_cursor`（Number）并 `ClampLineCursor`。
2. `mPage = LineToPage(mLineStarts, c, mPageSize)`，用 `pageCount()-1` 钳上界。
3. `mCues.configure(collectCuesForLine(c), mPlay, mPlayContext)`——把节点级 `seList` 与所有 `line_events` 的 `se_list` 合并装入（保持解析顺序，节点级在前）。
4. `mCues.setCurrentLine(static_cast<long long>(c))`；`mCues.markTriggeredSilentlyBeforeLine(static_cast<long long>(c))`。**不得调用** `markAllTriggeredSilently()`。
5. `writeLineCursor(c)` 写回规范化值。
6. `applyStep()` 的 cue 装载同样改为 `collectCuesForLine(0)` 并在 `mCues.onEnter()` 之后调 `mCues.onLineEntered(0)`；`handle()` 换页同步游标后调 `onLineEntered(c)`（仅当行号真的变化时），保证行级 cue 按行触发。

- [ ] **Step 6: 实现 `VnView::onAfterRestore` 打字机重配**

在 `mStage.onAfterRestore(step)` 成功之后、`revealAllText()` 之前插入：
```cpp
mTypewriter.configure(presentation::PageCharCount(
    mStage.displayLines(), mStage.page(), mStage.pageSize()));
mLastNodeId = mStage.nodeId();
mLastPage = mStage.page();
```
保持 `mFade.reset()` / 背景基线同步 / `revealAllText()` 顺序不变。`revealAllText()` 内部 `mStage.revealChars()` 触发的 at_char cue 已被静默标记，不播放。

- [ ] **Step 7: 确认 GREEN**：build + `./tests/build/core_tests.exe | tail -n 3` → `247 个测试，0 个失败`。grep 确认：
```bash
grep -n 'markAllTriggeredSilently' source/presentation/stage.h
grep -n 'configure' source/vnview.cpp | head
```
Expected: stage.h 中 `markAllTriggeredSilently` 调用为 0；vnview.cpp 的 onAfterRestore 段有 `configure`。

- [ ] **Step 8: 提交**

```bash
cd "F:/ai/game_dev" && git add source/presentation/content.h source/presentation/cue.h source/presentation/stage.h source/vnview.cpp tests/test_line_cursor_restore.cpp tests/test_main.cpp && git commit -m "feat: restore in-block line cursor silently with optional line events"
```

---

### Task 4: 接线核对、真机清单与整体验收

**Files:**
- Modify: `docs/switch-verification-checklist.md`
- 不改 `source/`（本任务为核对 + 文档；若发现 `main.cpp` 调用顺序不符才修改）

**Interfaces:**
- Consumes: Task 3 的 `VnView::onAfterRestore` 行为。

- [ ] **Step 1: 核对读档单入口**

```bash
cd "F:/ai/game_dev" && sed -n '308,335p' source/main.cpp && grep -n 'onAfterRestore\|revealAllText' source/main.cpp
```
Expected: 仅 `view.onAfterRestore(step)` 一处；无 `view.revealAllText()`；顺序为 `attach → LoadSlotSave → StepUntilSuspendOrEnd → onAfterRestore`。若不符则改为单入口后再继续。

- [ ] **Step 2: 真机清单补一项**

在 `docs/switch-verification-checklist.md` 的存档验证章节追加：
```
- [ ] 场景块中途存档：在含多行台词的节点按 A 推进若干行 → X 打开存档 → 保存 →
      按 + 返回标题 → 读取该槽 → 确认回到保存时的同一行（而非块首整页全显），
      且读档瞬间不重播 SE / 人声 / BGM。
```
并在清单末尾注明：**真机 UI 当前无回溯入口，句级回溯仅在 host 单测层验证**。

- [ ] **Step 3: 全量验收**

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cd "F:/ai/game_dev"
cmake --build "F:/ai/game_dev/tests/build" -j 4 && ./tests/build/core_tests.exe | tail -n 3
grep -rn 'vn\.line_\|lineEvents' source/core/ || echo "core clean"
grep -n 'tests/CMakeLists' /dev/null; git diff --name-only HEAD -- tests/CMakeLists.txt
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make && make clean && make ROMFS=examples/sample_gamepack && make clean && make" > /tmp/block_line_switch.log 2>&1; code=$?; tail -n 10 /tmp/block_line_switch.log; echo "SWITCH_EXIT=$code"; git status --short romfs
```
Expected: host `247 个测试，0 个失败`；core clean；`tests/CMakeLists.txt` 无变更；三次构建 `SWITCH_EXIT=0`；`romfs/` 干净（仅 `.gitkeep`）。记录实际输出。

- [ ] **Step 4: 提交**

```bash
cd "F:/ai/game_dev" && git add docs/switch-verification-checklist.md && git commit -m "docs: add in-block save-restore item to Switch verification checklist"
```

---

### Task 5: 契约与作者指南对齐

**Files:**
- Modify: `docs/framework-game-contract.md`
- Modify: `docs/galgame-authoring-guide.md`

**Interfaces:**
- Consumes: Task 1–4 的已交付行为。

- [ ] **Step 1: 契约补 `vn.` 命名空间与块内语义**

在 `framework-game-contract.md` 的 content 不透明透传章节加入一段：
- presentation 节点是场景块；块内台词按 `\n` 顺序演绎，`(node_id, 行号)` 唯一定位一句。
- 框架保留 `State.context` 中 `vn.` 前缀键作为表现层私有状态（当前 `vn.line_node_id` / `vn.line_cursor`）；游戏作者不得通过 `set_context` 写该前缀，框架不对其含义作契约承诺、不提升 `format_version`。
- 句级资源事件 `dialogue.lineEvents[]` 属**表现层版本相关约定**，不属于核心契约；核心继续不透明透传 content。

- [ ] **Step 2: 作者指南补行游标与 lineEvents**

在 `galgame-authoring-guide.md` 的 content 契约章节新增小节：
- `\n` 是唯一分行依据，禁止用标点二次断句；空 `dialogue.text` 是零行块，直接作为 choice/auto 分支点。
- `vn.line_cursor` / `vn.line_node_id` 由框架写入，作者不得写 `vn.` 前缀。
- `lineEvents[]` 形状与字段（`line` 0 基、`audio.seList` / `voice` / `bgm` / `scene.cg`）、未声明时行为不变、按 `line` 索引触发、读档不补播。
- 存档按 `(node_id, 行号)` 恢复；旧存档缺游标键时从块首开始。
- 真机无回溯 UI；句级回溯只在 host 层验证。

- [ ] **Step 3: 文档审查与提交**

```bash
cd "F:/ai/game_dev" && git diff --check && grep -rn '110 个\|数据为空\|写死' docs/framework-game-contract.md docs/galgame-authoring-guide.md || echo "no stale status text"
git add docs/framework-game-contract.md docs/galgame-authoring-guide.md && git commit -m "docs: document block-scene line cursor and presentation-private context namespace"
```

---

## 总验收清单

- [ ] host 单测 `247 个测试，0 个失败`（或记录实际数量与差异原因）
- [ ] `source/core/` 无 `vn.line_` / `lineEvents` 字面；`tests/CMakeLists.txt` 未改
- [ ] host 层槽位存档往返 + 快照恢复（node_id 匹配/不匹配两路）回到块内同一行；SE/voice/BGM 零重播
- [ ] `c` 之后行的 cue 保持未触发；打字机按恢复页重新 `configure`
- [ ] 空文本 choice 块行为不变；`vn.` 前缀在契约与作者指南中声明为保留
- [ ] Switch 三次构建（默认 / sample ROMFS / 默认）均 `SWITCH_EXIT=0`，`romfs/` 仅 `.gitkeep`
- [ ] 真机清单新增场景块中途存档项，并标注真机无回溯 UI
- [ ] 五个任务每个都有独立提交；终审后由用户选择本地合并或 PR

## 不作范围

- 改外部转换器 `H:/code/rea/smjre/` 或重新生成真实剧本
- 真机回溯 UI
- 用户另列的 P0/P1/P2/P3 文档项（choice 优先、快照时点正式化、运行时不变量清单、content 解释约定）——另案处理，不混入本计划
- 桌面 / Web 后端、video、立绘 motion
