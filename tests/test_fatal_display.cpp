// test_fatal_display.cpp —— Fatal 屏无字体诊断显示的纯逻辑单测
//
// shellview.cpp 依赖 SDL，host 不链接；可判定的部分（文案 ASCII 化、折行、
// 点阵字形覆盖）放在平台无关 header，这里用真实代码验证。
#include "test_harness.h"

#include "shell/fatal_display.h"

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

std::string readFatalSource(const char *path) {
    std::ifstream file(path);
    return std::string((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());
}

} // namespace

TEST(fatal_display_maps_missing_manifest_to_ascii) {
    CHECK(shell::ToFatalDisplayText("cannot read manifest.json") ==
          "CANNOT READ MANIFEST.JSON");
}

TEST(fatal_display_maps_chinese_startup_error_to_code) {
    CHECK(shell::ToFatalDisplayText("包索引读取失败") ==
          "E01 PACK INDEX READ FAIL");
}

TEST(fatal_display_replaces_non_ascii_bytes_with_question_marks) {
    CHECK(shell::ToFatalDisplayText(std::string("abc\xE4\xB8\xAD" "def")) ==
          "ABC???DEF");
}

TEST(fatal_display_wraps_diagnostic_at_word_boundary) {
    const std::vector<std::string> lines =
        shell::WrapFatalDisplayText("E03 MANIFEST MISSING", 10);
    CHECK(lines.size() == 3);
    if (lines.size() == 3) {
        CHECK(lines[0] == "E03");
        CHECK(lines[1] == "MANIFEST");
        CHECK(lines[2] == "MISSING");
    }
}

TEST(fatal_display_wraps_long_word_without_dropping_characters) {
    const std::vector<std::string> lines =
        shell::WrapFatalDisplayText("MANIFEST.JSON", 5);
    CHECK(lines.size() == 3);
    if (lines.size() == 3) {
        CHECK(lines[0] == "MANIF");
        CHECK(lines[1] == "EST.J");
        CHECK(lines[2] == "SON");
    }
}

TEST(fatal_display_wraps_word_after_full_hard_split) {
    const std::vector<std::string> lines =
        shell::WrapFatalDisplayText("ABCDE FG", 5);
    CHECK(lines.size() == 2);
    if (lines.size() == 2) {
        CHECK(lines[0] == "ABCDE");
        CHECK(lines[1] == "FG");
    }
}

TEST(fatal_display_glyphs_cover_all_displayable_characters) {
    const std::string chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .:-_/[]!?+#";
    for (size_t i = 0; i < chars.size(); ++i) {
        CHECK(shell::FatalGlyph(chars[i]) != nullptr);
    }
    CHECK(shell::FatalGlyph('a') == nullptr);
}

TEST(fatal_screen_draws_ascii_when_font_missing) {
    // host 无法链接 SDL：用源码形状固定“无字体不再直接 return”的接线契约
    const std::string source = readFatalSource("source/shellview.cpp");
    const std::string::size_type fatal = source.find("void renderFatalScreen");
    CHECK(fatal != std::string::npos);
    CHECK(source.find("FatalGlyph", fatal) != std::string::npos);
    CHECK(source.find("SDL_RenderFillRect", fatal) != std::string::npos);
    CHECK(source.find("ToFatalDisplayText", fatal) != std::string::npos);
}
