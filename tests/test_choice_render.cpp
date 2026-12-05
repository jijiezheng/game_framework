// test_choice_render.cpp —— 平台无关选项渲染纯函数的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
#include "test_harness.h"

#include <cstddef>
#include <limits>
#include <string>
#include <vector>

#include "presentation/choice_render.h"
#include "presentation/content.h"

namespace {

using presentation::ChoiceRect;
using presentation::ContentView;
using presentation::MapRectToScreen;
using presentation::ShowMapChoiceLabel;
using presentation::SystemActionFor;
using presentation::UseMapChoiceRendering;

ContentView makeMapView(const char *style, std::size_t item_count) {
    ContentView view;
    view.interaction.choice_style = style;
    view.menu_map.present = true;
    view.menu_map.items.resize(item_count);
    return view;
}

} // namespace

TEST(choice_render_map_mode_conditions) {
    CHECK(UseMapChoiceRendering(makeMapView("map", 5), 5, true));

    CHECK(!UseMapChoiceRendering(makeMapView("list", 5), 5, true));
    CHECK(!UseMapChoiceRendering(makeMapView("map", 5), 4, true));
    {
        ContentView view = makeMapView("map", 5);
        view.menu_map.present = false;
        CHECK(!UseMapChoiceRendering(view, 5, true));
    }
    CHECK(!UseMapChoiceRendering(makeMapView("map", 5), 5, false));
}

TEST(choice_render_map_accepts_hotspot_map) {
    CHECK(UseMapChoiceRendering(makeMapView("hotspot_map", 5), 5, true));
}

TEST(choice_render_map_label_switch) {
    ContentView view = makeMapView("map", 1);
    // 默认绘制 core 的 choice label
    CHECK(ShowMapChoiceLabel(view, "新游戏"));
    // 空 label 不绘制（无论开关取值）
    CHECK(!ShowMapChoiceLabel(view, ""));

    view.menu_map.show_choice_labels = false;
    CHECK(!ShowMapChoiceLabel(view, "新游戏"));
    CHECK(!ShowMapChoiceLabel(view, ""));
}

TEST(choice_render_map_label_switch_independent_of_style) {
    // 该开关只在贴图模式被消费；纯函数本身只按 view 字段与 label 判定
    ContentView list_view = makeMapView("list", 1);
    CHECK(ShowMapChoiceLabel(list_view, "x"));
    list_view.menu_map.show_choice_labels = false;
    CHECK(!ShowMapChoiceLabel(list_view, "x"));
}

TEST(choice_render_rect_mapping_5) {
    const ChoiceRect r = MapRectToScreen({0, 715, 326, 915, 366}, 1280, 720);
    CHECK(r.x == 894);
    CHECK(r.y == 306);
    CHECK(r.w == 250);
    CHECK(r.h == 38);
}

TEST(choice_render_rect_mapping_4) {
    const ChoiceRect r = MapRectToScreen({10, 20, 30, 40}, 1280, 720);
    CHECK(r.x == 13);
    CHECK(r.y == 19);
    CHECK(r.w == 38);
    CHECK(r.h == 38);
}

TEST(choice_render_rect_invalid_returns_zero) {
    const ChoiceRect r = MapRectToScreen({1, 2, 3}, 1280, 720);
    CHECK(r.x == 0);
    CHECK(r.y == 0);
    CHECK(r.w == 0);
    CHECK(r.h == 0);
}

TEST(choice_render_rect_clamp_shrinks_dimensions) {
    // 右越界：起点保持 1250，宽度从 250 收缩到画面内剩余的 30
    const ChoiceRect right = MapRectToScreen({0, 1000, 100, 1200, 200}, 1280, 720);
    CHECK(right.x == 1250);
    CHECK(right.y == 94);
    CHECK(right.w == 30);
    CHECK(right.h == 94);

    // 下越界：高度从 94 收缩到 720-656=64
    const ChoiceRect bottom = MapRectToScreen({0, 100, 700, 300, 800}, 1280, 720);
    CHECK(bottom.x == 125);
    CHECK(bottom.y == 656);
    CHECK(bottom.w == 250);
    CHECK(bottom.h == 64);
}

TEST(choice_render_rect_clamp_negative_origin_shrinks) {
    const ChoiceRect r = MapRectToScreen({0, -100, -50, 100, 50}, 1280, 720);
    CHECK(r.x == 0);
    CHECK(r.y == 0);
    CHECK(r.w == 125);
    CHECK(r.h == 47);
}

TEST(choice_render_rect_extreme_subtraction_degrades_safely) {
    // INT_MIN - INT_MAX 若用 int 相减会溢出；64 位后为负宽，按无效矩形降级
    const ChoiceRect r = MapRectToScreen(
        {0, std::numeric_limits<int>::max(), 0, std::numeric_limits<int>::min(), 100},
        1280, 720);
    CHECK(r.x == 0);
    CHECK(r.y == 0);
    CHECK(r.w == 0);
    CHECK(r.h == 0);

    // 正溢出宽被夹到画面可用区域，不产生越界 int
    const ChoiceRect wide = MapRectToScreen({0, -1, 0, 2147483647, 100}, 1280, 720);
    CHECK(wide.x == 0);
    CHECK(wide.w == 1279);
}

TEST(choice_render_system_action_whitelist) {
    ContentView view;
    view.interaction.choice_actions = {"", "load", "quit", "jump"};
    CHECK(SystemActionFor(view, 0).empty());
    CHECK(SystemActionFor(view, 1) == "load");
    CHECK(SystemActionFor(view, 2) == "quit");
    CHECK(SystemActionFor(view, 3).empty());
}

TEST(choice_render_system_action_out_of_range) {
    ContentView view;
    view.interaction.choice_actions = {"load", "quit"};
    CHECK(SystemActionFor(view, 99).empty());
}

TEST(choice_render_system_action_unknown_falls_back) {
    ContentView view;
    view.interaction.choice_actions = {"save", "LOAD", "loadx", "quit_now"};
    CHECK(SystemActionFor(view, 0).empty());
    CHECK(SystemActionFor(view, 1).empty());
    CHECK(SystemActionFor(view, 2).empty());
    CHECK(SystemActionFor(view, 3).empty());

    view.interaction.choice_actions.clear();
    CHECK(SystemActionFor(view, 0).empty());
}
