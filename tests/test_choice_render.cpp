// test_choice_render.cpp —— 平台无关选项渲染纯函数的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
#include "test_harness.h"

#include <cstddef>
#include <string>
#include <vector>

#include "presentation/choice_render.h"
#include "presentation/content.h"

namespace {

using presentation::ChoiceRect;
using presentation::ContentView;
using presentation::MapRectToScreen;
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
