// test_cursor_se.cpp —— 选项焦点移动音效（光标音）host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
// 接线点固定在 #include "test_line_cursor_restore.cpp" 之后；后续任务（T2/T3）会复用
// 本文件定义的 helper（MakeChoiceFanout / RecordCursorPlay 等），因此不要移动该 include。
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
