// test_character_content.cpp —— CharacterSpec 新字段解析与 Stage 快照携带单测
#include "test_harness.h"

#include "presentation/content.h"
#include "presentation/stage.h"

#include <cmath>
#include <string>

namespace {

presentation::ContentView parse(const std::string &raw) {
    return presentation::parseContent(raw);
}

} // namespace

TEST(character_content_parses_full_transform) {
    const presentation::ContentView v = parse(
        R"({"scene":{"characters":[{"slot":"1","actorId":"A","appearanceId":"a",)"
        R"("x":0.3,"y":0.9,"scale":1.5,"anchor":"bottomleft","z":5)"
        R"(,"layers":[{"assetId":"body"}]}]}})");
    CHECK(v.valid);
    CHECK(v.scene.characters.size() == 1);
    const presentation::CharacterSpec &c = v.scene.characters[0];
    CHECK(c.slot == "1");
    CHECK(c.actor_id == "A");
    CHECK(c.appearance_id == "a");
    CHECK(c.transform_present);
    CHECK(c.x == 0.3);
    CHECK(c.y == 0.9);
    CHECK(c.scale == 1.5);
    CHECK(c.anchor == presentation::Anchor::BottomLeft);
    CHECK(c.z == 5);
    CHECK(c.layers.size() == 1);
    CHECK(c.layers[0].asset_id == "body");
    CHECK(!c.layers[0].transform_present);
}

TEST(character_content_defaults_when_undeclared) {
    const presentation::ContentView v = parse(
        R"({"scene":{"characters":[{"slot":"1","actorId":"A"}]}})");
    const presentation::CharacterSpec &c = v.scene.characters[0];
    CHECK(!c.transform_present);
    CHECK(c.x == 0.5);
    CHECK(c.y == 1.0);
    CHECK(c.scale == 1.0);
    CHECK(c.anchor == presentation::Anchor::Bottom);
    CHECK(c.z == 0);
    CHECK(c.layers.empty());
}

TEST(character_content_clamps_invalid_numbers) {
    const presentation::ContentView v = parse(
        R"({"scene":{"characters":[{"slot":"1",)"
        R"("x":2.5,"y":-1.0,"scale":0.0,"z":2147483648}]}})");
    const presentation::CharacterSpec &c = v.scene.characters[0];
    CHECK(c.transform_present); // x/y 声明有效
    CHECK(c.x == 1.0);
    CHECK(c.y == 0.0);
    CHECK(c.scale == 1.0);      // scale<=0 回退
    CHECK(c.z == 0);            // 超 int 范围回退
}

TEST(character_content_clamps_large_finite_and_bad_anchor) {
    // 有限超大数按设计钳位（x→1.0、scale→100），不是判非法；
    // anchor 严格小写，"BOTTOM" 非法回退 Bottom。
    const presentation::ContentView v = parse(
        R"({"scene":{"characters":[{"slot":"1",)"
        R"("x":1e300,"anchor":"BOTTOM","scale":1e300}]}})");
    const presentation::CharacterSpec &c = v.scene.characters[0];
    CHECK(c.transform_present);
    CHECK(c.x == 1.0);
    CHECK(c.scale == 100.0);
    CHECK(c.anchor == presentation::Anchor::Bottom);
}

TEST(character_content_parses_all_anchor_names) {
    const presentation::ContentView v = parse(
        R"({"scene":{"characters":[)"
        R"({"slot":"1","anchor":"topleft"},)"
        R"({"slot":"2","anchor":"top"},)"
        R"({"slot":"3","anchor":"topright"},)"
        R"({"slot":"4","anchor":"left"},)"
        R"({"slot":"5","anchor":"center"},)"
        R"({"slot":"6","anchor":"right"},)"
        R"({"slot":"7","anchor":"bottomleft"},)"
        R"({"slot":"8","anchor":"bottom"},)"
        R"({"slot":"9","anchor":"bottomright"}]}})");
    CHECK(v.scene.characters.size() == 9);
    const presentation::Anchor expected[] = {
        presentation::Anchor::TopLeft, presentation::Anchor::Top,
        presentation::Anchor::TopRight, presentation::Anchor::Left,
        presentation::Anchor::Center, presentation::Anchor::Right,
        presentation::Anchor::BottomLeft, presentation::Anchor::Bottom,
        presentation::Anchor::BottomRight,
    };
    for (std::size_t i = 0; i < v.scene.characters.size(); ++i) {
        CHECK(v.scene.characters[i].anchor == expected[i]);
    }
}

TEST(character_content_layer_transform_inherits_or_overrides) {
    const std::string raw =
        R"({"scene":{"characters":[{"slot":"1","x":0.2,"y":0.8,)"
        R"("layers":[)"
        R"({"assetId":"body"},)"
        R"({"assetId":"face","x":0.4,"y":0.7,"scale":0.5,"anchor":"topleft"},)"
        R"({"assetId":"bad","x":0.9})"
        R"(]}]}})";
    const presentation::ContentView v = parse(raw);
    const presentation::CharacterSpec &c = v.scene.characters[0];
    CHECK(c.layers.size() == 3);
    CHECK(c.layers[0].asset_id == "body");
    CHECK(!c.layers[0].transform_present);
    CHECK(c.layers[1].transform_present);
    CHECK(c.layers[1].x == 0.4);
    CHECK(c.layers[1].y == 0.7);
    CHECK(c.layers[1].scale == 0.5);
    CHECK(c.layers[1].anchor == presentation::Anchor::TopLeft);
    // all-or-nothing：只写 x 不构成有效层级变换
    CHECK(!c.layers[2].transform_present);
    CHECK(c.layers[2].asset_id == "bad");
}

TEST(character_content_skips_non_object_layers) {
    const presentation::ContentView v = parse(
        R"({"scene":{"characters":[{"slot":"1",)"
        R"("layers":[123,"text",{"assetId":"ok"}]}]}})");
    CHECK(v.scene.characters[0].layers.size() == 1);
    CHECK(v.scene.characters[0].layers[0].asset_id == "ok");
}

TEST(character_content_layers_non_array_ignored) {
    const presentation::ContentView v = parse(
        R"({"scene":{"characters":[{"slot":"1","layers":"bad"}]}})");
    CHECK(v.scene.characters[0].layers.empty());
}

TEST(character_content_old_shape_unchanged) {
    const presentation::ContentView v = parse(
        R"({"scene":{"characters":[{"slot":"1","actorId":"A",)"
        R"("appearanceId":"a","motion":"m","dimmed":true}]}})");
    const presentation::CharacterSpec &c = v.scene.characters[0];
    CHECK(c.motion == "m");
    CHECK(c.dimmed);
    CHECK(!c.transform_present);
    CHECK(c.layers.empty());
}

TEST(character_snapshot_slot_overwrite_replaces_layers) {
    presentation::Stage stage(presentation::StageLayout(1140, 14, 5), FixedMeasure,
                              nullptr, NoPlay, nullptr);
    Graph graph = MakeChoiceChain({
        R"({"scene":{"characters":[{"slot":"1","x":0.2,)"
        R"("layers":[{"assetId":"body"},{"assetId":"face"}]}]},)"
        R"("dialogue":{"text":"a"}})",
        R"({"scene":{"characters":[{"slot":"1","x":0.6,)"
        R"("layers":[{"assetId":"new"}]}]},)"
        R"("dialogue":{"text":"b"}})"});
    CHECK(stage.load(graph));
    const presentation::StagePresentation &p1 = stage.presentation();
    CHECK(p1.characters.size() == 1);
    CHECK(p1.characters[0].x == 0.2);
    CHECK(p1.characters[0].layers.size() == 2);

    CHECK(stage.handle(presentation::StageInput::Advance));
    const presentation::StagePresentation &p2 = stage.presentation();
    CHECK(p2.characters.size() == 1);
    CHECK(p2.characters[0].x == 0.6);
    CHECK(p2.characters[0].layers.size() == 1);
    CHECK(p2.characters[0].layers[0].asset_id == "new");
}

TEST(character_snapshot_keeps_previous_layers_when_undeclared) {
    presentation::Stage stage(presentation::StageLayout(1140, 14, 5), FixedMeasure,
                              nullptr, NoPlay, nullptr);
    Graph graph = MakeChoiceChain({
        R"({"scene":{"characters":[{"slot":"1","layers":[{"assetId":"body"}]}]},)"
        R"("dialogue":{"text":"a"}})",
        R"({"dialogue":{"text":"b"}})"});
    CHECK(stage.load(graph));
    CHECK(stage.handle(presentation::StageInput::Advance));
    CHECK(stage.presentation().characters.size() == 1);
    CHECK(stage.presentation().characters[0].layers.size() == 1);
}
