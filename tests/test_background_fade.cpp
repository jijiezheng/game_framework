#include "test_harness.h"
#include "presentation/background_fade.h"

TEST(fade_kind_crossfade_and_fadein_parse) {
    CHECK(presentation::parseFadeKind("crossfade") == presentation::FadeKind::CrossFade);
    CHECK(presentation::parseFadeKind("fade") == presentation::FadeKind::FadeIn);
    CHECK(presentation::parseFadeKind("fadein") == presentation::FadeKind::FadeIn);
}
TEST(fade_kind_unknown_and_empty_are_none) {
    CHECK(presentation::parseFadeKind("") == presentation::FadeKind::None);
    CHECK(presentation::parseFadeKind("wipe") == presentation::FadeKind::None);
    CHECK(presentation::parseFadeKind("CROSSFADE") == presentation::FadeKind::None);
}
TEST(fade_should_start_only_on_changed_asset_with_transition) {
    CHECK(!presentation::shouldStartFade("bg_a", "bg_a", true));
    CHECK(!presentation::shouldStartFade("bg_a", "bg_b", false));
    CHECK(presentation::shouldStartFade("bg_a", "bg_b", true));
}
TEST(fade_should_start_on_empty_prev) {
    CHECK(presentation::shouldStartFade("", "bg_sample", true));
}
TEST(fade_zero_duration_is_instant) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::CrossFade, 0);
    CHECK(!f.active());
    CHECK(f.alpha() == 255);
}
TEST(fade_alpha_advances_linearly) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::CrossFade, 400);
    f.advance(200);
    CHECK(f.alpha() == 127);
    CHECK(f.active());
}
TEST(fade_negative_and_excess_ms_clamp) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::CrossFade, 100);
    f.advance(-50);
    CHECK(f.alpha() == 0);
    f.advance(500);
    CHECK(!f.active());
    CHECK(f.alpha() == 255);
}
TEST(fade_advance_is_raw_ms) {
    presentation::BackgroundFade a, b;
    a.begin(presentation::FadeKind::FadeIn, 1000);
    a.advance(100);
    a.advance(100);
    b.begin(presentation::FadeKind::FadeIn, 1000);
    b.advance(200);
    CHECK(a.alpha() == b.alpha());
    CHECK(a.alpha() == 51);
}
TEST(fade_reset_cancels) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::CrossFade, 400);
    f.advance(200);
    f.reset();
    CHECK(!f.active());
    CHECK(f.kind() == presentation::FadeKind::None);
}
TEST(fade_begin_restarts_elapsed) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::CrossFade, 400);
    f.advance(200);
    f.begin(presentation::FadeKind::FadeIn, 400);
    CHECK(f.kind() == presentation::FadeKind::FadeIn);
    CHECK(f.alpha() == 0);
}
