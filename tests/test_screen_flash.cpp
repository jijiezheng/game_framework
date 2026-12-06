// test_screen_flash.cpp —— 屏幕闪光纯函数与新增 content 字段的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
#include "test_harness.h"

#include <limits>
#include <string>

#include <json.hpp>

#include "presentation/content.h"
#include "presentation/screen_flash.h"

namespace {

presentation::RgbColor MakeRgb(int r, int g, int b) {
    presentation::RgbColor color = {r, g, b};
    return color;
}

} // namespace

TEST(parse_color_hash_rgb) {
    presentation::RgbColor color = MakeRgb(0, 0, 0);

    CHECK(presentation::ParseColor("#FFFFFF", color));
    CHECK(color.r == 255);
    CHECK(color.g == 255);
    CHECK(color.b == 255);

    CHECK(presentation::ParseColor("#000000", color));
    CHECK(color.r == 0);
    CHECK(color.g == 0);
    CHECK(color.b == 0);

    CHECK(presentation::ParseColor("#1a2B3c", color));
    CHECK(color.r == 26);
    CHECK(color.g == 43);
    CHECK(color.b == 60);
}

TEST(parse_color_rgb_fn) {
    presentation::RgbColor color = MakeRgb(0, 0, 0);

    CHECK(presentation::ParseColor("rgb(1,2,3)", color));
    CHECK(color.r == 1);
    CHECK(color.g == 2);
    CHECK(color.b == 3);

    CHECK(presentation::ParseColor("rgb( 300 , -5 , 12 )", color));
    CHECK(color.r == 255);
    CHECK(color.g == 0);
    CHECK(color.b == 12);
}

TEST(parse_color_invalid_falls_back) {
    const char *invalid[] = {"", "#FFF", "#GGGGGG", "rgb(1,2", "rgb(1,2,3,4)",
                             "rgb(1,,3)", "white", "#FFFFFF00"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        presentation::RgbColor color = MakeRgb(255, 255, 255);
        CHECK(!presentation::ParseColor(invalid[i], color));
        CHECK(color.r == 255);
        CHECK(color.g == 255);
        CHECK(color.b == 255);
    }
}

TEST(flash_alpha_linear) {
    CHECK(presentation::FlashAlpha(0, 1000) == 0);
    const int midpoint = presentation::FlashAlpha(500, 1000);
    CHECK(midpoint >= 126 && midpoint <= 128);
    CHECK(presentation::FlashAlpha(1000, 1000) == 255);
    CHECK(presentation::FlashAlpha(1500, 1000) == 255);
    CHECK(presentation::FlashAlpha(-10, 1000) == 0);
    CHECK(presentation::FlashAlpha(50, 0) == 255);
    CHECK(presentation::FlashAlpha(50, -1) == 255);
}

TEST(should_render_flash_unknown_type_false) {
    CHECK(presentation::ShouldRenderFlash("flash"));
    CHECK(!presentation::ShouldRenderFlash("white_flash"));
    CHECK(!presentation::ShouldRenderFlash("FLASH"));
    CHECK(!presentation::ShouldRenderFlash(""));
}

TEST(parse_transition_color_field) {
    nlohmann::json doc;
    doc["scene"]["background"]["assetId"] = "bg";
    doc["scene"]["background"]["transition"]["type"] = "fade";
    doc["scene"]["background"]["transition"]["durationMs"] = 300;
    doc["scene"]["background"]["transition"]["color"] = "#123456";
    const presentation::ContentView view = presentation::parseContent(doc.dump());
    CHECK(view.scene.background.transition.present);
    CHECK(view.scene.background.transition.color == "#123456");

    nlohmann::json no_color = doc;
    no_color["scene"]["background"]["transition"].erase("color");
    CHECK(presentation::parseContent(no_color.dump())
              .scene.background.transition.color.empty());

    nlohmann::json bad_color = doc;
    bad_color["scene"]["background"]["transition"]["color"] = 42;
    CHECK(presentation::parseContent(bad_color.dump())
              .scene.background.transition.color.empty());
}

TEST(parse_menu_map_fade_ms) {
    nlohmann::json doc;
    doc["menuMap"]["mapAssetId"] = "map";
    doc["menuMap"]["fadeMs"] = 300;
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 300);

    doc["menuMap"]["fadeMs"] = -1;
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 0);

    doc["menuMap"]["fadeMs"] = "fast";
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 0);

    doc["menuMap"].erase("fadeMs");
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 0);
}

TEST(parse_scene_stop_se_on_enter) {
    nlohmann::json doc;
    doc["scene"]["stopSeOnEnter"] = true;
    CHECK(presentation::parseContent(doc.dump()).scene.stop_se_on_enter);

    doc["scene"]["stopSeOnEnter"] = false;
    CHECK(!presentation::parseContent(doc.dump()).scene.stop_se_on_enter);

    doc["scene"].erase("stopSeOnEnter");
    CHECK(!presentation::parseContent(doc.dump()).scene.stop_se_on_enter);

    doc["scene"]["stopSeOnEnter"] = "true";
    CHECK(!presentation::parseContent(doc.dump()).scene.stop_se_on_enter);
}

TEST(parse_menu_map_fade_ms_clamps_oversized) {
    nlohmann::json doc;
    doc["menuMap"]["mapAssetId"] = "map";

    // 超过 int 的正数经 detail::integer 静态转换后可能回绕为负数或大正数：
    // 两者都必须钳到 0，不能把超大时长交给渲染层。
    doc["menuMap"]["fadeMs"] = 1000000000000LL;
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 0);
    doc["menuMap"]["fadeMs"] = 4294967296LL + 2000000LL;
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 0);

    doc["menuMap"]["fadeMs"] = 1000001;
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 0);
    doc["menuMap"]["fadeMs"] = 1000000;
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 1000000);
}

TEST(parse_menu_map_fade_ms_wraparound_values_clamp_to_zero) {
    nlohmann::json doc;
    doc["menuMap"]["mapAssetId"] = "map";

    // int 回绕后可能落进 [0, 1000000]：先窄化再判范围的旧实现会漏钳。
    doc["menuMap"]["fadeMs"] = 4294967296LL; // -> 0
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 0);
    doc["menuMap"]["fadeMs"] = 4294967296ULL; // unsigned -> 0
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 0);
    doc["menuMap"]["fadeMs"] = 4294967295ULL; // unsigned -> -1
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 0);
    doc["menuMap"]["fadeMs"] = 4294967296LL + 500LL; // -> 500
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 0);
    // unsigned 大于 LONG_MAX 时不得先转成 long long（实现定义）。
    doc["menuMap"]["fadeMs"] = std::numeric_limits<unsigned long long>::max();
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 0);

    // 合法值、负数、非数字与缺失字段保持既有行为。
    doc["menuMap"]["fadeMs"] = 500;
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 500);
    doc["menuMap"]["fadeMs"] = -1;
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 0);
    doc["menuMap"]["fadeMs"] = "500";
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 0);
    doc["menuMap"].erase("fadeMs");
    CHECK(presentation::parseContent(doc.dump()).menu_map.fade_ms == 0);
}
