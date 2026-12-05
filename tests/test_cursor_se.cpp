// test_cursor_se.cpp —— 选项焦点移动音效（光标音）host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
// 接线点固定在 #include "test_line_cursor_restore.cpp" 之后；T2 已在本文件定义
// helper（MakeChoiceFanout / RecordCursorPlay 等），T3 复用，因此不要移动该 include。
#include "test_harness.h"

#include <limits>
#include <string>
#include <vector>

#include "core/graph.h"
#include "core/machine.h"
#include "core/manager.h"
#include "core/types.h"
#include "presentation/content.h"
#include "presentation/stage.h"

using presentation::ContentView;
using presentation::parseContent;

namespace {

using presentation::Stage;
using presentation::StageInput;
using presentation::StageLayout;

const char *const kCursorContent =
    "{\"dialogue\":{\"text\":\"a\"},\"interaction\":{\"cursorSe\":{\"assetId\":\"se_cur\",\"volume\":0.7}}}";

// 含 n 条 choice 边的单节点 NeedChoice 图；guards[i] 非空表示第 i 项被锁。
// 锁定项用「未设置 flag」的恒假 cmp guard（必须是 JSON 对象，字符串会被 ParseGuard 拒绝）。
Graph MakeChoiceFanout(const std::string &content_json, int n,
                       const std::vector<std::string> &guards) {
    nlohmann::json doc = nlohmann::json::object();
    doc["version"] = "3.1";
    doc["entry_node_id"] = "S_01";
    doc["global_fallback_target_id"] = "S_END";

    nlohmann::json first = nlohmann::json::object();
    first["id"] = "S_01";
    first["kind"] = "presentation";
    first["content"] = nlohmann::json::parse(content_json);
    first["fallback_target_id"] = "S_END";

    nlohmann::json terminal = nlohmann::json::object();
    terminal["id"] = "S_END";
    terminal["kind"] = "terminal";
    terminal["ending_id"] = "END_FANOUT";

    doc["nodes"] = nlohmann::json::array({first, terminal});

    nlohmann::json edges = nlohmann::json::array();
    for (int i = 0; i < n; ++i) {
        nlohmann::json edge = nlohmann::json::object();
        edge["id"] = "e_" + std::to_string(i);
        edge["source_id"] = "S_01";
        edge["target_id"] = "S_END";
        edge["mode"] = "choice";
        edge["label"] = std::to_string(i);
        if (i < static_cast<int>(guards.size()) && !guards[i].empty()) {
            nlohmann::json guard = nlohmann::json::object();
            guard["id"] = guards[i];
            guard["kind"] = "cmp";
            guard["left"] = {{"ns", "flag"}, {"key", "never_set"}};
            guard["op"] = "eq";
            guard["right"] = {{"value", true}};
            edge["guard"] = guard;
        }
        edges.push_back(edge);
    }
    doc["edges"] = edges;

    Graph graph;
    CHECK(LoadGraph(doc.dump(), graph) == Status::Ok);
    return graph;
}

// PlayRecord 只记 id，无法验 volume；这里同时记录 asset_id + volume。
struct CursorPlayRecord {
    std::vector<std::string> ids;
    std::vector<double> volumes;
};

void RecordCursorPlay(const std::string &id, double volume, void *ctx) {
    CursorPlayRecord *record = static_cast<CursorPlayRecord *>(ctx);
    record->ids.push_back(id);
    record->volumes.push_back(volume);
}

// 玩法侧：停在 NeedChoice 节点直接写槽位，不推进游标、不改变焦点。
void SaveAtChoiceCursor(const Graph &graph, RoundtripSaveBackend &backend, int slot,
                        CursorPlayRecord *plays) {
    Stage play(StageLayout{30, 3, 1}, FixedMeasure, nullptr, RecordCursorPlay, plays);
    CHECK(play.load(graph));
    CHECK(play.kind() == StepResult::Kind::NeedChoice);
    CHECK(play.nodeId() == "S_01");
    CHECK(play.choiceIndex() == 0);
    CHECK(plays->ids.empty());
    CHECK(CommitSlotSave(backend, slot, play.session()) == Status::Ok);
}

} // namespace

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
    CHECK(v.interaction.cursor_se.volume == 1.0);
}

TEST(cursor_se_volume_clamped) {
    ContentView low = parseContent(R"({"interaction":{"cursorSe":{"assetId":"s","volume":-3}}})");
    CHECK(low.interaction.cursor_se.volume == 0.0);
    ContentView high = parseContent(R"({"interaction":{"cursorSe":{"assetId":"s","volume":9}}})");
    CHECK(high.interaction.cursor_se.volume == 1.0);
    ContentView bad = parseContent(R"({"interaction":{"cursorSe":{"assetId":"s","volume":"x"}}})");
    CHECK(bad.interaction.cursor_se.volume == 1.0);
}

TEST(cursor_se_volume_missing_and_non_finite_fallback) {
    ContentView missing = parseContent(R"({"interaction":{"cursorSe":{"assetId":"s"}}})");
    CHECK(missing.interaction.cursor_se.present);
    CHECK(missing.interaction.cursor_se.volume == 1.0);

    // 文本 JSON 不接受 NaN/inf 字面量（解析直接丢弃），故直接构造带非有限数的
    // json 值传给同一个 parseInteraction，覆盖 isfinite 回退分支。
    nlohmann::json doc = nlohmann::json::object();
    nlohmann::json cursor = nlohmann::json::object();
    cursor["assetId"] = "s";
    cursor["volume"] = std::numeric_limits<double>::quiet_NaN();
    doc["interaction"]["cursorSe"] = cursor;
    presentation::InteractionView nan = presentation::detail::parseInteraction(doc);
    CHECK(nan.cursor_se.present);
    CHECK(nan.cursor_se.volume == 1.0);

    cursor["volume"] = std::numeric_limits<double>::infinity();
    doc["interaction"]["cursorSe"] = cursor;
    presentation::InteractionView inf = presentation::detail::parseInteraction(doc);
    CHECK(inf.cursor_se.present);
    CHECK(inf.cursor_se.volume == 1.0);
}

TEST(cursor_se_fires_on_focus_change) {
    Graph graph = MakeChoiceFanout(kCursorContent, 3, {});
    CursorPlayRecord played;
    Stage stage(StageLayout{30, 3, 1}, FixedMeasure, nullptr, RecordCursorPlay, &played);
    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(stage.choiceIndex() == 0);
    CHECK(played.ids.empty());

    CHECK(stage.handle(StageInput::ChoiceDown));
    CHECK(stage.choiceIndex() == 1);
    CHECK(played.ids.size() == 1);
    CHECK(played.ids.size() == 1 && played.ids[0] == "se_cur");
    CHECK(played.volumes.size() == 1);
    CHECK(played.volumes.size() == 1 && played.volumes[0] == 0.7);
}

TEST(cursor_se_wraps_around) {
    Graph graph = MakeChoiceFanout(kCursorContent, 3, {});
    CursorPlayRecord played;
    Stage stage(StageLayout{30, 3, 1}, FixedMeasure, nullptr, RecordCursorPlay, &played);
    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);

    CHECK(stage.handle(StageInput::ChoiceUp));
    CHECK(stage.choiceIndex() == 2);
    CHECK(played.ids.size() == 1);
    CHECK(played.ids.size() == 1 && played.ids[0] == "se_cur");

    CHECK(stage.handle(StageInput::ChoiceDown));
    CHECK(stage.choiceIndex() == 0);
    CHECK(played.ids.size() == 2);
    CHECK(played.ids.size() == 2 && played.ids[1] == "se_cur");
}

TEST(cursor_se_single_choice_no_play) {
    Graph graph = MakeChoiceFanout(kCursorContent, 1, {});
    CursorPlayRecord played;
    Stage stage(StageLayout{30, 3, 1}, FixedMeasure, nullptr, RecordCursorPlay, &played);
    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);

    CHECK(stage.handle(StageInput::ChoiceUp));
    CHECK(stage.choiceIndex() == 0);
    CHECK(stage.handle(StageInput::ChoiceDown));
    CHECK(stage.choiceIndex() == 0);
    CHECK(played.ids.empty());
}

TEST(cursor_se_no_choices_no_play) {
    Graph graph = MakeChoiceFanout(kCursorContent, 0, {});
    CursorPlayRecord played;
    Stage stage(StageLayout{30, 3, 1}, FixedMeasure, nullptr, RecordCursorPlay, &played);
    CHECK(stage.load(graph));
    // 无 choice 边时核心走 fallback 直达 terminal，不会停在 NeedChoice；
    // 不变量 2 的空 choices 部分由 handle 的 NeedChoice 分支守卫静态保证。
    CHECK(stage.kind() != StepResult::Kind::NeedChoice);
    CHECK(stage.kind() == StepResult::Kind::Ended);
    CHECK(!stage.handle(StageInput::ChoiceDown));
    CHECK(played.ids.empty());
}

TEST(cursor_se_absent_no_play) {
    Graph graph = MakeChoiceFanout(
        "{\"dialogue\":{\"text\":\"a\"},\"interaction\":{\"choiceStyle\":\"list\"}}", 3, {});
    CursorPlayRecord played;
    Stage stage(StageLayout{30, 3, 1}, FixedMeasure, nullptr, RecordCursorPlay, &played);
    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);

    CHECK(stage.handle(StageInput::ChoiceDown));
    CHECK(stage.choiceIndex() == 1);
    CHECK(stage.handle(StageInput::ChoiceUp));
    CHECK(stage.choiceIndex() == 0);
    CHECK(played.ids.empty());
}

TEST(cursor_se_empty_asset_no_play) {
    Graph graph = MakeChoiceFanout(
        "{\"dialogue\":{\"text\":\"a\"},\"interaction\":{\"cursorSe\":{\"assetId\":\"\"}}}", 3, {});
    CursorPlayRecord played;
    Stage stage(StageLayout{30, 3, 1}, FixedMeasure, nullptr, RecordCursorPlay, &played);
    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);

    CHECK(stage.handle(StageInput::ChoiceDown));
    CHECK(stage.choiceIndex() == 1);
    CHECK(played.ids.empty());
}

TEST(cursor_se_repeat_moves_each_fire) {
    Graph graph = MakeChoiceFanout(kCursorContent, 3, {});
    CursorPlayRecord played;
    Stage stage(StageLayout{30, 3, 1}, FixedMeasure, nullptr, RecordCursorPlay, &played);
    CHECK(stage.load(graph));

    CHECK(stage.handle(StageInput::ChoiceDown));
    CHECK(stage.handle(StageInput::ChoiceDown));
    CHECK(stage.choiceIndex() == 2);
    CHECK(played.ids.size() == 2);
    CHECK(played.ids.size() == 2 && played.ids[0] == "se_cur");
    CHECK(played.ids.size() == 2 && played.ids[1] == "se_cur");
    CHECK(played.volumes.size() == 2);
    CHECK(played.volumes.size() == 2 && played.volumes[0] == 0.7);
    CHECK(played.volumes.size() == 2 && played.volumes[1] == 0.7);
}

TEST(cursor_se_locked_item_focus_but_no_submit) {
    Graph graph = MakeChoiceFanout(kCursorContent, 3, {"", "g_lock_1", ""});
    CursorPlayRecord played;
    Stage stage(StageLayout{30, 3, 1}, FixedMeasure, nullptr, RecordCursorPlay, &played);
    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(stage.choices().size() == 3);
    CHECK(stage.choices()[0].selectable);
    CHECK(!stage.choices()[1].selectable);
    CHECK(stage.choices()[2].selectable);

    CHECK(stage.handle(StageInput::ChoiceDown));
    CHECK(stage.choiceIndex() == 1);
    CHECK(played.ids.size() == 1);
    CHECK(played.ids.size() == 1 && played.ids[0] == "se_cur");

    // 锁定项可作焦点并播放光标音，但 Advance 不提交核心、不额外播放
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(stage.nodeId() == "S_01");
    CHECK(stage.choiceIndex() == 1);
    CHECK(played.ids.size() == 1);
}

TEST(cursor_se_does_not_interfere_with_node_cue) {
    const char *content =
        "{\"dialogue\":{\"text\":\"a\"},"
        "\"audio\":{\"seList\":[{\"assetId\":\"se_enter\",\"trigger\":{\"mode\":\"immediate\"}}]},"
        "\"interaction\":{\"cursorSe\":{\"assetId\":\"se_cur\",\"volume\":0.7}}}";
    Graph graph = MakeChoiceFanout(content, 3, {});
    CursorPlayRecord played;
    Stage stage(StageLayout{30, 3, 1}, FixedMeasure, nullptr, RecordCursorPlay, &played);
    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(played.ids.size() == 1);
    CHECK(played.ids.size() == 1 && played.ids[0] == "se_enter");

    CHECK(stage.handle(StageInput::ChoiceDown));
    CHECK(played.ids.size() == 2);
    CHECK(played.ids.size() == 2 && played.ids[1] == "se_cur");
    CHECK(played.volumes.size() == 2 && played.volumes[1] == 0.7);

    CHECK(stage.handle(StageInput::ChoiceUp));
    CHECK(played.ids.size() == 3);
    CHECK(played.ids.size() == 3 && played.ids[2] == "se_cur");

    // 节点级 immediate SE 只播放一次，焦点移动不重播、也不把光标音送入 cue 调度器
    int enter_count = 0;
    for (size_t i = 0; i < played.ids.size(); ++i) {
        if (played.ids[i] == "se_enter") {
            ++enter_count;
        }
    }
    CHECK(enter_count == 1);
}

TEST(cursor_se_restore_silent_then_input) {
    Graph graph = MakeChoiceFanout(
        "{\"dialogue\":{\"text\":\"a\"},\"interaction\":{\"cursorSe\":{\"assetId\":\"se_cur\"}}}",
        3, {});
    RoundtripSaveBackend backend;
    {
        CursorPlayRecord played;
        SaveAtChoiceCursor(graph, backend, 20, &played);
    }

    CursorPlayRecord restored_plays;
    Stage restored(StageLayout{30, 3, 1}, FixedMeasure, nullptr,
                   RecordCursorPlay, &restored_plays);
    // 真机读档顺序：attach → LoadSlotSave → StepUntilSuspendOrEnd → onAfterRestore。
    restored.attach(graph);
    CHECK(LoadSlotSave(backend, 20, restored.session()) == Status::Ok);
    StepResult step = StepUntilSuspendOrEnd(restored.session());
    CHECK(step.kind == StepResult::Kind::NeedChoice);
    CHECK(step.node_id == "S_01");
    CHECK(restored.onAfterRestore(step));
    CHECK(restored.nodeId() == "S_01");
    CHECK(restored.choiceIndex() == 0);
    // 恢复瞬间零播放：onAfterRestore 不调用 handle，光标音不在恢复路径触发。
    CHECK(restored_plays.ids.empty());
    CHECK(restored_plays.volumes.empty());

    // 恢复后首次方向键才播放一次，且回调参数来自恢复出的 content。
    CHECK(restored.handle(StageInput::ChoiceDown));
    CHECK(restored.choiceIndex() == 1);
    CHECK(restored_plays.ids.size() == 1);
    CHECK(restored_plays.ids.size() == 1 && restored_plays.ids[0] == "se_cur");
    CHECK(restored_plays.volumes.size() == 1);
    CHECK(restored_plays.volumes.size() == 1 && restored_plays.volumes[0] == 1.0);
}
