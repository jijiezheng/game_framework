// test_nameplate.cpp —— 说话人名牌 manifest 与布局换算纯逻辑单测（host，无 SDL 依赖）
#include "test_harness.h"
#include "manifest/manifest.h"
#include "presentation/dialogue_box.h"

#include <string>

namespace {

// 在最小合法 manifest 上挂一个带 nameplate 的 dialogue_box。
std::string WithNameplate(const std::string &nameplate_json) {
    return std::string(R"json({"format_version":1,"title":"fixture","entry":"script/story.graph.json","dialogue_box":{"rect":[0.125,0.5,0.75,0.25],"nameplate":)json") +
           nameplate_json + "}}";
}

presentation::DialogueBoxLayout ValidParent() {
    DialogueBoxManifest src;
    src.present = true;
    src.x = 0.125;
    src.y = 0.5;
    src.w = 0.75;
    src.h = 0.25;
    src.color = "rgb(18,26,74)";
    src.opacity = 0.5;
    return presentation::BuildDialogueBoxLayout(src, 1280, 720);
}

NameplateManifest ValidNameplate() {
    NameplateManifest src;
    src.present = true;
    src.x = 0.12;
    src.y = 0.72;
    src.w = 0.30;
    src.h = 0.043;
    return src;
}

} // namespace

TEST(nameplate_absent_yields_disabled_layout) {
    const presentation::DialogueBoxLayout parent = ValidParent();
    CHECK(parent.enabled);
    const presentation::NameplateLayout layout =
        presentation::BuildNameplateLayout(NameplateManifest(), parent, 1280, 720);
    CHECK(!layout.enabled);
}

TEST(nameplate_disabled_parent_yields_disabled_layout) {
    // 父对话框禁用（如文字区折叠为 0）时不能留下悬空名牌。
    const presentation::DialogueBoxLayout parent;
    CHECK(!parent.enabled);
    const presentation::NameplateLayout layout =
        presentation::BuildNameplateLayout(ValidNameplate(), parent, 1280, 720);
    CHECK(!layout.enabled);
    CHECK(layout.x == 0 && layout.y == 0 && layout.w == 0 && layout.h == 0);
}

TEST(nameplate_rect_maps_exact_pixels) {
    const presentation::DialogueBoxLayout parent = ValidParent();
    const presentation::NameplateLayout layout =
        presentation::BuildNameplateLayout(ValidNameplate(), parent, 1280, 720);
    CHECK(layout.enabled);
    CHECK(layout.x == 154);
    CHECK(layout.y == 518);
    CHECK(layout.w == 384);
    CHECK(layout.h == 31);
}

TEST(nameplate_text_rect_absent_derives_inset) {
    const presentation::DialogueBoxLayout parent = ValidParent();
    NameplateManifest src = ValidNameplate();
    CHECK(!src.text_rect_present);
    const presentation::NameplateLayout layout =
        presentation::BuildNameplateLayout(src, parent, 1280, 720);
    CHECK(layout.enabled);
    CHECK(layout.text_x == 166);
    CHECK(layout.text_y == 524);
    CHECK(layout.text_w == 360);
    CHECK(layout.text_h == 19);
}

TEST(nameplate_invalid_rect_disables_only_nameplate) {
    const presentation::DialogueBoxLayout parent = ValidParent();
    NameplateManifest src = ValidNameplate();
    src.x = 1.2; // 归一化越界
    const presentation::NameplateLayout layout =
        presentation::BuildNameplateLayout(src, parent, 1280, 720);
    CHECK(!layout.enabled);
    CHECK(layout.x == 0 && layout.y == 0 && layout.w == 0 && layout.h == 0);
    CHECK(layout.text_x == 0 && layout.text_y == 0);
    CHECK(layout.text_w == 0 && layout.text_h == 0);
    CHECK(layout.alpha == 0);
    CHECK(layout.color.r == 0 && layout.color.g == 0 && layout.color.b == 0);
}

TEST(nameplate_present_invalid_text_rect_disables) {
    const presentation::DialogueBoxLayout parent = ValidParent();
    NameplateManifest src = ValidNameplate();
    src.text_rect_present = true;
    src.text_x = 0.1;
    src.text_y = 0.1;
    src.text_w = 0.0; // 声明了非法 text_rect，不能回退内缩
    src.text_h = 0.1;
    const presentation::NameplateLayout layout =
        presentation::BuildNameplateLayout(src, parent, 1280, 720);
    CHECK(!layout.enabled);
}

TEST(nameplate_zero_mapped_text_size_disables) {
    const presentation::DialogueBoxLayout parent = ValidParent();
    NameplateManifest src = ValidNameplate();
    src.text_rect_present = true;
    src.text_x = 0.1;
    src.text_y = 0.1;
    src.text_w = 0.00001; // 1280 * 0.00001 四舍五入为 0
    src.text_h = 0.1;
    const presentation::NameplateLayout layout =
        presentation::BuildNameplateLayout(src, parent, 1280, 720);
    CHECK(!layout.enabled);
}

TEST(nameplate_inherits_parent_color_and_opacity) {
    const presentation::DialogueBoxLayout parent = ValidParent();
    CHECK(parent.color.r == 18 && parent.color.g == 26 && parent.color.b == 74);
    NameplateManifest src = ValidNameplate();
    CHECK(src.color.empty());
    CHECK(src.opacity < 0.0);
    const presentation::NameplateLayout layout =
        presentation::BuildNameplateLayout(src, parent, 1280, 720);
    CHECK(layout.enabled);
    CHECK(layout.color == parent.color);
    CHECK(layout.alpha == parent.alpha);
}

TEST(nameplate_explicit_color_and_opacity) {
    const presentation::DialogueBoxLayout parent = ValidParent();
    NameplateManifest src = ValidNameplate();
    src.color = "rgb(1,2,3)";
    src.opacity = 0.5;
    const presentation::NameplateLayout layout =
        presentation::BuildNameplateLayout(src, parent, 1280, 720);
    CHECK(layout.enabled);
    CHECK(layout.color.r == 1 && layout.color.g == 2 && layout.color.b == 3);
    CHECK(layout.alpha == 128);
}

TEST(nameplate_invalid_color_falls_back_to_parent) {
    const presentation::DialogueBoxLayout parent = ValidParent();
    NameplateManifest src = ValidNameplate();
    src.color = "not-a-color";
    const presentation::NameplateLayout layout =
        presentation::BuildNameplateLayout(src, parent, 1280, 720);
    CHECK(layout.enabled);
    CHECK(layout.color == parent.color);
}

TEST(nameplate_text_color_defaults_to_body) {
    const presentation::DialogueBoxLayout parent = ValidParent();
    NameplateManifest src = ValidNameplate();
    CHECK(src.text_color.empty());
    const presentation::NameplateLayout layout =
        presentation::BuildNameplateLayout(src, parent, 1280, 720);
    const presentation::RgbColor expected = {234, 238, 248};
    CHECK(layout.enabled);
    CHECK(layout.text_color == expected);
}

TEST(manifest_parses_nameplate_fields) {
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(WithNameplate(R"json({
      "rect": [0.12, 0.72, 0.30, 0.043],
      "text_rect": [0.145, 0.723, 0.27, 0.035],
      "color": "rgb(18,26,74)",
      "text_color": "rgb(234,238,248)",
      "opacity": 0.5
    })json"), manifest, error) == ManifestStatus::Ok);
    CHECK(error.empty());

    const NameplateManifest &nameplate = manifest.dialogue_box.nameplate;
    CHECK(nameplate.present);
    CHECK(nameplate.x == 0.12);
    CHECK(nameplate.y == 0.72);
    CHECK(nameplate.w == 0.30);
    CHECK(nameplate.h == 0.043);
    CHECK(nameplate.text_rect_present);
    CHECK(nameplate.text_x == 0.145);
    CHECK(nameplate.text_y == 0.723);
    CHECK(nameplate.text_w == 0.27);
    CHECK(nameplate.text_h == 0.035);
    CHECK(nameplate.color == "rgb(18,26,74)");
    CHECK(nameplate.text_color == "rgb(234,238,248)");
    CHECK(nameplate.opacity == 0.5);
}

TEST(manifest_nameplate_without_rect_leaves_disabled) {
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(WithNameplate(R"json({"color":"rgb(18,26,74)"})json"),
                       manifest, error) == ManifestStatus::Ok);
    CHECK(manifest.dialogue_box.present);
    CHECK(!manifest.dialogue_box.nameplate.present);
}

TEST(manifest_nameplate_invalid_text_rect_disables) {
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(WithNameplate(R"json({
      "rect": [0.12, 0.72, 0.30, 0.043],
      "text_rect": [0.145, 0.723, 0.27]
    })json"), manifest, error) == ManifestStatus::Ok);
    CHECK(manifest.dialogue_box.present);
    CHECK(!manifest.dialogue_box.nameplate.present);
    CHECK(!manifest.dialogue_box.nameplate.text_rect_present);
}
