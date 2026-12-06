// test_dialogue_box.cpp —— 对话框 manifest 与布局换算纯逻辑单测（host，无 SDL 依赖）
#include "test_harness.h"
#include "manifest/manifest.h"
#include "presentation/dialogue_box.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

namespace {

const char *kBaseManifest = R"json({
  "format_version": 1,
  "title": "fixture",
  "entry": "script/story.graph.json"
})json";

// 在最小合法 manifest 上挂一个 dialogue_box 对象；box_json 必须是对象体。
std::string WithDialogueBox(const std::string &box_json) {
    return std::string(R"json({"format_version":1,"title":"fixture","entry":"script/story.graph.json","dialogue_box":)json") +
           box_json + "}";
}

} // namespace

TEST(manifest_dialogue_box_parsed) {
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(WithDialogueBox(R"json({
      "rect": [0.125, 0.5, 0.75, 0.25],
      "color": "rgb(18,26,74)",
      "opacity": 0.667,
      "text_rect": [0.25, 0.5, 0.5, 0.25],
      "line_height": 35,
      "choice_lines": 2
    })json"), manifest, error) == ManifestStatus::Ok);

    const DialogueBoxManifest &box = manifest.dialogue_box;
    CHECK(box.present);
    CHECK(box.x == 0.125);
    CHECK(box.y == 0.5);
    CHECK(box.w == 0.75);
    CHECK(box.h == 0.25);
    CHECK(box.color == "rgb(18,26,74)");
    CHECK(box.opacity == 0.667);
    CHECK(box.text_rect_present);
    CHECK(box.text_x == 0.25);
    CHECK(box.text_y == 0.5);
    CHECK(box.text_w == 0.5);
    CHECK(box.text_h == 0.25);
    CHECK(box.line_height == 35);
    CHECK(box.choice_lines == 2);
    CHECK(error.empty());
}

TEST(manifest_dialogue_box_invalid_rect_disables) {
    // JSON 无法直接写 NaN/Inf 字面量，"nan"/"inf" 等非数字项与 null 均须被拒。
    const char *bad_rects[] = {
        R"json(["nan",0,1,1])json",
        R"json([0,"inf",1,1])json",
        R"json([0,0,null,1])json",
        R"json([0,0,1])json",
        R"json([0,0,1,1,1])json",
        R"json([0,0,0,1])json",
        R"json([0,0,1,-1])json",
        R"json("bad")json",
    };
    for (std::size_t i = 0; i < sizeof(bad_rects) / sizeof(bad_rects[0]); ++i) {
        Manifest manifest;
        std::string error;
        const std::string raw =
            WithDialogueBox(std::string("{\"rect\":") + bad_rects[i] + "}");
        CHECK(LoadManifest(raw, manifest, error) == ManifestStatus::Ok);
        CHECK(!manifest.dialogue_box.present);
        // 局部非法不影响 manifest 其余字段。
        CHECK(manifest.title == "fixture");
        CHECK(manifest.entry == "script/story.graph.json");
    }
}

TEST(manifest_dialogue_box_out_of_range_rect_disables) {
    const char *bad_rects[] = {
        R"json([1.2,0,1,1])json",
        R"json([0,-0.1,1,1])json",
        R"json([0,0,1.2,1])json",
        R"json([0,0,1,-0.1])json",
    };
    for (std::size_t i = 0; i < sizeof(bad_rects) / sizeof(bad_rects[0]); ++i) {
        Manifest manifest;
        std::string error;
        const std::string raw =
            WithDialogueBox(std::string("{\"rect\":") + bad_rects[i] + "}");
        CHECK(LoadManifest(raw, manifest, error) == ManifestStatus::Ok);
        CHECK(!manifest.dialogue_box.present);
        const presentation::DialogueBoxLayout layout =
            presentation::BuildDialogueBoxLayout(manifest.dialogue_box, 1280, 720);
        CHECK(!layout.enabled);
        CHECK(layout.x == 0 && layout.y == 0 && layout.w == 0 && layout.h == 0);
    }
}

TEST(manifest_dialogue_box_invalid_text_rect_disables) {
    // 声明了 text_rect 但非法 → 整个 dialogue_box 视为未声明，不做内缩推导。
    const char *bad_text_rects[] = {
        R"json([0,0,1])json",
        R"json([0,0,1,1,1])json",
        R"json([0,0,0,1])json",
        R"json([0,0,1,-1])json",
        R"json([0,0,1.2,1])json",
        R"json([0,0,1,1.2])json",
        R"json([-0.1,0,1,1])json",
        R"json([0,-0.1,1,1])json",
        R"json([0,1.2,1,1])json",
        R"json(["nan",0,1,1])json",
        R"json([0,"inf",1,1])json",
        R"json([0,0,null,1])json",
        R"json([0,0,1,"nan"])json",
        R"json("bad")json",
    };
    for (std::size_t i = 0;
         i < sizeof(bad_text_rects) / sizeof(bad_text_rects[0]); ++i) {
        Manifest manifest;
        std::string error;
        const std::string raw = WithDialogueBox(
            std::string("{\"rect\":[0,0,1,1],\"text_rect\":") +
            bad_text_rects[i] + "}");
        CHECK(LoadManifest(raw, manifest, error) == ManifestStatus::Ok);
        CHECK(!manifest.dialogue_box.present);
        CHECK(!manifest.dialogue_box.text_rect_present);
        const presentation::DialogueBoxLayout layout =
            presentation::BuildDialogueBoxLayout(manifest.dialogue_box, 1280, 720);
        CHECK(!layout.enabled);
        CHECK(layout.text_x == 0 && layout.text_y == 0);
        CHECK(layout.text_w == 0 && layout.text_h == 0);
    }
}

TEST(manifest_dialogue_box_clamps_values) {
    Manifest low;
    Manifest high;
    std::string error;
    CHECK(LoadManifest(WithDialogueBox(R"json({
      "rect": [0,0,1,1], "opacity": -1, "line_height": 2, "choice_lines": 0
    })json"), low, error) == ManifestStatus::Ok);
    CHECK(LoadManifest(WithDialogueBox(R"json({
      "rect": [0,0,1,1], "opacity": 9, "line_height": 999, "choice_lines": 99
    })json"), high, error) == ManifestStatus::Ok);

    CHECK(low.dialogue_box.present);
    CHECK(low.dialogue_box.opacity == 0.0);
    CHECK(low.dialogue_box.line_height == 8);
    CHECK(low.dialogue_box.choice_lines == 1);

    CHECK(high.dialogue_box.present);
    CHECK(high.dialogue_box.opacity == 1.0);
    CHECK(high.dialogue_box.line_height == 96);
    CHECK(high.dialogue_box.choice_lines == 14);
}

TEST(manifest_dialogue_box_absent_keeps_defaults) {
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(kBaseManifest, manifest, error) == ManifestStatus::Ok);
    CHECK(!manifest.dialogue_box.present);
    CHECK(!manifest.dialogue_box.text_rect_present);
    CHECK(manifest.dialogue_box.opacity == 1.0);
    CHECK(manifest.dialogue_box.line_height == 40);
}

TEST(dialogue_box_layout_maps_original_coordinates) {
    DialogueBoxManifest src;
    src.present = true;
    src.x = 125.0 / 1024.0;
    src.y = 585.0 / 768.0;
    src.w = 765.0 / 1024.0;
    src.h = 170.0 / 768.0;
    src.color = "rgb(18,26,74)";
    src.opacity = 0.667;
    src.text_rect_present = true;
    src.text_x = 148.0 / 1024.0;
    src.text_y = 606.0 / 768.0;
    src.text_w = 742.0 / 1024.0;
    src.text_h = 149.0 / 768.0;
    src.line_height = 35;

    const presentation::DialogueBoxLayout layout =
        presentation::BuildDialogueBoxLayout(src, 1280, 720);
    CHECK(layout.enabled);
    CHECK(layout.x == 156);
    CHECK(layout.y == 548);
    CHECK(layout.w == 956);
    CHECK(layout.h == 159);
    CHECK(layout.text_x == 185);
    CHECK(layout.text_y == 568);
    CHECK(layout.text_w == 928);
    CHECK(layout.text_h == 140);
    CHECK(layout.color.r == 18);
    CHECK(layout.color.g == 26);
    CHECK(layout.color.b == 74);
    CHECK(layout.alpha == 170);
    CHECK(layout.line_height == 35);
}

TEST(dialogue_box_layout_derives_text_rect) {
    DialogueBoxManifest src;
    src.present = true;
    src.x = 0.125;
    src.y = 0.5;
    src.w = 0.5;
    src.h = 0.5;
    CHECK(!src.text_rect_present);

    const presentation::DialogueBoxLayout layout =
        presentation::BuildDialogueBoxLayout(src, 1280, 720);
    CHECK(layout.enabled);
    CHECK(layout.x == 160);
    CHECK(layout.y == 360);
    CHECK(layout.w == 640);
    CHECK(layout.h == 360);
    CHECK(layout.text_x == layout.x + 24);
    CHECK(layout.text_y == layout.y + 16);
    CHECK(layout.text_w == layout.w - 48);
    CHECK(layout.text_h == layout.h - 32);
}

TEST(dialogue_box_layout_min_one_line) {
    DialogueBoxManifest src;
    src.present = true;
    src.x = 0.0;
    src.y = 0.0;
    src.w = 1.0;
    src.h = 1.0;
    src.text_rect_present = true;
    src.text_x = 0.0;
    src.text_y = 0.0;
    src.text_w = 1.0;
    src.text_h = 0.01; // 720 * 0.01 = 7px，小于 96px 行高
    src.line_height = 96;

    const presentation::DialogueBoxLayout layout =
        presentation::BuildDialogueBoxLayout(src, 1280, 720);
    CHECK(layout.enabled);
    CHECK(layout.text_h == 7);
    CHECK(layout.body_lines >= 1);
    CHECK(layout.choice_lines == std::min(layout.body_lines, 2));
}

TEST(dialogue_box_layout_zero_mapped_text_disables) {
    // 映射后 text_w/text_h 非正必须整项禁用，否则 Stage 每页只剩一个字符。
    DialogueBoxManifest explicit_zero;
    explicit_zero.present = true;
    explicit_zero.x = 0.0;
    explicit_zero.y = 0.0;
    explicit_zero.w = 1.0;
    explicit_zero.h = 1.0;
    explicit_zero.text_rect_present = true;
    explicit_zero.text_x = 0.0;
    explicit_zero.text_y = 0.0;
    explicit_zero.text_w = 0.00001; // 1280*0.00001 四舍五入为 0
    explicit_zero.text_h = 1.0;
    const presentation::DialogueBoxLayout zero_w =
        presentation::BuildDialogueBoxLayout(explicit_zero, 1280, 720);
    CHECK(!zero_w.enabled);
    CHECK(zero_w.x == 0 && zero_w.y == 0 && zero_w.w == 0 && zero_w.h == 0);
    CHECK(zero_w.text_x == 0 && zero_w.text_y == 0);
    CHECK(zero_w.text_w == 0 && zero_w.text_h == 0);

    explicit_zero.text_w = 1.0;
    explicit_zero.text_h = 0.00001; // 720*0.00001 四舍五入为 0
    const presentation::DialogueBoxLayout zero_h =
        presentation::BuildDialogueBoxLayout(explicit_zero, 1280, 720);
    CHECK(!zero_h.enabled);
    CHECK(zero_h.text_w == 0 && zero_h.text_h == 0);

    // 推导路径：框体映射后才 13px 宽，内缩 48 后 text_w = 0。
    DialogueBoxManifest derived_zero;
    derived_zero.present = true;
    derived_zero.x = 0.0;
    derived_zero.y = 0.0;
    derived_zero.w = 0.01; // 1280*0.01 -> 13
    derived_zero.h = 1.0;
    const presentation::DialogueBoxLayout derived =
        presentation::BuildDialogueBoxLayout(derived_zero, 1280, 720);
    CHECK(!derived.enabled);
    CHECK(derived.text_w == 0 && derived.text_h == 0);
}

TEST(dialogue_box_choice_panel_y_above_text) {
    // 面板位于正文上方并留 8px；上下越界都钳进屏幕。
    CHECK(presentation::ChoicePanelY(568, 120, 720) == 440);
    CHECK(presentation::ChoicePanelY(0, 120, 720) == 8);
    CHECK(presentation::ChoicePanelY(720, 120, 720) == 592);
    CHECK(presentation::ChoicePanelY(100, 800, 720) == 8);
}

TEST(dialogue_box_choice_panel_y_reserves_nameplate) {
    // 名牌顶部低于正文时面板改以名牌为基准；否则与 3 参结果一致。
    CHECK(presentation::ChoicePanelY(568, 120, 720, 518) == 390);
    CHECK(presentation::ChoicePanelY(568, 120, 720, 568) == 440);
    CHECK(presentation::ChoicePanelY(568, 120, 720, 700) == 440);
}

TEST(dialogue_box_layout_color_fallback) {
    DialogueBoxManifest src;
    src.present = true;
    src.w = 1.0;
    src.h = 1.0;
    src.color = "not-a-color";
    const presentation::DialogueBoxLayout layout =
        presentation::BuildDialogueBoxLayout(src, 1280, 720);
    CHECK(layout.enabled);
    CHECK(layout.color.r == 14);
    CHECK(layout.color.g == 16);
    CHECK(layout.color.b == 26);
    CHECK(layout.alpha == 255);
}

TEST(dialogue_box_layout_invalid_returns_zero) {
    presentation::DialogueBoxLayout disabled =
        presentation::BuildDialogueBoxLayout(DialogueBoxManifest(), 1280, 720);
    CHECK(!disabled.enabled);
    CHECK(disabled.x == 0 && disabled.y == 0 && disabled.w == 0 && disabled.h == 0);
    CHECK(disabled.alpha == 0);
    CHECK(disabled.color.r == 0 && disabled.color.g == 0 && disabled.color.b == 0);
    CHECK(disabled.body_lines == 0 && disabled.choice_lines == 0);

    DialogueBoxManifest broken;
    broken.present = true;
    broken.x = std::numeric_limits<double>::quiet_NaN();
    broken.y = 0.0;
    broken.w = 1.0;
    broken.h = 1.0;
    const presentation::DialogueBoxLayout nan_layout =
        presentation::BuildDialogueBoxLayout(broken, 1280, 720);
    CHECK(!nan_layout.enabled);
    CHECK(nan_layout.x == 0 && nan_layout.y == 0);
    CHECK(nan_layout.w == 0 && nan_layout.h == 0);
    CHECK(nan_layout.text_x == 0 && nan_layout.text_y == 0);
    CHECK(nan_layout.text_w == 0 && nan_layout.text_h == 0);

    broken.x = 0.0;
    broken.w = std::numeric_limits<double>::infinity();
    const presentation::DialogueBoxLayout inf_layout =
        presentation::BuildDialogueBoxLayout(broken, 1280, 720);
    CHECK(!inf_layout.enabled);
    CHECK(inf_layout.w == 0 && inf_layout.h == 0);

    DialogueBoxManifest valid;
    valid.present = true;
    valid.x = 0.0;
    valid.y = 0.0;
    valid.w = 1.0;
    valid.h = 1.0;
    const presentation::DialogueBoxLayout bad_screen =
        presentation::BuildDialogueBoxLayout(valid, 0, 720);
    CHECK(!bad_screen.enabled);

    valid.x = 1.2;
    const presentation::DialogueBoxLayout outside =
        presentation::BuildDialogueBoxLayout(valid, 1280, 720);
    CHECK(!outside.enabled);
    CHECK(outside.w == 0 && outside.h == 0);

    valid.x = 0.0;
    valid.text_rect_present = true;
    valid.text_w = 0.0;
    valid.text_h = 1.0;
    const presentation::DialogueBoxLayout bad_text =
        presentation::BuildDialogueBoxLayout(valid, 1280, 720);
    CHECK(!bad_text.enabled);
    CHECK(bad_text.text_x == 0 && bad_text.text_y == 0);
    CHECK(bad_text.text_w == 0 && bad_text.text_h == 0);
}
