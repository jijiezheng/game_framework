// test_typewriter.cpp —— 打字机纯逻辑与文本截断的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
// 必须在 test_stage.cpp 之后 include：复用其匿名 namespace 中的
// MakeStageGraph / FixedMeasure / PlayRecord / RecordPlay。
#include "test_harness.h"

#include "core/graph.h"
#include "presentation/stage.h"
#include "presentation/typewriter.h"

#include <string>
#include <vector>

namespace {

using presentation::PageCharCount;
using presentation::PageCharOffset;
using presentation::Stage;
using presentation::StageInput;
using presentation::StageLayout;
using presentation::Typewriter;
using presentation::VisiblePrefix;

} // namespace

TEST(typewriter_defaults_and_configure) {
    Typewriter t;
    CHECK(t.total == 0);
    CHECK(t.revealed == 0);
    CHECK(t.carry_ms == 0);
    CHECK(t.completed());

    t.configure(5);
    CHECK(t.total == 5);
    CHECK(t.revealed == 0);
    CHECK(t.carry_ms == 0);
    CHECK(!t.completed());
}

TEST(typewriter_advance_thirty_cps) {
    Typewriter t;
    t.configure(10);
    CHECK(t.advance(33) == 1);
    CHECK(t.advance(32) == 0);
    CHECK(t.advance(1) == 1);
    CHECK(t.revealed == 2);
}

TEST(typewriter_advance_clamps_to_total) {
    Typewriter t;
    t.configure(3);
    CHECK(t.advance(1000) == 3);
    CHECK(t.revealed == 3);
    CHECK(t.completed());
    CHECK(t.advance(100) == 0);
    CHECK(t.revealed == 3);
}

TEST(typewriter_reveal_all) {
    Typewriter t;
    t.configure(4);
    t.revealAll();
    CHECK(t.completed());
    CHECK(t.revealed == 4);
    CHECK(t.advance(100) == 0);
}

TEST(typewriter_page_offset_and_count_utf8) {
    const std::vector<std::string> lines = {"你好世界", "abc", "测试"};
    CHECK(PageCharOffset(lines, 0, 2) == 0);
    CHECK(PageCharCount(lines, 0, 2) == 7);
    CHECK(PageCharOffset(lines, 1, 2) == 7);
    CHECK(PageCharCount(lines, 1, 2) == 2);
}

TEST(typewriter_visible_prefix_multibyte) {
    const std::vector<std::string> lines = {"你好世界", "abc", "测试"};
    const std::vector<std::string> partial = VisiblePrefix(lines, 5);
    CHECK(partial.size() == 3);
    if (partial.size() == 3) {
        CHECK(partial[0] == "你好世界");
        CHECK(partial[1] == "a");
        CHECK(partial[2] == "");
    }

    const std::vector<std::string> full = VisiblePrefix(lines, 9);
    CHECK(full.size() == 3);
    if (full.size() == 3) {
        CHECK(full[0] == "你好世界");
        CHECK(full[1] == "abc");
        CHECK(full[2] == "测试");
    }
}

TEST(typewriter_char_index_zero_counts_as_first) {
    Graph graph = MakeStageGraph(
        "{\"dialogue\":{\"text\":\"abcdef\"},"
        "\"audio\":{\"seList\":["
        "{\"assetId\":\"se_zero\",\"onSkipPolicy\":\"play_all\","
        "\"trigger\":{\"mode\":\"at_char\",\"charIndex\":0}},"
        "{\"assetId\":\"se_one\",\"onSkipPolicy\":\"play_all\","
        "\"trigger\":{\"mode\":\"at_char\",\"charIndex\":1}}]}}");
    PlayRecord plays;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays);

    CHECK(stage.load(graph));
    CHECK(plays.ids.empty());
    // 作者约定：charIndex 从 1 起；写 0 与写 1 一样，在显示第 1 个字符时触发。
    // 生产路径只会在 revealed >= 1 时调 revealChars，不会以 0 调用。
    stage.revealChars(1);
    CHECK(plays.ids.size() == 2);
    CHECK(plays.ids[0] == "se_zero");
    CHECK(plays.ids[1] == "se_one");
    stage.revealChars(2);
    CHECK(plays.ids.size() == 2);
}

TEST(typewriter_page_local_reveal_keeps_later_cues_silent) {
    // 30 个 ASCII 字符，FixedMeasure 按字节数 * 10 计宽：每行 14 字符，共 3 行。
    // page_size=1 时 pageCount=3，每页 14 / 14 / 2 字符。
    const std::string text(30, 'a');
    const std::string content = std::string("{\"dialogue\":{\"text\":\"") + text +
        "\"},\"audio\":{\"seList\":["
        "{\"assetId\":\"se_later\",\"onSkipPolicy\":\"play_all\","
        "\"trigger\":{\"mode\":\"at_char\",\"charIndex\":20}}]}}";
    Graph graph = MakeStageGraph(content);
    PlayRecord plays;
    Stage stage(StageLayout{140, 1, 1}, FixedMeasure, nullptr, RecordPlay, &plays);

    CHECK(stage.load(graph));
    const std::vector<std::string> &lines = stage.displayLines();
    CHECK(lines.size() == 3);
    CHECK(stage.pageSize() == 1);
    CHECK(stage.pageCount() == 3);
    CHECK(PageCharOffset(lines, 0, 1) == 0);
    CHECK(PageCharCount(lines, 0, 1) == 14);

    // ① 只全显本页（全局 14）：后续页的 at_char:20 不得提前补播
    stage.revealChars(PageCharOffset(lines, 0, 1) + PageCharCount(lines, 0, 1));
    CHECK(plays.ids.empty());

    // ② 翻到第 1 页
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.page() == 1);
    CHECK(PageCharOffset(lines, 1, 1) == 14);
    CHECK(PageCharCount(lines, 1, 1) == 14);

    // ③ 全显第 1 页（全局 28）：at_char:20 触发一次
    stage.revealChars(PageCharOffset(lines, 1, 1) + PageCharCount(lines, 1, 1));
    CHECK(plays.ids.size() == 1);
    CHECK(plays.ids[0] == "se_later");
}
