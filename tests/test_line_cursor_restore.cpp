// test_line_cursor_restore.cpp —— 句级事件、分段静默与恢复定位 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
// 必须位于 test_stage.cpp / test_restore_roundtrip.cpp 之后以复用其匿名 namespace
// 中的 MakeChoiceChain / FixedMeasure / PlayRecord / RecordPlay / NoPlay /
// RoundtripSaveBackend（同一 TU 可见）。
#include "test_harness.h"

#include <map>
#include <string>
#include <vector>

#include "core/machine.h"
#include "core/manager.h"
#include "presentation/content.h"
#include "presentation/stage.h"

namespace {

// 玩法侧：两行文本 + 每页一行，推进一次即把行游标停在 1；写槽位供新 Stage 读取。
void SaveAtCursorOne(const Graph &graph, RoundtripSaveBackend &backend, int slot,
                     PlayRecord *plays) {
    Stage play(StageLayout{30, 1, 1}, FixedMeasure, nullptr, RecordPlay, plays);
    CHECK(play.load(graph));
    CHECK(play.pageCount() == 2);
    CHECK(play.handle(StageInput::Advance));
    CHECK(play.nodeId() == "S_01");
    CHECK(play.lineCursor() == 1);
    CHECK(CommitSlotSave(backend, slot, play.session()) == Status::Ok);
}

// 真机读档顺序：attach → LoadSlotSave → StepUntilSuspendOrEnd → onAfterRestore。
StepResult LoadThenRestore(const Graph &graph, RoundtripSaveBackend &backend, int slot,
                           Stage &restored) {
    restored.attach(graph);
    CHECK(LoadSlotSave(backend, slot, restored.session()) == Status::Ok);
    const StepResult step = StepUntilSuspendOrEnd(restored.session());
    CHECK(step.kind == StepResult::Kind::NeedChoice);
    CHECK(step.node_id == "S_01");
    CHECK(restored.onAfterRestore(step));
    return step;
}

// 快照路径：在当前 Stage 上推进一页，记录 step 0 快照（含游标 1），回溯后恢复。
StepResult RewindAtCursorOne(Stage &stage, RewindStore &store) {
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.lineCursor() == 1);
    CHECK(RecordCheckpoint(store, stage.session().state.history.size(),
                           stage.session().state) == Status::Ok);
    StepResult step;
    CHECK(RewindToStep(stage.session(), store, 0, step) == Status::Ok);
    CHECK(stage.onAfterRestore(step));
    return step;
}

} // namespace

TEST(line_cursor_slot_roundtrip_preserves_position) {
    Graph graph = MakeChoiceChain({"{\"dialogue\":{\"text\":\"aaa\\nbbb\"}}",
                                   "{\"dialogue\":{\"text\":\"end\"}}"});
    RoundtripSaveBackend backend;
    PlayRecord played;
    SaveAtCursorOne(graph, backend, 3, &played);

    PlayRecord restored_plays;
    Stage restored(StageLayout{30, 1, 1}, FixedMeasure, nullptr,
                   RecordPlay, &restored_plays);
    const StepResult step = LoadThenRestore(graph, backend, 3, restored);
    CHECK(restored.nodeId() == step.node_id);
    CHECK(restored.nodeId() == "S_01");
    CHECK(restored.lineCursor() == 1);
    CHECK(restored.page() == 1);
    std::map<std::string, Value>::const_iterator it =
        restored.session().state.context.find("vn.line_node_id");
    CHECK(it != restored.session().state.context.end());
    CHECK(it->second.type == Value::Type::String && it->second.str == "S_01");
}

TEST(line_cursor_restore_snapshot_node_match_keeps_cursor) {
    Graph graph = MakeChoiceChain({"{\"dialogue\":{\"text\":\"aaa\\nbbb\"}}",
                                   "{\"dialogue\":{\"text\":\"end\"}}"});
    PlayRecord plays;
    Stage stage(StageLayout{30, 1, 1}, FixedMeasure, nullptr, RecordPlay, &plays);
    CHECK(stage.load(graph));
    RewindStore store;
    const StepResult step = RewindAtCursorOne(stage, store);

    CHECK(step.node_id == "S_01");
    CHECK(stage.nodeId() == "S_01");
    CHECK(stage.lineCursor() == 1);
    CHECK(stage.page() == 1);
}

TEST(line_cursor_restore_snapshot_node_mismatch_resets_cursor) {
    Graph graph = MakeChoiceChain({"{\"dialogue\":{\"text\":\"aaa\\nbbb\"}}",
                                   "{\"dialogue\":{\"text\":\"end\"}}"});
    PlayRecord plays;
    Stage stage(StageLayout{30, 1, 1}, FixedMeasure, nullptr, RecordPlay, &plays);
    CHECK(stage.load(graph));
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.lineCursor() == 1);
    RewindStore store;
    CHECK(RecordCheckpoint(store, stage.session().state.history.size(),
                           stage.session().state) == Status::Ok);
    // 手工篡改快照的 node 绑定：恢复不得沿用这个游标
    store.snapshots[0].context["vn.line_node_id"] =
        Value(Value::Type::String, false, 0.0, "S_WRONG");

    StepResult step;
    CHECK(RewindToStep(stage.session(), store, 0, step) == Status::Ok);
    CHECK(step.node_id == "S_01");
    CHECK(stage.onAfterRestore(step));
    CHECK(stage.nodeId() == "S_01");
    CHECK(stage.lineCursor() == 0);
    CHECK(stage.page() == 0);
    CHECK(stage.error().empty());
}

TEST(line_cursor_restore_before_cues_silent) {
    Graph graph = MakeChoiceChain({
        "{\"audio\":{\"seList\":[{\"assetId\":\"se_node\","
        "\"trigger\":{\"mode\":\"immediate\"}}]},"
        "\"dialogue\":{\"text\":\"aaa\\nbbb\",\"lineEvents\":["
        "{\"line\":0,\"audio\":{\"seList\":[{\"assetId\":\"se_line0\","
        "\"trigger\":{\"mode\":\"at_char\",\"charIndex\":1}}]}},"
        "{\"line\":1,\"audio\":{\"seList\":[{\"assetId\":\"se_line1\","
        "\"trigger\":{\"mode\":\"at_char\",\"charIndex\":0}}]}}]}}",
        "{\"dialogue\":{\"text\":\"end\"}}"});
    RoundtripSaveBackend backend;
    PlayRecord played;
    CHECK(played.ids.empty());
    SaveAtCursorOne(graph, backend, 4, &played);

    PlayRecord restored_plays;
    Stage restored(StageLayout{30, 1, 1}, FixedMeasure, nullptr,
                   RecordPlay, &restored_plays);
    LoadThenRestore(graph, backend, 4, restored);
    CHECK(restored.lineCursor() == 1);
    // 恢复瞬间零播放：节点级与已过行的 lineEvent cue 都已静默标记
    CHECK(restored_plays.ids.empty());
    restored.revealChars(999);
    restored.advanceTime(10000);
    CHECK(restored_plays.ids.empty());
}

TEST(line_cursor_restore_after_cues_remain_untriggered) {
    Graph graph = MakeChoiceChain({
        "{\"dialogue\":{\"text\":\"one\\ntwo\\nthree\",\"lineEvents\":["
        "{\"line\":2,\"audio\":{\"seList\":["
        "{\"assetId\":\"se_line2_imm\",\"trigger\":{\"mode\":\"immediate\"}},"
        "{\"assetId\":\"se_line2_char\",\"trigger\":{\"mode\":\"at_char\","
        "\"charIndex\":0}}]}}]}}",
        "{\"dialogue\":{\"text\":\"end\"}}"});
    RoundtripSaveBackend backend;
    PlayRecord played;
    // 玩法侧同样只走到游标 1，写存档时第 2 行 cue 尚未触发
    {
        Stage play(StageLayout{60, 1, 1}, FixedMeasure, nullptr, RecordPlay, &played);
        CHECK(play.load(graph));
        CHECK(play.handle(StageInput::Advance));
        CHECK(play.lineCursor() == 1);
        CHECK(played.ids.empty());
        CHECK(CommitSlotSave(backend, 5, play.session()) == Status::Ok);
    }

    PlayRecord restored_plays;
    Stage restored(StageLayout{60, 1, 1}, FixedMeasure, nullptr,
                   RecordPlay, &restored_plays);
    LoadThenRestore(graph, backend, 5, restored);
    CHECK(restored.lineCursor() == 1);
    // 回归点：当前行之后的 cue 未标记，但 current_line_=1 且标记静默只覆盖 <=1
    restored.revealChars(999);
    restored.advanceTime(10000);
    CHECK(restored_plays.ids.empty());

    // 真正进入第 2 行后才触发，且每条只触发一次
    CHECK(restored.handle(StageInput::Advance));
    CHECK(restored.lineCursor() == 2);
    CHECK(restored_plays.ids.size() == 1);
    CHECK(restored_plays.ids[0] == "se_line2_imm");
    restored.revealChars(999);
    CHECK(restored_plays.ids.size() == 2);
    CHECK(restored_plays.ids[1] == "se_line2_char");
    restored.revealChars(999);
    CHECK(restored_plays.ids.size() == 2);
}

TEST(line_cursor_restore_page_maps_to_saved_line) {
    Graph graph = MakeChoiceChain({"{\"dialogue\":{\"text\":\"aaa\\nbbb\"}}",
                                   "{\"dialogue\":{\"text\":\"end\"}}"});
    RoundtripSaveBackend backend;
    PlayRecord played;
    SaveAtCursorOne(graph, backend, 6, &played);

    PlayRecord restored_plays;
    Stage restored(StageLayout{30, 1, 1}, FixedMeasure, nullptr,
                   RecordPlay, &restored_plays);
    LoadThenRestore(graph, backend, 6, restored);
    CHECK(restored.lineStarts().size() == 2);
    CHECK(restored.lineStarts()[1] == 1);
    CHECK(restored.pageCount() == 2);
    CHECK(restored.lineCursor() == 1);
    CHECK(restored.page() == 1);
}

TEST(line_events_absent_keeps_legacy_behavior) {
    Graph graph = MakeChoiceChain({
        "{\"audio\":{\"seList\":[{\"assetId\":\"se_node\","
        "\"trigger\":{\"mode\":\"immediate\"}}]},"
        "\"dialogue\":{\"text\":\"aaa\\nbbb\"}}",
        "{\"dialogue\":{\"text\":\"end\"}}"});
    PlayRecord plays;
    Stage stage(StageLayout{30, 1, 1}, FixedMeasure, nullptr, RecordPlay, &plays);
    CHECK(stage.load(graph));
    const std::vector<presentation::LineEventView> &events =
        stage.content().dialogue.line_events;
    CHECK(events.empty());
    CHECK(plays.ids.size() == 1);
    CHECK(plays.ids[0] == "se_node");
    CHECK(stage.lineCursor() == 0);
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_01");
    CHECK(stage.page() == 1);
    CHECK(stage.lineCursor() == 1);
    CHECK(plays.ids.size() == 1);
}

TEST(line_events_fire_only_on_declared_line) {
    Graph graph = MakeChoiceChain({
        "{\"dialogue\":{\"text\":\"one\\ntwo\\nthree\",\"lineEvents\":["
        "{\"line\":1,\"audio\":{\"seList\":[{\"assetId\":\"se_line1\","
        "\"trigger\":{\"mode\":\"immediate\"}}]}}]}}",
        "{\"dialogue\":{\"text\":\"end\"}}"});
    PlayRecord plays;
    Stage stage(StageLayout{60, 1, 1}, FixedMeasure, nullptr, RecordPlay, &plays);
    CHECK(stage.load(graph));
    const std::vector<presentation::LineEventView> &events =
        stage.content().dialogue.line_events;
    CHECK(events.size() == 1);
    CHECK(events[0].line == 1);
    CHECK(events[0].se_list.size() == 1);
    CHECK(events[0].se_list[0].line == 1);
    CHECK(events[0].se_list[0].asset_id == "se_line1");
    // 载入只触发第 0 行 / 节点级；第 1 行的 immediate 不提前播
    CHECK(plays.ids.empty());
    CHECK(stage.lineCursor() == 0);

    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.lineCursor() == 1);
    CHECK(plays.ids.size() == 1);
    CHECK(plays.ids[0] == "se_line1");

    // 同节点继续推进到第 2 行，不得重播第 1 行事件
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.lineCursor() == 2);
    CHECK(plays.ids.size() == 1);
}

TEST(line_events_after_ms_resets_on_line_enter) {
    Graph graph = MakeChoiceChain({
        "{\"dialogue\":{\"text\":\"aaa\\nbbb\",\"lineEvents\":["
        "{\"line\":1,\"audio\":{\"seList\":[{\"assetId\":\"se_timer\","
        "\"trigger\":{\"mode\":\"after_ms\",\"afterMs\":100}}]}}]}}",
        "{\"dialogue\":{\"text\":\"end\"}}"});
    PlayRecord plays;
    Stage stage(StageLayout{30, 1, 1}, FixedMeasure, nullptr, RecordPlay, &plays);
    CHECK(stage.load(graph));
    CHECK(plays.ids.empty());

    // 第 0 行等待 60ms：定时基准已走过 60，但第 1 行 cue 不参与
    stage.advanceTime(60);
    CHECK(plays.ids.empty());

    // 进入第 1 行必须重置 elapsed_ms_，而不是沿用之前的 60ms
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.lineCursor() == 1);
    stage.advanceTime(60);
    CHECK(plays.ids.empty());
    stage.advanceTime(50);
    CHECK(plays.ids.size() == 1);
    CHECK(plays.ids[0] == "se_timer");
    stage.advanceTime(1000);
    CHECK(plays.ids.size() == 1);
}

TEST(line_events_voice_bgm_cg_fire_on_line_entry) {
    Graph graph = MakeChoiceChain({
        "{\"dialogue\":{\"text\":\"one\\ntwo\\nthree\\nfour\",\"lineEvents\":["
        "{\"line\":0,\"audio\":{\"bgm\":{\"policy\":\"play\","
        "\"assetId\":\"bgm_0\",\"fadeMs\":10}},"
        "\"scene\":{\"cg\":{\"assetId\":\"cg_0\"}}},"
        "{\"line\":1,\"audio\":{\"bgm\":{\"policy\":\"stop\"},"
        "\"voice\":{\"assetId\":\"voice_1\",\"interruptPrevious\":false}},"
        "\"scene\":{\"cg\":{\"assetId\":\"cg_1\"}}},"
        "{\"line\":2,\"audio\":{\"bgm\":{\"policy\":\"continue\"},"
        "\"voice\":{\"assetId\":\"voice_2\"}},"
        "\"scene\":{\"cg\":{\"assetId\":\"cg_2\"}}},"
        "{\"line\":3,\"audio\":{\"bgm\":{\"policy\":\"mystery\"}},"
        "\"scene\":{\"cg\":{\"assetId\":\"cg_3\"}}}]}}",
        "{\"dialogue\":{\"text\":\"end\"}}"});
    BgmRecord bgm;
    VoiceRecord voice;
    PlayRecord plays;
    Stage stage(StageLayout{100, 1, 1}, FixedMeasure, nullptr, RecordPlay, &plays,
                RecordBgm, &bgm, RecordVoice, &voice);
    CHECK(stage.load(graph));
    CHECK(bgm.events.size() == 1 && bgm.events[0] == "+bgm_0");
    CHECK(voice.count == 0);
    CHECK(stage.presentation().cg_asset_id == "cg_0");

    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.lineCursor() == 1);
    CHECK(bgm.events.size() == 2 && bgm.events[1] == "-");
    CHECK(voice.count == 1);
    CHECK(voice.asset == "voice_1");
    CHECK(!voice.interrupt);
    CHECK(stage.presentation().cg_asset_id == "cg_1");

    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.lineCursor() == 2);
    // continue 不重发 BGM；voice 按默认 interrupt_previous=true 播放
    CHECK(bgm.events.size() == 2);
    CHECK(voice.count == 2);
    CHECK(voice.asset == "voice_2");
    CHECK(voice.interrupt);
    CHECK(stage.presentation().cg_asset_id == "cg_2");

    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.lineCursor() == 3);
    // 未知 policy 不播放；没有 voice 的行不重播上一条语音
    CHECK(bgm.events.size() == 2);
    CHECK(voice.count == 2);
    CHECK(stage.presentation().cg_asset_id == "cg_3");
}

TEST(line_events_restore_applies_cg_without_audio) {
    Graph graph = MakeChoiceChain({
        "{\"dialogue\":{\"text\":\"aaa\\nbbb\",\"lineEvents\":["
        "{\"line\":0,\"audio\":{\"bgm\":{\"policy\":\"play\","
        "\"assetId\":\"bgm_0\"},\"voice\":{\"assetId\":\"voice_0\"}},"
        "\"scene\":{\"cg\":{\"assetId\":\"cg_0\"}}},"
        "{\"line\":1,\"audio\":{\"bgm\":{\"policy\":\"play\","
        "\"assetId\":\"bgm_1\"},\"voice\":{\"assetId\":\"voice_1\"}},"
        "\"scene\":{\"cg\":{\"assetId\":\"cg_1\"}}}]}}",
        "{\"dialogue\":{\"text\":\"end\"}}"});
    RoundtripSaveBackend backend;
    {
        PlayRecord plays;
        BgmRecord bgm;
        VoiceRecord voice;
        Stage play(StageLayout{30, 1, 1}, FixedMeasure, nullptr, RecordPlay, &plays,
                   RecordBgm, &bgm, RecordVoice, &voice);
        CHECK(play.load(graph));
        CHECK(play.handle(StageInput::Advance));
        CHECK(play.lineCursor() == 1);
        CHECK(play.presentation().cg_asset_id == "cg_1");
        CHECK(CommitSlotSave(backend, 7, play.session()) == Status::Ok);
    }

    PlayRecord restored_plays;
    BgmRecord restored_bgm;
    VoiceRecord restored_voice;
    Stage restored(StageLayout{30, 1, 1}, FixedMeasure, nullptr,
                   RecordPlay, &restored_plays, RecordBgm, &restored_bgm,
                   RecordVoice, &restored_voice);
    LoadThenRestore(graph, backend, 7, restored);
    CHECK(restored.lineCursor() == 1);
    // 恢复帧的 CG 必须正确，但所有音频回调保持静默
    CHECK(restored.presentation().cg_asset_id == "cg_1");
    CHECK(restored_plays.ids.empty());
    CHECK(restored_bgm.events.empty());
    CHECK(restored_voice.count == 0);
    restored.advanceTime(10000);
    restored.revealChars(999);
    CHECK(restored_plays.ids.empty());
    CHECK(restored_bgm.events.empty());
    CHECK(restored_voice.count == 0);
}

// 回归：line 0 声明的 CG 是持续视觉字段，正常推进会保留到后续无声明行。
// 读档恢复必须复现同样的累积结果，而不是只应用游标所在行的声明。
TEST(line_events_restore_replays_persistent_cg_before_cursor) {
    Graph graph = MakeChoiceChain({
        "{\"dialogue\":{\"text\":\"aaa\\nbbb\\nccc\",\"lineEvents\":["
        "{\"line\":0,\"scene\":{\"cg\":{\"assetId\":\"cg_0\"}}}]}}",
        "{\"dialogue\":{\"text\":\"end\"}}"});
    RoundtripSaveBackend backend;
    {
        PlayRecord plays;
        BgmRecord bgm;
        VoiceRecord voice;
        Stage play(StageLayout{30, 1, 1}, FixedMeasure, nullptr, RecordPlay, &plays,
                   RecordBgm, &bgm, RecordVoice, &voice);
        CHECK(play.load(graph));
        CHECK(play.presentation().cg_asset_id == "cg_0");
        CHECK(play.handle(StageInput::Advance));
        CHECK(play.lineCursor() == 1);
        CHECK(play.presentation().cg_asset_id == "cg_0");
        CHECK(play.handle(StageInput::Advance));
        CHECK(play.lineCursor() == 2);
        CHECK(play.presentation().cg_asset_id == "cg_0");
        CHECK(CommitSlotSave(backend, 8, play.session()) == Status::Ok);
    }

    PlayRecord restored_plays;
    BgmRecord restored_bgm;
    VoiceRecord restored_voice;
    Stage restored(StageLayout{30, 1, 1}, FixedMeasure, nullptr,
                   RecordPlay, &restored_plays, RecordBgm, &restored_bgm,
                   RecordVoice, &restored_voice);
    LoadThenRestore(graph, backend, 8, restored);
    CHECK(restored.lineCursor() == 2);
    // 回归点：游标 2 无 CG 声明，但 line 0 的持续 CG 必须在恢复帧重建
    CHECK(restored.presentation().cg_asset_id == "cg_0");
    CHECK(restored_plays.ids.empty());
    CHECK(restored_bgm.events.empty());
    CHECK(restored_voice.count == 0);
}

// 覆盖两点：后行 CG 覆盖前行；游标之后的 CG 不得提前应用。
TEST(line_events_restore_cg_uses_latest_at_or_before_cursor) {
    Graph graph = MakeChoiceChain({
        "{\"dialogue\":{\"text\":\"one\\ntwo\\nthree\",\"lineEvents\":["
        "{\"line\":0,\"scene\":{\"cg\":{\"assetId\":\"cg_0\"}}},"
        "{\"line\":2,\"scene\":{\"cg\":{\"assetId\":\"cg_2\"}}}]}}",
        "{\"dialogue\":{\"text\":\"end\"}}"});
    RoundtripSaveBackend backend;
    {
        PlayRecord plays;
        Stage play(StageLayout{30, 1, 1}, FixedMeasure, nullptr, RecordPlay, &plays);
        CHECK(play.load(graph));
        CHECK(play.handle(StageInput::Advance));
        CHECK(play.lineCursor() == 1);
        // 游标 1 仍在 line 0 的 CG 下，line 2 的 CG 尚未触发
        CHECK(play.presentation().cg_asset_id == "cg_0");
        CHECK(CommitSlotSave(backend, 9, play.session()) == Status::Ok);
    }
    {
        PlayRecord restored_plays;
        Stage restored(StageLayout{30, 1, 1}, FixedMeasure, nullptr,
                       RecordPlay, &restored_plays);
        LoadThenRestore(graph, backend, 9, restored);
        CHECK(restored.lineCursor() == 1);
        CHECK(restored.presentation().cg_asset_id == "cg_0");
    }

    // 推进到 line 2 后重新存档：恢复应取游标处最新的 CG
    RoundtripSaveBackend backend2;
    {
        PlayRecord plays;
        Stage play(StageLayout{30, 1, 1}, FixedMeasure, nullptr, RecordPlay, &plays);
        CHECK(play.load(graph));
        CHECK(play.handle(StageInput::Advance));
        CHECK(play.handle(StageInput::Advance));
        CHECK(play.lineCursor() == 2);
        CHECK(play.presentation().cg_asset_id == "cg_2");
        CHECK(CommitSlotSave(backend2, 10, play.session()) == Status::Ok);
    }
    PlayRecord restored_plays;
    Stage restored(StageLayout{30, 1, 1}, FixedMeasure, nullptr,
                   RecordPlay, &restored_plays);
    LoadThenRestore(graph, backend2, 10, restored);
    CHECK(restored.lineCursor() == 2);
    CHECK(restored.presentation().cg_asset_id == "cg_2");
}

// lineEvents 乱序书写时，恢复仍按「行号升序、同行声明序」判定最后生效的 CG，
// 与逐行推进的最终画面一致，而不取决于 JSON 里的排列顺序。
TEST(line_events_restore_cg_ignores_declaration_order) {
    Graph graph = MakeChoiceChain({
        "{\"dialogue\":{\"text\":\"one\\ntwo\\nthree\",\"lineEvents\":["
        "{\"line\":2,\"scene\":{\"cg\":{\"assetId\":\"cg_2\"}}},"
        "{\"line\":0,\"scene\":{\"cg\":{\"assetId\":\"cg_0\"}}}]}}",
        "{\"dialogue\":{\"text\":\"end\"}}"});
    RoundtripSaveBackend backend;
    {
        PlayRecord plays;
        Stage play(StageLayout{30, 1, 1}, FixedMeasure, nullptr, RecordPlay, &plays);
        CHECK(play.load(graph));
        // 正常推进：line 0 设置 cg_0 并持续；line 2 尚未进入
        CHECK(play.presentation().cg_asset_id == "cg_0");
        CHECK(play.handle(StageInput::Advance));
        CHECK(play.lineCursor() == 1);
        CHECK(play.presentation().cg_asset_id == "cg_0");
        CHECK(CommitSlotSave(backend, 11, play.session()) == Status::Ok);
    }
    {
        PlayRecord restored_plays;
        Stage restored(StageLayout{30, 1, 1}, FixedMeasure, nullptr,
                       RecordPlay, &restored_plays);
        LoadThenRestore(graph, backend, 11, restored);
        CHECK(restored.lineCursor() == 1);
        // 尽管 cg_2 先声明，游标 1 处它尚未生效，必须是 cg_0
        CHECK(restored.presentation().cg_asset_id == "cg_0");
    }
    RoundtripSaveBackend backend2;
    {
        PlayRecord plays;
        Stage play(StageLayout{30, 1, 1}, FixedMeasure, nullptr, RecordPlay, &plays);
        CHECK(play.load(graph));
        CHECK(play.handle(StageInput::Advance));
        CHECK(play.handle(StageInput::Advance));
        CHECK(play.lineCursor() == 2);
        CHECK(play.presentation().cg_asset_id == "cg_2");
        CHECK(CommitSlotSave(backend2, 12, play.session()) == Status::Ok);
    }
    PlayRecord restored_plays;
    Stage restored(StageLayout{30, 1, 1}, FixedMeasure, nullptr,
                   RecordPlay, &restored_plays);
    LoadThenRestore(graph, backend2, 12, restored);
    CHECK(restored.lineCursor() == 2);
    CHECK(restored.presentation().cg_asset_id == "cg_2");
}

TEST(node_after_ms_survives_page_advance_without_line_events) {
    Graph graph = MakeChoiceChain({
        "{\"audio\":{\"seList\":[{\"assetId\":\"se_node\","
        "\"trigger\":{\"mode\":\"after_ms\",\"afterMs\":100}}]},"
        "\"dialogue\":{\"text\":\"aaa\\nbbb\"}}",
        "{\"dialogue\":{\"text\":\"end\"}}"});
    PlayRecord plays;
    Stage stage(StageLayout{30, 1, 1}, FixedMeasure, nullptr, RecordPlay, &plays);
    CHECK(stage.load(graph));
    CHECK(stage.content().dialogue.line_events.empty());
    stage.advanceTime(60);
    CHECK(plays.ids.empty());
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.lineCursor() == 1);
    stage.advanceTime(50);
    CHECK(plays.ids.size() == 1 && plays.ids[0] == "se_node");
    stage.advanceTime(1000);
    CHECK(plays.ids.size() == 1);
}
