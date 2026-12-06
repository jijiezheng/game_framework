// test_screen_flash.cpp —— 屏幕闪光纯函数与新增 content 字段的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
#include "test_harness.h"

#include <fstream>
#include <iterator>
#include <limits>
#include <string>

#include <json.hpp>

#include "presentation/choice_render.h"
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

TEST(parse_auto_delay_rejects_non_finite_values) {
    nlohmann::json inf_doc;
    inf_doc["dialogue"]["pacing"]["autoDelayMs"] =
        std::numeric_limits<double>::infinity();
    CHECK(presentation::detail::parseDialogue(inf_doc).auto_delay_ms == -1);

    nlohmann::json neg_inf_doc;
    neg_inf_doc["dialogue"]["pacing"]["autoDelayMs"] =
        -std::numeric_limits<double>::infinity();
    CHECK(presentation::detail::parseDialogue(neg_inf_doc).auto_delay_ms == -1);

    nlohmann::json nan_doc;
    nan_doc["dialogue"]["pacing"]["autoDelayMs"] =
        std::numeric_limits<double>::quiet_NaN();
    CHECK(presentation::detail::parseDialogue(nan_doc).auto_delay_ms == -1);

    nlohmann::json huge_doc;
    huge_doc["dialogue"]["pacing"]["autoDelayMs"] = 1e300;
    CHECK(presentation::detail::parseDialogue(huge_doc).auto_delay_ms == -1);

    nlohmann::json finite_doc;
    finite_doc["dialogue"]["pacing"]["autoDelayMs"] = 250.9;
    CHECK(presentation::detail::parseDialogue(finite_doc).auto_delay_ms == 250);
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

    // 走真实装配纯函数，而不是在测试里手工 enqueue。
    const std::vector<presentation::FlashCue> cues =
        presentation::AssembleFlashCues(stage.presentation().screen_effects);
    CHECK(cues.size() == 1);
    CHECK(cues[0].color == MakeRgb(171, 205, 239));
    CHECK(cues[0].duration_ms == 120);
    CHECK(presentation::FlashCueAlpha(cues[0]) == 0);
}

TEST(flash_queue_state_assembles_and_restores_silence) {
    std::vector<presentation::ScreenEffectSpec> effects;
    presentation::ScreenEffectSpec flash;
    flash.type = "flash";
    flash.color = "#010203";
    flash.duration_ms = 200;
    effects.push_back(flash);
    presentation::ScreenEffectSpec unknown;
    unknown.type = "after_ms";
    unknown.color = "#FFFFFF";
    unknown.duration_ms = 100;
    effects.push_back(unknown);

    presentation::FlashQueueState state;
    CHECK(state.empty());
    state.assemble(effects); // 与 VnView::syncNodeVisuals 同一装配纯函数
    CHECK(state.size() == 1);
    CHECK(state.front().color == MakeRgb(1, 2, 3));
    CHECK(state.frontAlpha() == 0);

    CHECK(!state.advance(100));
    CHECK(state.size() == 1);
    CHECK(state.frontAlpha() >= 126 && state.frontAlpha() <= 128);
    state.clear();
    CHECK(state.empty());
    CHECK(state.size() == 0);
    CHECK(state.frontAlpha() == 0); // 恢复后查询为空/非活跃
}

TEST(map_fade_state_restores_silence) {
    // VnView::mapFadeActive() 是 BackgroundFade::active() 的薄封装。
    presentation::BackgroundFade fade;
    CHECK(!fade.active());
    CHECK(fade.alpha() == 255);
    fade.begin(presentation::FadeKind::FadeIn, 1000);
    CHECK(fade.active());
    CHECK(fade.alpha() == 0);
    fade.advance(100);
    CHECK(fade.active());
    CHECK(fade.alpha() > 0);
    fade.reset();
    CHECK(!fade.active());
    CHECK(fade.alpha() == 255);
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

    // 串行非叠加：首帧只标记可见不出队；后续推进才消费队首，
    // 后一项仍从 0 开始。
    CHECK(!presentation::AdvanceFlashQueue(queue, 150));
    CHECK(queue.size() == 2);
    CHECK(queue[0].elapsed_ms > 0);
    CHECK(presentation::AdvanceFlashQueue(queue, 150));
    CHECK(queue.size() == 1);
    CHECK(queue[0].elapsed_ms == 0);
    CHECK(!presentation::AdvanceFlashQueue(queue, 200));
    CHECK(queue.size() == 1);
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

TEST(flash_cue_positive_duration_survives_first_advance) {
    presentation::FlashQueueState state;
    presentation::ScreenEffectSpec flash;
    flash.type = "flash";
    flash.color = "#FFFFFF";
    flash.duration_ms = 10;
    std::vector<presentation::ScreenEffectSpec> effects;
    effects.push_back(flash);
    state.assemble(effects);

    // update 早于 render：首帧推进后仍须留在队列里，且 alpha 可见。
    CHECK(!state.advance(16));
    CHECK(state.size() > 0);
    CHECK(state.frontAlpha() > 0);

    CHECK(state.advance(16));
    CHECK(state.empty());
}

TEST(flash_cue_long_duration_first_frame_is_visible) {
    presentation::FlashQueueState state;
    presentation::ScreenEffectSpec flash;
    flash.type = "flash";
    flash.color = "#FFFFFF";
    flash.duration_ms = 1000;
    std::vector<presentation::ScreenEffectSpec> effects;
    effects.push_back(flash);
    state.assemble(effects);

    // 1000ms 时 1ms 的整数 alpha 会取整为 0；首帧也必须可见。
    CHECK(!state.advance(1));
    CHECK(state.size() > 0);
    CHECK(state.frontAlpha() > 0);

    CHECK(!state.advance(1));
    CHECK(state.size() > 0);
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

TEST(timed_advance_decision_commits_once_per_threshold) {
    const presentation::TimedAdvanceKind need_advance =
        presentation::TimedAdvanceKind::NeedAdvance;
    CHECK(!presentation::DecideTimedAdvance(true, 500, 499, need_advance, false)
               .commit_advance);
    CHECK(presentation::DecideTimedAdvance(true, 500, 500, need_advance, false)
              .commit_advance);
    CHECK(!presentation::DecideTimedAdvance(true, 500, 500, need_advance, true)
               .commit_advance); // 恢复抑制态
    CHECK(!presentation::DecideTimedAdvance(false, 500, 500, need_advance, false)
               .commit_advance); // 非 timed
    CHECK(!presentation::DecideTimedAdvance(
               true, 500, 500, presentation::TimedAdvanceKind::Other, false)
               .commit_advance);
    CHECK(!presentation::DecideTimedAdvance(true, 0, 500, need_advance, false)
               .commit_advance);

    // 逐页：本帧命中提交一次并清零，未到阈值不提交，下一页重新累计再提交。
    int elapsed = 0;
    elapsed = presentation::AccumulateTimedElapsed(elapsed, 200, 500);
    CHECK(!presentation::DecideTimedAdvance(true, 500, elapsed, need_advance, false)
               .commit_advance);
    elapsed = presentation::AccumulateTimedElapsed(elapsed, 300, 500);
    CHECK(presentation::DecideTimedAdvance(true, 500, elapsed, need_advance, false)
              .commit_advance);
    elapsed = 0; // 提交方唯一清零点
    CHECK(!presentation::DecideTimedAdvance(true, 500, elapsed, need_advance, false)
               .commit_advance);
    elapsed = presentation::AccumulateTimedElapsed(elapsed, 100, 500);
    CHECK(!presentation::DecideTimedAdvance(true, 500, elapsed, need_advance, false)
               .commit_advance);
    elapsed = presentation::AccumulateTimedElapsed(elapsed, 400, 500);
    CHECK(presentation::DecideTimedAdvance(true, 500, elapsed, need_advance, false)
              .commit_advance);
}

TEST(fade_background_color_uses_configured_or_default) {
    CHECK(presentation::FadeBackgroundColor("") == MakeRgb(14, 16, 26));
    CHECK(presentation::FadeBackgroundColor("bogus") == MakeRgb(14, 16, 26));
    CHECK(presentation::FadeBackgroundColor("#010203") == MakeRgb(1, 2, 3));
    CHECK(presentation::FadeBackgroundColor("rgb(4,5,6)") == MakeRgb(4, 5, 6));
    CHECK(presentation::FadeBackgroundColor("rgb(999,-1,7)") == MakeRgb(255, 0, 7));
}

TEST(fade_clear_color_crossfade_ignores_transition_color) {
    CHECK(presentation::FadeClearColor("fade", "#010203") == MakeRgb(1, 2, 3));
    CHECK(presentation::FadeClearColor("fadein", "") == MakeRgb(14, 16, 26));
    CHECK(presentation::FadeClearColor("crossfade", "#FFFFFF") == MakeRgb(14, 16, 26));
    CHECK(presentation::FadeClearColor("unknown", "#010203") == MakeRgb(1, 2, 3));
    // FadeThrough 回归锁：配置色优先，非法/空值回退固定底色。
    CHECK(presentation::FadeClearColor("fadethrough", "#FFFFFF") == MakeRgb(255, 255, 255));
    CHECK(presentation::FadeClearColor("fadethrough", "") == MakeRgb(14, 16, 26));
    CHECK(presentation::FadeClearColor("fadethrough", "bad") == MakeRgb(14, 16, 26));
}

TEST(map_fade_start_requires_map_choice_shape) {
    nlohmann::json doc;
    doc["menuMap"]["mapAssetId"] = "map";
    doc["menuMap"]["fadeMs"] = 300;
    nlohmann::json item;
    item["rect"][0] = 0;
    item["rect"][1] = 0;
    item["rect"][2] = 10;
    item["rect"][3] = 10;
    doc["menuMap"]["items"].push_back(item);
    doc["interaction"]["choiceStyle"] = "map";

    const presentation::ContentView view = presentation::parseContent(doc.dump());
    CHECK(presentation::ShouldStartMapFade(view, 1));
    CHECK(!presentation::ShouldStartMapFade(view, 2)); // 选项数与热点数不符

    doc["interaction"]["choiceStyle"] = "list";
    CHECK(!presentation::ShouldStartMapFade(presentation::parseContent(doc.dump()), 1));
    doc["interaction"]["choiceStyle"] = "map";
    doc["menuMap"]["fadeMs"] = 0;
    CHECK(!presentation::ShouldStartMapFade(presentation::parseContent(doc.dump()), 1));
}

TEST(vnview_flash_assembled_before_early_return_and_rendered_before_hud) {
    const std::string header = T4ReadSource("source/vnview.h");
    const std::string source = T4ReadSource("source/vnview.cpp");
    CHECK(T4Contains(header, "presentation::FlashQueueState mFlashQueue;"));
    CHECK(T4Contains(header, "presentation::BackgroundFade mMapFade;"));
    CHECK(T4Contains(header, "int mTimedElapsed = 0;"));

    const std::string::size_type assigned = source.find("mLastVisualNodeId = node;");
    const std::string::size_type early_return =
        source.find("if (!scene.background.present) {", assigned);
    const std::string::size_type enqueue = source.find("mFlashQueue.assemble(", assigned);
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

TEST(restore_state_containers_clear_flash_map_and_timed) {
    // VnView 查询需 SDL renderer 无法 host 构造；这里真实调用其背后的纯容器。
    presentation::FlashQueueState queue;
    presentation::ScreenEffectSpec flash;
    flash.type = "flash";
    flash.color = "#FFFFFF";
    flash.duration_ms = 100;
    std::vector<presentation::ScreenEffectSpec> effects;
    effects.push_back(flash);
    queue.assemble(effects);
    CHECK(queue.size() == 1);
    queue.clear();
    CHECK(queue.size() == 0);
    CHECK(queue.empty());
    CHECK(queue.frontAlpha() == 0);

    presentation::BackgroundFade map_fade;
    map_fade.begin(presentation::FadeKind::FadeIn, 300);
    CHECK(map_fade.active());
    map_fade.reset();
    CHECK(!map_fade.active());

    int elapsed = 0;
    CHECK(presentation::AdvanceTimedElapsed(elapsed, 500, 500));
    CHECK(elapsed == 0);
    CHECK(!presentation::DecideTimedAdvance(
               true, 500, elapsed, presentation::TimedAdvanceKind::NeedAdvance, false)
               .commit_advance);
}

TEST(timed_delay_diagnostic_throttles_per_node) {
    presentation::TimedDelayDiagnosticState diag;
    CHECK(!diag.logged());
    CHECK(diag.shouldLog("S_TIMED"));
    CHECK(diag.logged());
    CHECK(diag.lastNodeId() == "S_TIMED");
    CHECK(!diag.shouldLog("S_TIMED")); // 同节点不逐帧刷屏

    CHECK(diag.shouldLog("S_TIMED2")); // 换节点自动重置
    CHECK(diag.lastNodeId() == "S_TIMED2");
    CHECK(!diag.shouldLog("S_TIMED2"));

    diag.reset();
    CHECK(!diag.logged());
    CHECK(diag.lastNodeId().empty());
    CHECK(diag.shouldLog("S_TIMED2"));
}

TEST(vnview_timed_invalid_delay_diagnostic_wiring) {
    const std::string header = T4ReadSource("source/vnview.h");
    const std::string source = T4ReadSource("source/vnview.cpp");
    const std::string stage = T4ReadSource("source/presentation/stage.h");
    CHECK(T4Contains(header,
                     "presentation::TimedDelayDiagnosticState mTimedDelayDiag;"));
    CHECK(T4Contains(source, "has invalid autoDelayMs, falling back to manual"));
    CHECK(T4Contains(source, "mTimedDelayDiag.shouldLog("));
    CHECK(T4Contains(stage, "bool timedAutoDelayInvalid() const"));
}

TEST(vnview_timed_and_map_fade_wiring) {
    const std::string source = T4ReadSource("source/vnview.cpp");
    CHECK(T4Contains(source, "mStage.autoAdvanceDelayMs()"));
    CHECK(T4Contains(source, "AccumulateTimedElapsed("));
    CHECK(T4Contains(source, "DecideTimedAdvance("));
    CHECK(T4Contains(source, "mFade.advance(ms)"));
    CHECK(T4Contains(source, "mMapFade.advance(ms)"));
    CHECK(T4Contains(source, "mMapFade.begin(presentation::FadeKind::FadeIn"));
    CHECK(T4Contains(source, "drawWithAlpha(map_texture"));
    CHECK(T4Contains(source, "drawWithAlpha(focus"));

    // 清屏底色走可配置解析，且不再硬编码旧底色。
    CHECK(T4Contains(source, "FadeClearColor("));
    const std::string::size_type render = source.find("void VnView::render()");
    const std::string::size_type render_end = source.find("\n}", render);
    CHECK(render != std::string::npos && render_end != std::string::npos);
    const std::string render_body = source.substr(render, render_end - render);
    CHECK(T4Contains(render_body, "FadeClearColor("));
    CHECK(!T4Contains(render_body, "SDL_SetRenderDrawColor(mRen, 14, 16, 26, 255)"));
}
