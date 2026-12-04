#include "test_harness.h"
#include "presentation/block_lines.h"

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
