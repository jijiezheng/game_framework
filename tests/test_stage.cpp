// test_stage.cpp —— 平台无关 Stage 的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
#include "test_harness.h"

#include <string>
#include <vector>

#include "core/graph.h"
#include "core/machine.h"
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
