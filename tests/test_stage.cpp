// test_stage.cpp —— 平台无关 Stage 的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
#include "test_harness.h"

#include <string>
#include <vector>

#include "core/diag.h"
#include "core/graph.h"
#include "core/machine.h"
#include "core/manager.h"
#include "core/types.h"
#include "gamepack/game_pack.h"
#include "platform/filesystem_provider.h"
#include "presentation/content.h"
#include "presentation/stage.h"

namespace {

using presentation::Stage;
using presentation::StageInput;
using presentation::StageLayout;

// 构造只含一个 presentation 节点 + 一个 terminal 节点的图。
// content_obj 必须是合法 JSON 对象文本（如 "{\"dialogue\":{\"text\":\"...\"}}"），
// 作为 S_01.content 内嵌；entry=S_01，fallback_target_id=S_END，
// auto 边 e_1: S_01 -> S_END，S_END kind=terminal / ending_id="END_FIXTURE"。
Graph MakeStageGraph(const std::string &content_obj) {
    nlohmann::json doc;
    doc["version"] = "3.1";
    doc["entry_node_id"] = "S_01";
    doc["global_fallback_target_id"] = "S_END";

    nlohmann::json first = nlohmann::json::object();
    first["id"] = "S_01";
    first["kind"] = "presentation";
    first["content"] = nlohmann::json::parse(content_obj);
    first["fallback_target_id"] = "S_END";

    nlohmann::json terminal = nlohmann::json::object();
    terminal["id"] = "S_END";
    terminal["kind"] = "terminal";
    terminal["ending_id"] = "END_FIXTURE";

    doc["nodes"] = nlohmann::json::array({first, terminal});

    nlohmann::json edge = nlohmann::json::object();
    edge["id"] = "e_1";
    edge["source_id"] = "S_01";
    edge["target_id"] = "S_END";
    edge["mode"] = "auto";
    doc["edges"] = nlohmann::json::array({edge});

    Graph graph;
    CHECK(LoadGraph(doc.dump(), graph) == Status::Ok);
    return graph;
}

// 构造链式图 S_01 -> S_02 -> ... -> S_END；每条边 mode=choice，
// 使每个 presentation 节点挂起 NeedChoice，可用 handle(Advance) 逐个推进。
// contents[i] 是第 i 个 presentation 节点的 content JSON 对象文本。
Graph MakeChoiceChain(const std::vector<std::string> &contents) {
    nlohmann::json doc;
    doc["version"] = "3.1";
    doc["entry_node_id"] = "S_01";
    doc["global_fallback_target_id"] = "S_END";

    nlohmann::json nodes = nlohmann::json::array();
    for (size_t i = 0; i < contents.size(); ++i) {
        nlohmann::json node = nlohmann::json::object();
        const std::string id = "S_" + std::string(i + 1 < 10 ? "0" : "") +
                               std::to_string(i + 1);
        node["id"] = id;
        node["kind"] = "presentation";
        node["content"] = nlohmann::json::parse(contents[i]);
        node["fallback_target_id"] = "S_END";
        nodes.push_back(node);
    }
    nlohmann::json terminal = nlohmann::json::object();
    terminal["id"] = "S_END";
    terminal["kind"] = "terminal";
    terminal["ending_id"] = "END_CHAIN";
    nodes.push_back(terminal);
    doc["nodes"] = nodes;

    nlohmann::json edges = nlohmann::json::array();
    for (size_t i = 0; i < contents.size(); ++i) {
        nlohmann::json edge = nlohmann::json::object();
        const std::string src = "S_" + std::string(i + 1 < 10 ? "0" : "") +
                                std::to_string(i + 1);
        const std::string dst = (i + 1 < contents.size())
            ? "S_" + std::string(i + 2 < 10 ? "0" : "") + std::to_string(i + 2)
            : "S_END";
        edge["id"] = "e_" + std::to_string(i + 1);
        edge["source_id"] = src;
        edge["target_id"] = dst;
        edge["mode"] = "choice";
        edge["label"] = std::to_string(i + 1);
        edges.push_back(edge);
    }
    doc["edges"] = edges;

    Graph graph;
    CHECK(LoadGraph(doc.dump(), graph) == Status::Ok);
    return graph;
}

// 固定字宽回调：UTF-8 字符串按字节数 * 10 返回像素宽（测试文本全 ASCII）
int FixedMeasure(const std::string &text, void *) {
    return static_cast<int>(text.size()) * 10;
}

// 恒返回 0 的回调：验证折行不会死循环
int ZeroMeasure(const std::string &, void *) {
    return 0;
}

struct PlayRecord {
    std::vector<std::string> ids;
};

void RecordPlay(const std::string &asset_id, double, void *context) {
    static_cast<PlayRecord *>(context)->ids.push_back(asset_id);
}

void NoPlay(const std::string &, double, void *) {}

// BGM 播放记录：play=true 记录 "+"+asset，play=false 记录 "-"+asset
struct BgmRecord {
    std::vector<std::string> events;
};

void RecordBgm(const std::string &asset, bool play, int, bool, void *ctx) {
    static_cast<BgmRecord *>(ctx)->events.push_back(
        std::string(play ? "+" : "-") + asset);
}

// 语音 / 停音记录：静默推进不得触发任何一路。
// 名字带 Skip 前缀：所有 test .cpp 编入同一 TU，避免与其它文件的同名 helper 冲突。
struct SkipVoiceRecord {
    std::vector<std::string> ids;
    int interrupts = 0;
};

void RecordSkipVoice(const std::string &asset, bool interrupt_previous, void *ctx) {
    SkipVoiceRecord *record = static_cast<SkipVoiceRecord *>(ctx);
    record->ids.push_back(asset);
    if (interrupt_previous) {
        ++record->interrupts;
    }
}

struct SkipStopRecord {
    int count = 0;
};

void RecordSkipStop(void *ctx) {
    ++static_cast<SkipStopRecord *>(ctx)->count;
}

// 把 MakeChoiceChain 的前 n-1 条 choice 边改成 auto：
// 入口链处于 NeedAdvance，末节点仍保留 choice 边作为静默推进的落点。
void MakeAutoPrefix(Graph &graph) {
    for (size_t i = 0; i + 1 < graph.edges.size(); ++i) {
        graph.edges[i].mode = "auto";
    }
}

// 恢复场景共用 helper：三节点 choice 链已 load，推进到 S_03 沿途记录检查点，
// 再回溯到步号 1（S_02），把重新推进的结果放进 fixture.step。
struct RestoreFixture {
    RewindStore store;
    StepResult step;
    Status status;

    RestoreFixture() : status(Status::InvalidSessionState) {}
};

RestoreFixture PrepareRestoreStage(Stage &stage) {
    RestoreFixture fixture;
    CHECK(RecordCheckpoint(fixture.store, stage.session().state.history.size(),
                           stage.session().state) == Status::Ok);
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_02");
    CHECK(RecordCheckpoint(fixture.store, stage.session().state.history.size(),
                           stage.session().state) == Status::Ok);
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_03");
    CHECK(RecordCheckpoint(fixture.store, stage.session().state.history.size(),
                           stage.session().state) == Status::Ok);
    fixture.status = RewindToStep(stage.session(), fixture.store, 1, fixture.step);
    return fixture;
}

// 样例包图加载 helper：照抄 tests/test_sample_pack.cpp:17-24 的模式，
// 在文件内自建，不引用其它测试文件匿名 namespace 里的同名 helper。
bool LoadSampleGraphForStage(GamePack &pack, Graph &graph, std::string &error) {
    FilesystemResourceProvider provider;
    if (!LoadGamePack("examples/sample_gamepack", provider, pack, error)) {
        return false;
    }
    return LoadGraphFromPack(pack, provider, graph, error);
}

} // namespace

TEST(stage_load_exposes_first_page) {
    Graph graph = MakeStageGraph(
        "{\"dialogue\":{\"text\":\"0123456789\\nABCDEFGHIJ\\nabcdefghij\"},"
        "\"audio\":{\"seList\":[{\"assetId\":\"se_enter\","
        "\"trigger\":{\"mode\":\"immediate\"}}]}}");
    PlayRecord plays;
    Stage stage(StageLayout{100, 2, 2}, FixedMeasure, nullptr, RecordPlay, &plays);

    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedAdvance);
    CHECK(stage.nodeId() == "S_01");
    CHECK(stage.displayLines().size() == 3);
    CHECK(stage.pageCount() == 2);
    CHECK(stage.page() == 0);
    CHECK(plays.ids.size() == 1);
    CHECK(plays.ids[0] == "se_enter");
}

TEST(stage_wrap_uses_callback_and_keeps_newlines) {
    Graph graph = MakeStageGraph(
        "{\"dialogue\":{\"text\":\"0123456789012345678901234\\nshort\"}}");
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);

    CHECK(stage.load(graph));
    const std::vector<std::string> &lines = stage.displayLines();
    CHECK(lines.size() == 4);
    for (size_t i = 0; i < lines.size(); ++i) {
        CHECK(lines[i].size() <= 10);
    }
    if (lines.size() == 4) {
        CHECK(lines[0] == "0123456789");
        CHECK(lines[1] == "0123456789");
        CHECK(lines[2] == "01234");
        CHECK(lines[3] == "short");
    }
}

TEST(stage_bad_content_is_safe) {
    Graph graph = MakeStageGraph("{\"unknown\":{\"foo\":1}}");
    Stage stage(StageLayout{100, 2, 2}, FixedMeasure, nullptr, NoPlay, nullptr);

    CHECK(stage.load(graph));
    CHECK(stage.content().valid);
    CHECK(stage.content().dialogue.text.empty());
    CHECK(stage.displayLines().empty());
    CHECK(stage.pageCount() == 1);
}

TEST(stage_empty_text_has_one_page) {
    Graph graph = MakeStageGraph("{\"dialogue\":{\"text\":\"\"}}");
    Stage stage(StageLayout{100, 2, 2}, FixedMeasure, nullptr, NoPlay, nullptr);

    CHECK(stage.load(graph));
    CHECK(stage.displayLines().empty());
    CHECK(stage.page() == 0);
    CHECK(stage.pageCount() == 1);
}

TEST(stage_zero_width_measure_terminates) {
    Graph graph = MakeStageGraph("{\"dialogue\":{\"text\":\"abcde\"}}");
    Stage stage(StageLayout{100, 2, 2}, ZeroMeasure, nullptr, NoPlay, nullptr);

    CHECK(stage.load(graph));
    CHECK(stage.displayLines().size() == 5);
}

TEST(stage_advance_pages_then_steps_core) {
    Graph graph = MakeStageGraph(
        "{\"dialogue\":{\"text\":\"0123456789\\nABCDEFGHIJ\\nabcdefghij\"}}");
    Stage stage(StageLayout{100, 2, 2}, FixedMeasure, nullptr, NoPlay, nullptr);

    CHECK(stage.load(graph));
    CHECK(stage.pageCount() == 2);
    CHECK(stage.page() == 0);

    // 未到末页只翻页，不提交核心
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.page() == 1);
    CHECK(stage.kind() == StepResult::Kind::NeedAdvance);
    CHECK(stage.nodeId() == "S_01");

    // 末页再推进才结算终局
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.kind() == StepResult::Kind::Ended);
    CHECK(stage.endingId() == "END_FIXTURE");
}

TEST(stage_skip_to_end_does_not_advance) {
    Graph graph = MakeStageGraph(
        "{\"dialogue\":{\"text\":\"0123456789\\nABCDEFGHIJ\\nabcdefghij\"}}");
    Stage stage(StageLayout{100, 2, 2}, FixedMeasure, nullptr, NoPlay, nullptr);

    CHECK(stage.load(graph));
    CHECK(stage.pageCount() == 2);

    CHECK(stage.handle(StageInput::SkipToEnd));
    CHECK(stage.page() == stage.pageCount() - 1);
    CHECK(stage.kind() == StepResult::Kind::NeedAdvance);
    CHECK(stage.nodeId() == "S_01");
}

TEST(stage_terminal_input_exit) {
    Graph graph = MakeStageGraph("{\"dialogue\":{\"text\":\"one\"}}");
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);

    CHECK(stage.load(graph));
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.kind() == StepResult::Kind::Ended);
    CHECK(stage.finished() == false);

    // 终态只接受 Dismiss
    CHECK(!stage.handle(StageInput::Advance));
    CHECK(!stage.handle(StageInput::ChoiceDown));
    CHECK(!stage.handle(StageInput::SkipToEnd));
    CHECK(stage.finished() == false);
    CHECK(stage.kind() == StepResult::Kind::Ended);

    CHECK(stage.handle(StageInput::Dismiss));
    CHECK(stage.finished() == true);
}

TEST(stage_error_state_ignores_non_dismiss) {
    // 不经 LoadGraph：入口节点不存在且 nodes 为空
    Graph graph;
    graph.entry_node_id = "NO_SUCH_NODE";
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);

    CHECK(!stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::Error);
    CHECK(!stage.error().empty());
    CHECK(stage.finished() == false);

    CHECK(!stage.handle(StageInput::ChoiceUp));
    CHECK(!stage.handle(StageInput::Advance));
    CHECK(!stage.handle(StageInput::SkipToEnd));
    CHECK(stage.finished() == false);
    CHECK(stage.kind() == StepResult::Kind::Error);

    CHECK(stage.handle(StageInput::Dismiss));
    CHECK(stage.finished() == true);
}

TEST(stage_choice_navigation_and_locked_submission_is_noop) {
    GamePack pack;
    Graph graph;
    std::string error;
    const bool loaded = LoadSampleGraphForStage(pack, graph, error);
    CHECK(loaded);
    if (!loaded) {
        CHECK(!error.empty());
        return;
    }
    Stage stage(StageLayout{}, FixedMeasure, nullptr, NoPlay, nullptr);

    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedAdvance);
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(stage.nodeId() == "SMP_CHOICE");

    const std::vector<ChoiceView> &choices = stage.choices();
    CHECK(choices.size() == 2);
    if (choices.size() == 2) {
        // 按 priority 降序：take(2) 在前且可选，lock(1) 在后且锁定
        CHECK(choices[0].edge_id == "e_sample_take");
        CHECK(choices[0].selectable);
        CHECK(choices[1].edge_id == "e_sample_lock");
        CHECK(!choices[1].selectable);
    }
    CHECK(stage.choiceIndex() == 0);

    CHECK(stage.handle(StageInput::ChoiceDown));
    CHECK(stage.choiceIndex() == 1);

    // 锁定项：Advance 返回 true 但不提交到核心（Task 1 fix round 1）
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(stage.nodeId() == "SMP_CHOICE");
    CHECK(stage.error().empty());

    CHECK(stage.handle(StageInput::ChoiceUp));
    CHECK(stage.choiceIndex() == 0);
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.kind() == StepResult::Kind::NeedAdvance);
    CHECK(stage.nodeId() == "SMP_02");
}

TEST(stage_skip_does_not_replay_cues) {
    Graph graph = MakeStageGraph(
        "{\"dialogue\":{\"text\":\"abcdefghij\"},"
        "\"audio\":{\"seList\":["
        "{\"assetId\":\"se_enter\",\"trigger\":{\"mode\":\"immediate\"}},"
        "{\"assetId\":\"se_char\",\"onSkipPolicy\":\"play_all\","
        "\"trigger\":{\"mode\":\"at_char\",\"charIndex\":3}}]}}");
    PlayRecord plays;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays);

    CHECK(stage.load(graph));
    // 进入节点只触发 immediate；at_char 未显示到该字符
    CHECK(plays.ids.size() == 1);
    CHECK(plays.ids[0] == "se_enter");

    // SkipToEnd 以 skip 模式瞬间全显，不补播 play_all 的 cue
    CHECK(stage.handle(StageInput::SkipToEnd));
    CHECK(plays.ids.size() == 1);
}

TEST(stage_cue_advance_time_fires_after_ms) {
    Graph graph = MakeStageGraph(
        "{\"dialogue\":{\"text\":\"abcdefghij\"},"
        "\"audio\":{\"seList\":["
        "{\"assetId\":\"se_timer\",\"trigger\":{\"mode\":\"after_ms\","
        "\"afterMs\":100}}]}}");
    PlayRecord plays;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays);

    CHECK(stage.load(graph));
    CHECK(plays.ids.empty());

    stage.advanceTime(50);
    CHECK(plays.ids.empty());

    stage.advanceTime(60);
    CHECK(plays.ids.size() == 1);
    CHECK(plays.ids[0] == "se_timer");
}

TEST(stage_snapshot_background_sticky_and_switch) {
    Graph graph = MakeChoiceChain({
        "{\"scene\":{\"background\":{\"assetId\":\"bg_A\"}},\"dialogue\":{\"text\":\"a\"}}",
        "{\"dialogue\":{\"text\":\"b\"}}",
        "{\"scene\":{\"background\":{\"assetId\":\"bg_B\"}},\"dialogue\":{\"text\":\"c\"}}"
    });
    PlayRecord plays;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays);

    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(stage.nodeId() == "S_01");
    CHECK(stage.presentation().background_asset_id == "bg_A");

    // 节点 2 未声明背景：保持 bg_A
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_02");
    CHECK(stage.presentation().background_asset_id == "bg_A");

    // 节点 3 声明新背景：切换为 bg_B
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_03");
    CHECK(stage.presentation().background_asset_id == "bg_B");
}

TEST(stage_snapshot_cg_and_characters_merge) {
    Graph graph = MakeChoiceChain({
        "{\"scene\":{\"cg\":{\"assetId\":\"cg_A\"},"
        "\"characters\":[{\"slot\":\"A\",\"actorId\":\"x\"}]},\"dialogue\":{\"text\":\"a\"}}",
        "{\"scene\":{\"characters\":[{\"slot\":\"B\",\"actorId\":\"y\"}]},"
        "\"dialogue\":{\"text\":\"b\"}}"
    });
    PlayRecord plays;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays);

    CHECK(stage.load(graph));
    CHECK(stage.presentation().cg_asset_id == "cg_A");
    CHECK(stage.presentation().characters.size() == 1);

    // 节点 2 无 cg 声明：cg 保持；角色按 slot 追加，既有顺序不变
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_02");
    CHECK(stage.presentation().cg_asset_id == "cg_A");
    CHECK(stage.presentation().characters.size() == 2);
    if (stage.presentation().characters.size() == 2) {
        CHECK(stage.presentation().characters[0].slot == "A");
        CHECK(stage.presentation().characters[0].actor_id == "x");
        CHECK(stage.presentation().characters[1].slot == "B");
        CHECK(stage.presentation().characters[1].actor_id == "y");
    }
}

TEST(stage_snapshot_bgm_policy_play_continue_stop) {
    Graph graph = MakeChoiceChain({
        "{\"audio\":{\"bgm\":{\"policy\":\"play\",\"assetId\":\"bgm_A\","
        "\"fadeMs\":500,\"loop\":true}},\"dialogue\":{\"text\":\"a\"}}",
        "{\"audio\":{\"bgm\":{\"policy\":\"continue\"}},\"dialogue\":{\"text\":\"b\"}}",
        "{\"audio\":{\"bgm\":{\"policy\":\"stop\"}},\"dialogue\":{\"text\":\"c\"}}"
    });
    PlayRecord plays;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays);

    CHECK(stage.load(graph));
    CHECK(stage.presentation().bgm_active);
    CHECK(stage.presentation().bgm_asset_id == "bgm_A");
    CHECK(stage.presentation().bgm_fade_ms == 500);
    CHECK(stage.presentation().bgm_loop);

    // continue：全部保持
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_02");
    CHECK(stage.presentation().bgm_active);
    CHECK(stage.presentation().bgm_asset_id == "bgm_A");
    CHECK(stage.presentation().bgm_fade_ms == 500);
    CHECK(stage.presentation().bgm_loop);

    // stop：只关 active
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_03");
    CHECK(!stage.presentation().bgm_active);
}

TEST(stage_snapshot_unknown_policy_is_noop) {
    Graph graph = MakeChoiceChain({
        "{\"audio\":{\"bgm\":{\"policy\":\"play\",\"assetId\":\"bgm_A\"}},"
        "\"dialogue\":{\"text\":\"a\"}}",
        "{\"audio\":{\"bgm\":{\"policy\":\"mystery\",\"assetId\":\"bgm_B\"}},"
        "\"dialogue\":{\"text\":\"b\"}}"
    });
    PlayRecord plays;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays);

    CHECK(stage.load(graph));
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_02");
    // 未知 policy 不改任何字段，也不产生错误
    CHECK(stage.presentation().bgm_active);
    CHECK(stage.presentation().bgm_asset_id == "bgm_A");
    CHECK(stage.error().empty());
}

TEST(stage_snapshot_one_shot_events_reset_per_node) {
    Graph graph = MakeChoiceChain({
        "{\"media\":{\"titleCard\":{\"text\":\"T1\",\"durationMs\":800}},"
        "\"audio\":{\"voice\":{\"assetId\":\"v1\",\"actorId\":\"a1\"}},"
        "\"dialogue\":{\"text\":\"a\"}}",
        "{\"dialogue\":{\"text\":\"b\"}}"
    });
    PlayRecord plays;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays);

    CHECK(stage.load(graph));
    CHECK(stage.presentation().title_card.present);
    CHECK(stage.presentation().title_card.text == "T1");
    CHECK(stage.presentation().title_card.duration_ms == 800);
    CHECK(stage.presentation().voice.present);
    CHECK(stage.presentation().voice.asset_id == "v1");
    CHECK(stage.presentation().voice.actor_id == "a1");

    // 节点 2 无 titleCard / voice：一次性字段被清空
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_02");
    CHECK(!stage.presentation().title_card.present);
    CHECK(stage.presentation().title_card.text.empty());
    CHECK(!stage.presentation().voice.present);
    CHECK(stage.presentation().voice.asset_id.empty());
}

TEST(stage_bgm_callback_fires_on_play_and_stop) {
    Graph graph = MakeChoiceChain({
        "{\"audio\":{\"bgm\":{\"policy\":\"play\",\"assetId\":\"bgm_A\","
        "\"fadeMs\":500,\"loop\":true}},\"dialogue\":{\"text\":\"a\"}}",
        "{\"audio\":{\"bgm\":{\"policy\":\"stop\"}},\"dialogue\":{\"text\":\"b\"}}",
        "{\"audio\":{\"bgm\":{\"policy\":\"continue\"}},\"dialogue\":{\"text\":\"c\"}}",
        "{\"audio\":{\"bgm\":{\"policy\":\"play\",\"assetId\":\"bgm_B\","
        "\"fadeMs\":300,\"loop\":false}},\"dialogue\":{\"text\":\"d\"}}",
        "{\"audio\":{\"bgm\":{\"policy\":\"mystery\",\"assetId\":\"bgm_C\"}},"
        "\"dialogue\":{\"text\":\"e\"}}"
    });
    BgmRecord bgm;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr,
                RecordBgm, &bgm);

    CHECK(stage.load(graph));
    CHECK(bgm.events.size() == 1);
    CHECK(bgm.events[0] == "+bgm_A");

    // stop 节点：play=false，asset 为空（节点未声明 assetId）
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_02");
    CHECK(bgm.events.size() == 2);
    CHECK(bgm.events[0] == "+bgm_A");
    CHECK(bgm.events[1] == "-");

    // continue：静默保持，不重发
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_03");
    CHECK(bgm.events.size() == 2);

    // 第二次 play：末尾追加新曲
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_04");
    CHECK(bgm.events.size() == 3);
    CHECK(bgm.events[2] == "+bgm_B");

    // 未知 policy：BGM 回调侧同样不触发（快照保持在 Task 1 中已覆盖）
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_05");
    CHECK(bgm.events.size() == 3);
    CHECK(stage.error().empty());
}

TEST(stage_reveal_chars_triggers_at_char) {
    Graph graph = MakeStageGraph(
        "{\"dialogue\":{\"text\":\"abcdefghij\"},"
        "\"audio\":{\"seList\":["
        "{\"assetId\":\"se_enter\",\"trigger\":{\"mode\":\"immediate\"}},"
        "{\"assetId\":\"se_char\",\"onSkipPolicy\":\"play_all\","
        "\"trigger\":{\"mode\":\"at_char\",\"charIndex\":3}}]}}");
    PlayRecord plays;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays);

    CHECK(stage.load(graph));
    CHECK(plays.ids.size() == 1);
    CHECK(plays.ids[0] == "se_enter");

    stage.revealChars(2);
    CHECK(plays.ids.size() == 1);

    stage.revealChars(3);
    CHECK(plays.ids.size() == 2);
    CHECK(plays.ids[1] == "se_char");

    stage.revealChars(5);
    CHECK(plays.ids.size() == 2);
}

TEST(stage_restore_rebuilds_accumulated_snapshot) {
    // 四节点链：入口 S_01 声明 bg_A，中间节点 S_02 声明 bg_B，
    // 当前目标 S_04 不声明背景。这样「沿完整 history 重演」得到 bg_B，
    // 而错误的「只重演入口 + 当前节点」只会得到入口的 bg_A —— 两者可区分。
    Graph graph = MakeChoiceChain({
        "{\"scene\":{\"background\":{\"assetId\":\"bg_A\"}},"
        "\"dialogue\":{\"text\":\"a\"}}",
        "{\"scene\":{\"background\":{\"assetId\":\"bg_B\"}},"
        "\"dialogue\":{\"text\":\"b\"}}",
        "{\"dialogue\":{\"text\":\"c\"}}",
        "{\"dialogue\":{\"text\":\"d\"}}"
    });
    PlayRecord plays;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays);

    CHECK(stage.load(graph));

    // 推进到 S_04，沿途按已消费边数记录检查点（步 0/1/2/3）
    RewindStore store;
    CHECK(RecordCheckpoint(store, stage.session().state.history.size(),
                           stage.session().state) == Status::Ok);
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_02");
    CHECK(RecordCheckpoint(store, stage.session().state.history.size(),
                           stage.session().state) == Status::Ok);
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_03");
    CHECK(RecordCheckpoint(store, stage.session().state.history.size(),
                           stage.session().state) == Status::Ok);
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_04");
    CHECK(stage.presentation().background_asset_id == "bg_B");
    CHECK(RecordCheckpoint(store, stage.session().state.history.size(),
                           stage.session().state) == Status::Ok);

    // 回溯到步号 3：核心重新推进到 S_04，表现层用快照重演恢复沿途状态
    StepResult step;
    CHECK(RewindToStep(stage.session(), store, 3, step) == Status::Ok);
    CHECK(stage.onAfterRestore(step));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(stage.nodeId() == "S_04");
    CHECK(stage.content().dialogue.text == "d");
    // 快照必须是沿途累积值：bg_B 来自中间节点 S_02，而非入口 S_01 或当前 S_04
    CHECK(stage.presentation().background_asset_id == "bg_B");
    CHECK(stage.presentation().node_id == "S_04");
    CHECK(stage.error().empty());
}

TEST(stage_restore_is_silent) {
    Graph graph = MakeChoiceChain({
        "{\"audio\":{\"bgm\":{\"policy\":\"play\",\"assetId\":\"bgm_A\"},"
        "\"seList\":[{\"assetId\":\"se_1\","
        "\"trigger\":{\"mode\":\"immediate\"}}]},\"dialogue\":{\"text\":\"a\"}}",
        "{\"audio\":{\"bgm\":{\"policy\":\"play\",\"assetId\":\"bgm_B\"},"
        "\"seList\":[{\"assetId\":\"se_2\","
        "\"trigger\":{\"mode\":\"immediate\"}},"
        "{\"assetId\":\"se_timer\",\"trigger\":{\"mode\":\"after_ms\","
        "\"afterMs\":100}},"
        "{\"assetId\":\"se_char\","
        "\"trigger\":{\"mode\":\"at_char\",\"charIndex\":3}}]},"
        "\"dialogue\":{\"text\":\"b\"}}",
        "{\"audio\":{\"bgm\":{\"policy\":\"stop\"}},\"dialogue\":{\"text\":\"c\"}}"
    });
    PlayRecord plays;
    BgmRecord bgm;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays,
                RecordBgm, &bgm);

    CHECK(stage.load(graph));
    const RestoreFixture fixture = PrepareRestoreStage(stage);
    CHECK(fixture.status == Status::Ok);
    CHECK(stage.nodeId() == "S_03");

    // 恢复前记录：S_01 immediate + S_02 immediate 两条 SE；
    // BGM 依次为 play(bgm_A)、play(bgm_B)、stop。
    const size_t se_count = plays.ids.size();
    const size_t bgm_count = bgm.events.size();
    CHECK(se_count == 2);
    CHECK(bgm_count == 3);

    CHECK(stage.onAfterRestore(fixture.step));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(stage.nodeId() == "S_02");
    // 静默恢复：不重发 SE / BGM，快照仍按历史累积到 bgm_B
    CHECK(plays.ids.size() == se_count);
    CHECK(bgm.events.size() == bgm_count);
    CHECK(stage.presentation().bgm_asset_id == "bgm_B");

    // cue dispatcher 已全标记：后来的字中 / 定时事件也不得补播
    stage.revealChars(999);
    stage.advanceTime(10000);
    CHECK(plays.ids.size() == se_count);
}

TEST(stage_restore_then_new_cue_can_fire) {
    Graph graph = MakeChoiceChain({
        "{\"dialogue\":{\"text\":\"a\"}}",
        "{\"dialogue\":{\"text\":\"b\"}}",
        "{\"audio\":{\"seList\":[{\"assetId\":\"se_next\","
        "\"trigger\":{\"mode\":\"immediate\"}}]},\"dialogue\":{\"text\":\"c\"}}"
    });
    PlayRecord plays;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays);

    CHECK(stage.load(graph));
    CHECK(plays.ids.empty());
    const RestoreFixture fixture = PrepareRestoreStage(stage);
    CHECK(fixture.status == Status::Ok);
    // 推进到 S_03 时 se_next 已正常触发过一次，记录恢复前次数
    const size_t se_count = plays.ids.size();
    CHECK(se_count == 1);
    CHECK(stage.onAfterRestore(fixture.step));
    CHECK(stage.nodeId() == "S_02");
    CHECK(plays.ids.size() == se_count);

    // 静默只作用于恢复瞬间：再次正常推进到 S_03，新 cue 必须照常触发
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_03");
    CHECK(plays.ids.size() == se_count + 1);
    CHECK(plays.ids.back() == "se_next");
}

TEST(stage_attach_does_not_advance_or_play) {
    Graph graph = MakeChoiceChain({
        "{\"audio\":{\"bgm\":{\"policy\":\"play\",\"assetId\":\"bgm_A\"},"
        "\"seList\":[{\"assetId\":\"se_1\","
        "\"trigger\":{\"mode\":\"immediate\"}}]},\"dialogue\":{\"text\":\"a\"}}"
    });
    PlayRecord plays;
    BgmRecord bgm;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays,
                RecordBgm, &bgm);

    stage.attach(graph);
    // 只接管会话：图指针与默认值就位，核心未被推进
    CHECK(stage.session().graph == &graph);
    CHECK(stage.session().state.history.empty());
    CHECK(stage.session().suspend_kind == SuspendKind::None);
    // 不调用任何播放回调；mStep 仍是默认的 Error 态
    CHECK(plays.ids.empty());
    CHECK(bgm.events.empty());
    CHECK(stage.kind() == StepResult::Kind::Error);
}

TEST(stage_attach_then_restore_is_silent) {
    Graph graph = MakeChoiceChain({
        "{\"scene\":{\"background\":{\"assetId\":\"bg_A\"}},"
        "\"audio\":{\"bgm\":{\"policy\":\"play\",\"assetId\":\"bgm_A\"},"
        "\"seList\":[{\"assetId\":\"se_1\","
        "\"trigger\":{\"mode\":\"immediate\"}}]},\"dialogue\":{\"text\":\"a\"}}",
        "{\"scene\":{\"background\":{\"assetId\":\"bg_B\"}},"
        "\"audio\":{\"bgm\":{\"policy\":\"play\",\"assetId\":\"bgm_B\"},"
        "\"seList\":[{\"assetId\":\"se_2\","
        "\"trigger\":{\"mode\":\"immediate\"}}]},\"dialogue\":{\"text\":\"b\"}}",
        "{\"audio\":{\"bgm\":{\"policy\":\"stop\"}},\"dialogue\":{\"text\":\"c\"}}"
    });
    PlayRecord plays;
    BgmRecord bgm;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays,
                RecordBgm, &bgm);

    // 不经过 load：attach 接管会话后直接驱动核心，Stage 不参与播放
    stage.attach(graph);
    const StepResult first = StepUntilSuspendOrEnd(stage.session());
    CHECK(first.kind == StepResult::Kind::NeedChoice);
    CHECK(first.node_id == "S_01");
    CHECK(plays.ids.empty());
    CHECK(bgm.events.empty());

    RewindStore store;
    CHECK(RecordCheckpoint(store, stage.session().state.history.size(),
                           stage.session().state) == Status::Ok);
    const StepResult second = SubmitPlayerChoice(stage.session(),
                                                 first.choices[0].edge_id);
    CHECK(second.kind == StepResult::Kind::NeedChoice);
    CHECK(RecordCheckpoint(store, stage.session().state.history.size(),
                           stage.session().state) == Status::Ok);
    const StepResult third = SubmitPlayerChoice(stage.session(),
                                                second.choices[0].edge_id);
    CHECK(third.kind == StepResult::Kind::NeedChoice);
    CHECK(RecordCheckpoint(store, stage.session().state.history.size(),
                           stage.session().state) == Status::Ok);

    // 回溯到步 1（S_02），把重新推进的结果交给 Stage 静默恢复
    StepResult step;
    CHECK(RewindToStep(stage.session(), store, 1, step) == Status::Ok);
    CHECK(stage.onAfterRestore(step));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(stage.nodeId() == "S_02");
    CHECK(stage.content().dialogue.text == "b");
    // 快照按历史重演：bg_B 来自 S_02，BGM 同样累积到 bgm_B
    CHECK(stage.presentation().background_asset_id == "bg_B");
    CHECK(stage.presentation().node_id == "S_02");
    CHECK(stage.presentation().bgm_active);
    CHECK(stage.presentation().bgm_asset_id == "bgm_B");
    CHECK(stage.error().empty());

    // attach 与恢复全程零 SE / BGM 回调；恢复后的 cue 也保持静默
    CHECK(plays.ids.empty());
    CHECK(bgm.events.empty());
    stage.revealChars(999);
    stage.advanceTime(10000);
    CHECK(plays.ids.empty());
    CHECK(bgm.events.empty());
}

// ===== 静默推进到选择点（skipToChoice） =====

TEST(stage_skip_to_choice_auto_chain_ends) {
    Graph graph = MakeStageGraph("{\"dialogue\":{\"text\":\"one\"}}");
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);

    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedAdvance);
    CHECK(stage.nodeId() == "S_01");

    const int steps = stage.skipToChoice(64);
    CHECK(steps >= 1);
    CHECK(stage.kind() == StepResult::Kind::Ended);
    CHECK(stage.nodeId() == "S_END");
    CHECK(stage.endingId() == "END_FIXTURE");
    CHECK(stage.error().empty());
}

TEST(stage_skip_to_choice_stops_at_choice_node) {
    Graph graph = MakeChoiceChain({
        "{\"dialogue\":{\"text\":\"FIRST\"}}",
        "{\"dialogue\":{\"text\":\"SECOND\"}}"
    });
    MakeAutoPrefix(graph); // S_01 auto -> S_02；S_02 仍以 choice 边等玩家
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);

    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedAdvance);
    CHECK(stage.nodeId() == "S_01");

    const int steps = stage.skipToChoice(64);
    CHECK(steps == 1);
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(stage.nodeId() == "S_02");
    CHECK(stage.choices().size() == 1);
    CHECK(stage.displayLines().size() == 1);
    if (stage.displayLines().size() == 1) {
        CHECK(stage.displayLines()[0] == "SECOND");
    }
    CHECK(stage.pageSize() == 5);
}

TEST(stage_skip_to_choice_noop_when_already_waiting) {
    Graph graph = MakeChoiceChain({
        "{\"dialogue\":{\"text\":\"FIRST\"}}",
        "{\"dialogue\":{\"text\":\"SECOND\"}}"
    });
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);

    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(stage.nodeId() == "S_01");
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_02");
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);

    const size_t history_before = stage.session().state.history.size();
    CHECK(stage.skipToChoice(64) == 0);
    CHECK(stage.nodeId() == "S_02");
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(stage.session().state.history.size() == history_before);
}

TEST(stage_skip_to_choice_respects_step_cap) {
    Graph graph = MakeChoiceChain({
        "{\"dialogue\":{\"text\":\"a\"}}",
        "{\"dialogue\":{\"text\":\"b\"}}",
        "{\"dialogue\":{\"text\":\"c\"}}",
        "{\"dialogue\":{\"text\":\"d\"}}",
        "{\"dialogue\":{\"text\":\"e\"}}"
    });
    MakeAutoPrefix(graph);
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);

    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedAdvance);
    const size_t history0 = stage.session().state.history.size();

    CHECK(stage.skipToChoice(0) == 0);
    CHECK(stage.nodeId() == "S_01");
    CHECK(stage.session().state.history.size() == history0);

    CHECK(stage.skipToChoice(1) == 1);
    CHECK(stage.nodeId() == "S_02");
    CHECK(stage.kind() == StepResult::Kind::NeedAdvance);
    CHECK(stage.session().state.history.size() == history0 + 1);

    CHECK(stage.skipToChoice(1) == 1);
    CHECK(stage.nodeId() == "S_03");
    CHECK(stage.session().state.history.size() == history0 + 2);

    // 剩余两步到达 S_05 的 choice 挂起点
    CHECK(stage.skipToChoice(64) == 2);
    CHECK(stage.nodeId() == "S_05");
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
}

TEST(stage_skip_to_choice_is_silent) {
    Graph graph = MakeChoiceChain({
        "{\"audio\":{\"bgm\":{\"policy\":\"play\",\"assetId\":\"bgm_A\"},"
        "\"seList\":[{\"assetId\":\"se_A\","
        "\"trigger\":{\"mode\":\"immediate\"}}]},"
        "\"dialogue\":{\"text\":\"a\"}}",
        "{\"scene\":{\"stopSeOnEnter\":true},"
        "\"audio\":{\"bgm\":{\"policy\":\"play\",\"assetId\":\"bgm_B\"},"
        "\"voice\":{\"assetId\":\"voice_B\"},"
        "\"seList\":[{\"assetId\":\"se_B\","
        "\"trigger\":{\"mode\":\"immediate\"}}]},"
        "\"dialogue\":{\"text\":\"b\"}}",
        "{\"audio\":{\"bgm\":{\"policy\":\"play\",\"assetId\":\"bgm_C\"},"
        "\"voice\":{\"assetId\":\"voice_C\"},"
        "\"seList\":[{\"assetId\":\"se_C\","
        "\"trigger\":{\"mode\":\"immediate\"}},"
        "{\"assetId\":\"se_timer\",\"trigger\":{\"mode\":\"after_ms\","
        "\"afterMs\":100}}]},"
        "\"dialogue\":{\"text\":\"c\"}}"
    });
    MakeAutoPrefix(graph);
    PlayRecord plays;
    BgmRecord bgm;
    SkipVoiceRecord voices;
    SkipStopRecord stops;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays,
                RecordBgm, &bgm, RecordSkipVoice, &voices, RecordSkipStop, &stops);

    CHECK(stage.load(graph));
    // load 自身会播放 S_01 的 SE/BGM；清零后再验证静默推进
    CHECK(plays.ids.size() == 1);
    CHECK(plays.ids[0] == "se_A");
    CHECK(bgm.events.size() == 1);
    CHECK(bgm.events[0] == "+bgm_A");
    plays.ids.clear();
    bgm.events.clear();
    voices.ids.clear();
    voices.interrupts = 0;
    stops.count = 0;

    CHECK(stage.skipToChoice(64) == 2);
    CHECK(stage.nodeId() == "S_03");
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(plays.ids.empty());
    CHECK(bgm.events.empty());
    CHECK(voices.ids.empty());
    CHECK(voices.interrupts == 0);
    CHECK(stops.count == 0);
    // 快照按最终节点累积：跨过的 BGM 声明只更新快照，不逐节点重发
    CHECK(stage.presentation().bgm_asset_id == "bgm_C");
    CHECK(stage.presentation().node_id == "S_03");

    // 已跨过节点的 cue 不得在落点 reveal / advanceTime 时补播
    stage.revealChars(999);
    stage.advanceTime(10000);
    CHECK(plays.ids.empty());
    CHECK(bgm.events.empty());
    CHECK(voices.ids.empty());
    CHECK(stops.count == 0);
}

TEST(stage_skip_to_choice_landing_matches_manual_advance) {
    const std::vector<std::string> contents = {
        "{\"scene\":{\"background\":{\"assetId\":\"bg_A\"}},"
        "\"dialogue\":{\"text\":\"first line\\nsecond line\"}}",
        "{\"dialogue\":{\"text\":\"middle\","
        "\"lineEvents\":[{\"line\":0,"
        "\"scene\":{\"cg\":{\"assetId\":\"cg_middle\"}}}]}}",
        "{\"scene\":{\"background\":{\"assetId\":\"bg_C\"}},"
        "\"dialogue\":{\"text\":\"landing\","
        "\"lineEvents\":[{\"line\":0,"
        "\"scene\":{\"cg\":{\"assetId\":\"cg_landing\"}}}]}}"
    };
    Graph skip_graph = MakeChoiceChain(contents);
    Graph manual_graph = MakeChoiceChain(contents);
    MakeAutoPrefix(skip_graph);
    MakeAutoPrefix(manual_graph);
    Stage skipped(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);
    Stage manual(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);

    CHECK(skipped.load(skip_graph));
    CHECK(manual.load(manual_graph));
    CHECK(skipped.skipToChoice(64) == 2);
    CHECK(manual.handle(StageInput::Advance));
    CHECK(manual.handle(StageInput::Advance));

    CHECK(skipped.kind() == manual.kind());
    CHECK(skipped.nodeId() == manual.nodeId());
    CHECK(skipped.nodeId() == "S_03");
    CHECK(skipped.displayLines() == manual.displayLines());
    CHECK(skipped.page() == manual.page());
    CHECK(skipped.pageSize() == manual.pageSize());
    CHECK(skipped.lineCursor() == manual.lineCursor());
    CHECK(skipped.presentation().background_asset_id ==
          manual.presentation().background_asset_id);
    CHECK(skipped.presentation().node_id == manual.presentation().node_id);
    // 行级 CG 不走核心快照：静默路径必须重放落点（含之前节点）的 line-0 CG
    CHECK(skipped.presentation().cg_asset_id ==
          manual.presentation().cg_asset_id);
}

TEST(stage_skip_to_choice_keeps_core_error) {
    Graph graph = MakeStageGraph("{\"dialogue\":{\"text\":\"a\"}}");
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);

    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedAdvance);
    // 破坏 auto 边目标：SubmitAdvance 消费边后 VisitCurrentNode 找不到 S_END
    CHECK(graph.nodes.erase("S_END") == 1);

    const int steps = stage.skipToChoice(64);
    CHECK(steps == 0);
    CHECK(stage.kind() == StepResult::Kind::Error);
    CHECK(!stage.error().empty());
    CHECK(stage.error().find("核心返回错误:") == 0);
    CHECK(stage.finished() == false);
}

// ===== 分帧极速：小批量多次推进跨越远超 64 步的长链 =====

TEST(stage_skip_to_choice_chunked_reaches_distant_choice) {
    // 分帧极速的核心保证：把长链拆成多帧、每帧推一批，累计可跨越任意长度，
    // 不受单次 64 步上限约束，最终仍精确停在 choice 挂起点。
    std::vector<std::string> contents;
    for (int i = 0; i < 140; ++i) {
        contents.push_back("{\"dialogue\":{\"text\":\"L" + std::to_string(i) + "\"}}");
    }
    Graph graph = MakeChoiceChain(contents);
    MakeAutoPrefix(graph); // 前 139 条边为 auto；第 140 节点保留 choice 落点
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);

    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedAdvance);

    // 单帧 64 步不足以到达第 140 节点的 choice：这正是旧实现的失败点。
    CHECK(stage.skipToChoice(64) == 64);
    CHECK(stage.kind() == StepResult::Kind::NeedAdvance);
    CHECK(stage.nodeId() != "S_140");

    // 模拟分帧：每帧推进 16 步，累计直到离开 NeedAdvance。
    int total = 64;
    for (int frame = 0; frame < 20 && stage.kind() == StepResult::Kind::NeedAdvance;
         ++frame) {
        const int advanced = stage.skipToChoice(16);
        CHECK(advanced >= 0);
        total += advanced;
    }
    CHECK(total >= 64);
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(stage.nodeId() == "S_140");
    CHECK(stage.error().empty());
}

// ===== T3：诊断总线绑定与已读节点收集 =====

TEST(stage_set_diagnostic_bus_enables_read_node_collection) {
    Graph graph = MakeChoiceChain({
        "{\"dialogue\":{\"text\":\"a\"}}",
        "{\"dialogue\":{\"text\":\"b\"}}"
    });

    // 宿主在 load 之前绑定：入口节点也必须由 collector 捕获。
    // 该场景独立于下方 load 之后再绑定的旧用例，互不污染订阅集合。
    {
        DiagnosticBus entry_bus;
        ReadNodeCollector reader;
        CHECK(reader.Attach(entry_bus) == Status::Ok);
        Stage prebound(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);
        prebound.setDiagnosticBus(&entry_bus);
        CHECK(prebound.load(graph));
        CHECK(prebound.nodeId() == graph.entry_node_id);
        CHECK(reader.ReadNodes().count(graph.entry_node_id) == 1);
        CHECK(reader.ReadNodes().size() == 1);
        CHECK(reader.Detach() == Status::Ok);
    }

    DiagnosticBus bus;
    ReadNodeCollector collector;
    CHECK(collector.Attach(bus) == Status::Ok);

    // 未绑定总线：即使 collector 已订阅，Stage 也不发 node_entered
    Stage unbound(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(unbound.load(graph));
    CHECK(unbound.nodeId() == "S_01");
    CHECK(collector.ReadNodes().empty());
    CHECK(unbound.handle(StageInput::Advance));
    CHECK(unbound.nodeId() == "S_02");
    CHECK(collector.ReadNodes().empty());

    // load() 内部 attach 仍置空；宿主在 load 之后显式绑定再推进
    Stage bound(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(bound.load(graph));
    CHECK(collector.ReadNodes().empty());
    bound.setDiagnosticBus(&bus);
    CHECK(bound.session().diag == &bus);
    CHECK(bound.handle(StageInput::Advance));
    CHECK(bound.nodeId() == "S_02");
    CHECK(collector.ReadNodes().size() == 1);
    CHECK(collector.ReadNodes().count("S_02") == 1);
    CHECK(collector.ReadNodes().count("S_01") == 0);
    CHECK(collector.Detach() == Status::Ok);
}

TEST(stage_attach_clears_diagnostic_bus_until_rebound) {
    Graph graph = MakeChoiceChain({
        "{\"dialogue\":{\"text\":\"a\"}}",
        "{\"dialogue\":{\"text\":\"b\"}}",
        "{\"dialogue\":{\"text\":\"c\"}}"
    });

    DiagnosticBus bus;
    ReadNodeCollector collector;
    CHECK(collector.Attach(bus) == Status::Ok);

    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(stage.load(graph));
    stage.setDiagnosticBus(&bus);
    CHECK(stage.session().diag == &bus);

    // attach 既有语义不变：重新接管会话时清空诊断总线
    stage.attach(graph);
    CHECK(stage.session().diag == nullptr);
    const StepResult first = StepUntilSuspendOrEnd(stage.session());
    CHECK(first.kind == StepResult::Kind::NeedChoice);
    CHECK(collector.ReadNodes().empty());

    // 宿主重绑后继续推进，后续节点才进入 collector
    stage.setDiagnosticBus(&bus);
    CHECK(stage.session().diag == &bus);
    const StepResult second =
        SubmitPlayerChoice(stage.session(), first.choices[0].edge_id);
    CHECK(second.kind == StepResult::Kind::NeedChoice);
    CHECK(collector.ReadNodes().count("S_02") == 1);
    CHECK(collector.Detach() == Status::Ok);
}
