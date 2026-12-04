// test_stage.cpp —— 平台无关 Stage 的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
#include "test_harness.h"

#include <string>
#include <vector>

#include "core/graph.h"
#include "core/machine.h"
#include "core/types.h"
#include "presentation/content.h"
#include "presentation/stage.h"

namespace {

using presentation::Stage;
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
