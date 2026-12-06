// test_character_layout.cpp —— 立绘分层定位纯逻辑单测（host，无 SDL 依赖）
#include "test_harness.h"
#include "presentation/character_layout.h"

#include <climits>
#include <cmath>

TEST(anchor_fraction_all_nine) {
    struct Case {
        presentation::Anchor anchor;
        double x, y;
    };
    const Case cases[] = {
        {presentation::Anchor::TopLeft, 0.0, 0.0},
        {presentation::Anchor::Top, 0.5, 0.0},
        {presentation::Anchor::TopRight, 1.0, 0.0},
        {presentation::Anchor::Left, 0.0, 0.5},
        {presentation::Anchor::Center, 0.5, 0.5},
        {presentation::Anchor::Right, 1.0, 0.5},
        {presentation::Anchor::BottomLeft, 0.0, 1.0},
        {presentation::Anchor::Bottom, 0.5, 1.0},
        {presentation::Anchor::BottomRight, 1.0, 1.0},
    };
    for (std::size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const presentation::AnchorFrac f =
            presentation::anchorFraction(cases[i].anchor);
        CHECK(f.x == cases[i].x);
        CHECK(f.y == cases[i].y);
    }
}

TEST(layer_rect_bottom_center_matches_legacy_position) {
    const presentation::Rect r = presentation::layerRect(
        400, 768, 0.5, 1.0, 1.0, presentation::Anchor::Bottom, 1280, 720);
    CHECK(r.w == 400);
    CHECK(r.h == 768);
    CHECK(r.x == 440);
    CHECK(r.y == -48);
}

TEST(layer_rect_center_and_topleft) {
    const presentation::Rect center = presentation::layerRect(
        100, 100, 0.5, 0.5, 2.0, presentation::Anchor::Center, 1280, 720);
    CHECK(center.w == 200);
    CHECK(center.h == 200);
    CHECK(center.x == 540);
    CHECK(center.y == 260);

    const presentation::Rect top_left = presentation::layerRect(
        200, 100, 0.25, 0.1, 1.5, presentation::Anchor::TopLeft, 1280, 720);
    CHECK(top_left.w == 300);
    CHECK(top_left.h == 150);
    CHECK(top_left.x == 320);
    CHECK(top_left.y == 72);
}

TEST(layer_rect_preserves_negative_coordinates) {
    // 原作角色可宽于/高于屏幕，右侧/下方锚点产生负坐标属预期，不做夹紧。
    const presentation::Rect r = presentation::layerRect(
        100, 100, 0.0, 0.0, 1.0, presentation::Anchor::Right, 1280, 720);
    CHECK(r.x == -100);
    CHECK(r.y == -50);
}

TEST(layer_rect_clamps_normalized_position) {
    const presentation::Rect hi = presentation::layerRect(
        10, 10, 2.0, -5.0, 1.0, presentation::Anchor::TopLeft, 1280, 720);
    CHECK(hi.x == 1280);
    CHECK(hi.y == 0);
}

TEST(layer_rect_scale_fallback_and_clamp) {
    // scale<=0 / 非有限 → 1.0；超大 → 100。
    const presentation::Rect one = presentation::layerRect(
        10, 20, 0.0, 0.0, 0.0, presentation::Anchor::TopLeft, 1280, 720);
    CHECK(one.w == 10);
    CHECK(one.h == 20);

    const presentation::Rect nan_scale = presentation::layerRect(
        10, 20, 0.0, 0.0, std::nan(""), presentation::Anchor::TopLeft, 1280, 720);
    CHECK(nan_scale.w == 10);
    CHECK(nan_scale.h == 20);

    const presentation::Rect capped = presentation::layerRect(
        10, 20, 0.0, 0.0, 1000.0, presentation::Anchor::TopLeft, 1280, 720);
    CHECK(capped.w == 1000);
    CHECK(capped.h == 2000);
}

TEST(layer_rect_nonfinite_position_falls_back) {
    const double inf = std::numeric_limits<double>::infinity();
    const presentation::Rect r = presentation::layerRect(
        100, 100, inf, -inf, 1.0, presentation::Anchor::Bottom, 1280, 720);
    // x → 0.5, y → 1.0，anchor bottom (0.5,1)
    CHECK(r.x == 590);
    CHECK(r.y == 620);
}

TEST(layer_rect_invalid_inputs_return_zero_rect) {
    const presentation::Rect no_w =
        presentation::layerRect(0, 10, 0, 0, 1, presentation::Anchor::Center, 1280, 720);
    CHECK(no_w.x == 0 && no_w.y == 0 && no_w.w == 0 && no_w.h == 0);
    const presentation::Rect no_screen =
        presentation::layerRect(10, 10, 0, 0, 1, presentation::Anchor::Center, 0, 720);
    CHECK(no_screen.x == 0 && no_screen.y == 0 && no_screen.w == 0 && no_screen.h == 0);
}

TEST(layer_rect_large_texture_does_not_overflow) {
    // tex_w=INT_MAX, scale=100 → 乘积远超 int，靠 long long 中间量钳到 INT_MAX。
    const presentation::Rect r = presentation::layerRect(
        INT_MAX, 10, 0.0, 0.0, 100.0, presentation::Anchor::TopLeft, 1280, 720);
    CHECK(r.w == INT_MAX);
    CHECK(r.h == 1000);
    CHECK(r.x == 0);
    CHECK(r.y == 0);
}

TEST(character_less_orders_by_z_then_slot) {
    presentation::CharacterSpec a, b;
    a.slot = "2";
    a.z = 1;
    b.slot = "1";
    b.z = 2;
    CHECK(presentation::characterLess(a, b));
    CHECK(!presentation::characterLess(b, a));

    b.z = 1;
    CHECK(presentation::characterLess(b, a));
    CHECK(!presentation::characterLess(a, b));

    // z/slot 相同 → 双向 false（严格弱序）
    a.slot = "same";
    b.slot = "same";
    CHECK(!presentation::characterLess(a, b));
    CHECK(!presentation::characterLess(b, a));
}

TEST(character_less_allows_negative_z) {
    presentation::CharacterSpec a, b;
    a.slot = "x";
    a.z = -3;
    b.slot = "a";
    b.z = 0;
    CHECK(presentation::characterLess(a, b));
}
