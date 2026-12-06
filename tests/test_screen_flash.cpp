// test_screen_flash.cpp —— 屏幕闪光纯函数与新增 content 字段的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
#include "test_harness.h"

#include <fstream>
#include <iterator>
#include <limits>
#include <string>

#include <json.hpp>

#include "presentation/content.h"
#include "presentation/screen_flash.h"
#include "presentation/stage.h"

namespace {

presentation::RgbColor MakeRgb(int r, int g, int b) {
    presentation::RgbColor color = {r, g, b};
    return color;
}

// 与 test_vnview_contract.cpp 同形的源码形状检查，函数名加前缀避免同 TU 冲突。
std::string T4ReadSource(const char *path) {
    std::ifstream file(path);
    return std::string((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());
}

bool T4Contains(const std::string &text, const char *needle) {
    return text.find(needle) != std::string::npos;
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

TEST(flash_queue_assembles_from_stage_without_background) {
    // 无 background 的节点也必须能装配闪光队列（SGGG 白闪即此类节点）。
    Graph graph = MakeStageGraph(
        "{\"scene\":{\"screenEffects\":[{\"type\":\"flash\",\"color\":\"#ABCDEF\","
        "\"durationMs\":120}]},\"dialogue\":{\"text\":\"a\"}}");
    presentation::Stage stage(presentation::StageLayout(1140, 14, 5), FixedMeasure,
                              nullptr, NoPlay, nullptr);
    CHECK(stage.load(graph));
    CHECK(!stage.content().scene.background.present);
    CHECK(stage.presentation().screen_effects.size() == 1);

    std::vector<presentation::FlashCue> queue;
    const std::vector<presentation::ScreenEffectSpec> &effects =
        stage.presentation().screen_effects;
    for (size_t i = 0; i < effects.size(); ++i) {
        CHECK(presentation::EnqueueFlashCue(queue, effects[i].type, effects[i].color,
                                            effects[i].duration_ms));
    }
    CHECK(queue.size() == 1);
    CHECK(queue[0].color == MakeRgb(171, 205, 239));
    CHECK(presentation::FlashCueAlpha(queue[0]) == 0);
}

TEST(flash_cue_queue_filters_types_and_uses_fallback_color) {
    std::vector<presentation::FlashCue> queue;
    CHECK(!presentation::EnqueueFlashCue(queue, "white_flash", "#FF0000", 100));
    CHECK(queue.empty());
    CHECK(presentation::EnqueueFlashCue(queue, "flash", "not-a-color", 100));
    CHECK(presentation::EnqueueFlashCue(queue, "flash", "#102030", 200));
    CHECK(queue.size() == 2);
    CHECK(queue[0].color.r == 255 && queue[0].color.g == 255 && queue[0].color.b == 255);
    CHECK(queue[1].color.r == 16 && queue[1].color.g == 32 && queue[1].color.b == 48);

    // 串行非叠加：一次 update 只消费队首，后一项仍从 0 开始。
    CHECK(presentation::AdvanceFlashQueue(queue, 150));
    CHECK(queue.size() == 1);
    CHECK(queue[0].elapsed_ms == 0);
    CHECK(presentation::AdvanceFlashQueue(queue, 200));
    CHECK(queue.empty());
}

TEST(flash_cue_nonpositive_duration_renders_one_frame) {
    std::vector<presentation::FlashCue> queue;
    CHECK(presentation::EnqueueFlashCue(queue, "flash", "#000000", 0));
    CHECK(queue.size() == 1);
    CHECK(presentation::FlashCueAlpha(queue[0]) == 255);

    // 第一次推进仍保留一帧可见；第二次推进才清空。
    CHECK(!presentation::AdvanceFlashQueue(queue, 16));
    CHECK(queue.size() == 1);
    CHECK(presentation::FlashCueAlpha(queue[0]) == 255);
    CHECK(presentation::AdvanceFlashQueue(queue, 16));
    CHECK(queue.empty());
}

TEST(flash_alpha_drives_render_decision) {
    const presentation::FlashCue cue = presentation::MakeFlashCue("#FFFFFF", 1000);
    CHECK(presentation::FlashCueAlpha(cue) == 0);
    presentation::FlashCue mid = cue;
    mid.elapsed_ms = 500;
    const int alpha = presentation::FlashCueAlpha(mid);
    CHECK(alpha >= 126 && alpha <= 128);
    mid.elapsed_ms = 1200;
    CHECK(presentation::FlashCueAlpha(mid) == 255);
    CHECK(presentation::ShouldRenderFlash("flash"));
    CHECK(!presentation::ShouldRenderFlash("after_ms"));
}

TEST(timed_elapsed_accumulates_raw_ms_and_resets_per_trigger) {
    int elapsed = 0;
    CHECK(!presentation::AdvanceTimedElapsed(elapsed, 200, 500));
    CHECK(elapsed == 200);
    CHECK(!presentation::AdvanceTimedElapsed(elapsed, 200, 500));
    CHECK(elapsed == 400);
    CHECK(presentation::AdvanceTimedElapsed(elapsed, 100, 500));
    CHECK(elapsed == 0); // 清零后同节点下一页可继续计时
    CHECK(!presentation::AdvanceTimedElapsed(elapsed, 499, 500));
    CHECK(presentation::AdvanceTimedElapsed(elapsed, 1, 500));

    int disabled = 123;
    CHECK(!presentation::AdvanceTimedElapsed(disabled, 1000, 0));
    CHECK(disabled == 123);
}

TEST(fade_background_color_uses_configured_or_default) {
    CHECK(presentation::FadeBackgroundColor("") == MakeRgb(14, 16, 26));
    CHECK(presentation::FadeBackgroundColor("bogus") == MakeRgb(14, 16, 26));
    CHECK(presentation::FadeBackgroundColor("#010203") == MakeRgb(1, 2, 3));
    CHECK(presentation::FadeBackgroundColor("rgb(4,5,6)") == MakeRgb(4, 5, 6));
    CHECK(presentation::FadeBackgroundColor("rgb(999,-1,7)") == MakeRgb(255, 0, 7));
}

TEST(vnview_flash_assembled_before_early_return_and_rendered_before_hud) {
    const std::string header = T4ReadSource("source/vnview.h");
    const std::string source = T4ReadSource("source/vnview.cpp");
    CHECK(T4Contains(header, "std::vector<presentation::FlashCue> mFlashQueue;"));
    CHECK(T4Contains(header, "presentation::BackgroundFade mMapFade;"));
    CHECK(T4Contains(header, "int mTimedElapsed = 0;"));

    const std::string::size_type assigned = source.find("mLastVisualNodeId = node;");
    const std::string::size_type early_return =
        source.find("if (!scene.background.present) {", assigned);
    const std::string::size_type enqueue = source.find("EnqueueFlashCue(", assigned);
    CHECK(assigned != std::string::npos);
    CHECK(early_return != std::string::npos);
    CHECK(enqueue != std::string::npos);
    CHECK(enqueue > assigned && enqueue < early_return);

    const std::string::size_type choices = source.find("renderChoices();");
    const std::string::size_type flash = source.find("renderFlash();");
    const std::string::size_type hud = source.find("renderHud();");
    CHECK(choices != std::string::npos && flash != std::string::npos &&
          hud != std::string::npos);
    CHECK(choices < flash && flash < hud);
    const std::string::size_type render_flash = source.find("void VnView::renderFlash()");
    CHECK(render_flash != std::string::npos);
    CHECK(T4Contains(source.substr(render_flash), "SDL_GetRenderDrawBlendMode"));
    CHECK(T4Contains(source.substr(render_flash), "SDL_BLENDMODE_BLEND"));
}

TEST(vnview_restore_clears_flash_map_and_timed_state) {
    const std::string header = T4ReadSource("source/vnview.h");
    CHECK(T4Contains(header, "flashQueueSize() const"));
    CHECK(T4Contains(header, "mapFadeActive() const"));

    const std::string source = T4ReadSource("source/vnview.cpp");
    const std::string::size_type begin = source.find("bool VnView::onAfterRestore(");
    const std::string::size_type end = source.find("\n}", begin);
    CHECK(begin != std::string::npos && end != std::string::npos);
    const std::string body = source.substr(begin, end - begin);
    CHECK(T4Contains(body, "mFlashQueue.clear()"));
    CHECK(T4Contains(body, "mMapFade.reset()"));
    CHECK(T4Contains(body, "mTimedElapsed = 0"));
    CHECK(T4Contains(body, "mLastVisualNodeId = mStage.nodeId()"));
}

TEST(vnview_timed_and_map_fade_wiring) {
    const std::string source = T4ReadSource("source/vnview.cpp");
    CHECK(T4Contains(source, "mStage.autoAdvanceDelayMs()"));
    CHECK(T4Contains(source, "AdvanceTimedElapsed(mTimedElapsed, ms,"));
    CHECK(T4Contains(source, "mFade.advance(ms)"));
    CHECK(T4Contains(source, "mMapFade.advance(ms)"));
    CHECK(T4Contains(source, "mMapFade.begin(presentation::FadeKind::FadeIn"));
    CHECK(T4Contains(source, "drawWithAlpha(map_texture"));
    CHECK(T4Contains(source, "drawWithAlpha(focus"));

    // 清屏底色走可配置解析，且不再硬编码旧底色。
    CHECK(T4Contains(source, "FadeBackgroundColor("));
    const std::string::size_type render = source.find("void VnView::render()");
    const std::string::size_type render_end = source.find("\n}", render);
    CHECK(render != std::string::npos && render_end != std::string::npos);
    const std::string render_body = source.substr(render, render_end - render);
    CHECK(T4Contains(render_body, "FadeBackgroundColor("));
    CHECK(!T4Contains(render_body, "SDL_SetRenderDrawColor(mRen, 14, 16, 26, 255)"));
}
