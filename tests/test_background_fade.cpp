#include "test_harness.h"
#include "presentation/background_fade.h"

#include <climits>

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

TEST(fade_through_kind_parsed) {
    CHECK(presentation::parseFadeKind("fadethrough") ==
          presentation::FadeKind::FadeThrough);
    // 严格小写：大小写不符/空/未知类型都不解析为 FadeThrough。
    CHECK(presentation::parseFadeKind("FadeThrough") == presentation::FadeKind::None);
    CHECK(presentation::parseFadeKind("") == presentation::FadeKind::None);
    CHECK(presentation::parseFadeKind("wipe") == presentation::FadeKind::None);
}

TEST(fade_through_phase_split) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::FadeThrough, 400);
    // 起点：前半淡出，旧图 alpha=255。
    CHECK(f.isThroughOutPhase());
    CHECK(f.throughAlpha() == 255);
    CHECK(f.active());
    f.advance(200);
    // 中点 200 归后半：alpha=0（纯色衔接帧）。
    CHECK(!f.isThroughOutPhase());
    CHECK(f.throughAlpha() == 0);
    CHECK(f.active());
    f.advance(200);
    // 结束：新图 alpha=255、不再 active。
    CHECK(!f.active());
    CHECK(f.throughAlpha() == 255);
}

TEST(fade_through_monotonic) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::FadeThrough, 400);
    // 前半 [0,200) 每 100ms 抽样：alpha 单调降且 >0。
    int prev = 256;
    for (int t = 0; t < 200; t += 100) {
        if (t > 0) {
            f.advance(100);
        }
        CHECK(f.isThroughOutPhase());
        const int a = f.throughAlpha();
        CHECK(a >= 0 && a <= 255);
        CHECK(a > 0 && a < prev);
        prev = a;
    }
    // 中点：进入后半，alpha=0。
    f.advance(100);
    CHECK(!f.isThroughOutPhase());
    CHECK(f.throughAlpha() == 0);
    // 后半 [200,400] 每 100ms 抽样：alpha 单调升到 255。
    prev = -1;
    for (int t = 200; t <= 400; t += 100) {
        if (t > 200) {
            f.advance(100);
        }
        CHECK(!f.isThroughOutPhase());
        const int a = f.throughAlpha();
        CHECK(a >= 0 && a <= 255);
        CHECK(a > prev);
        prev = a;
    }
    CHECK(prev == 255);
}

TEST(fade_through_odd_duration) {
    // duration=401：前半 200ms、后半 201ms，两段分母均非 0，总时长精确。
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::FadeThrough, 401);
    CHECK(f.isThroughOutPhase());
    f.advance(199);
    CHECK(f.isThroughOutPhase()); // 199 < 200
    const int last_out = f.throughAlpha();
    CHECK(last_out > 0 && last_out < 255);
    f.advance(1); // elapsed=200 中点 → 后半，分母 201
    CHECK(!f.isThroughOutPhase());
    CHECK(f.throughAlpha() == 0);
    f.advance(201); // elapsed=401 结束，不除零
    CHECK(!f.active());
    CHECK(f.throughAlpha() == 255);
}

TEST(fade_through_tiny_duration) {
    // duration=1：前半为空，全程淡入，分母 duration-half=1 无除零。
    {
        presentation::BackgroundFade f;
        f.begin(presentation::FadeKind::FadeThrough, 1);
        CHECK(!f.isThroughOutPhase());
        const int a = f.throughAlpha();
        CHECK(a >= 0 && a <= 255);
        f.advance(1);
        CHECK(!f.active());
        CHECK(f.throughAlpha() == 255);
    }
    // duration=2：后半分母 1。
    {
        presentation::BackgroundFade f;
        f.begin(presentation::FadeKind::FadeThrough, 2);
        for (int i = 0; i <= 2; ++i) {
            if (i > 0) {
                f.advance(1);
            }
            const int a = f.throughAlpha();
            CHECK(a >= 0 && a <= 255);
        }
        CHECK(!f.active());
        CHECK(f.throughAlpha() == 255);
    }
    // duration=3：奇数极小值，两段分母均非 0。
    {
        presentation::BackgroundFade f;
        f.begin(presentation::FadeKind::FadeThrough, 3);
        for (int i = 0; i <= 3; ++i) {
            if (i > 0) {
                f.advance(1);
            }
            const int a = f.throughAlpha();
            CHECK(a >= 0 && a <= 255);
        }
        CHECK(!f.active());
        CHECK(f.throughAlpha() == 255);
    }
}

TEST(fade_through_large_duration) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::FadeThrough, INT_MAX);
    // 大 elapsed：elapsed*255 超过 32 位，靠 long long 中间量防溢出。
    // 精确值断言：若乘积先窄化为 int，截断后结果不同，区间断言无法识别。
    f.advance(INT_MAX / 4);            // elapsed = 536870911, half = 1073741823
    CHECK(f.isThroughOutPhase());
    const int a = f.throughAlpha();     // 255 - 536870911*255/1073741823 = 128
    CHECK(a == 128);
    // 再推进 INT_MAX/2：累计值不溢出，进入淡入段。
    f.advance(INT_MAX / 2);            // elapsed = 1610612734
    CHECK(!f.isThroughOutPhase());
    const int b = f.throughAlpha();     // (1610612734-1073741823)*255/1073741824 = 127
    CHECK(b == 127);
}

TEST(fade_through_reset_instant) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::FadeThrough, 400);
    f.advance(100);
    f.reset();
    CHECK(!f.isThroughOutPhase());
    CHECK(f.throughAlpha() == 255);
    CHECK(f.kind() == presentation::FadeKind::None);
}

TEST(fade_through_zero_duration_instant) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::FadeThrough, 0);
    CHECK(!f.active());
    CHECK(!f.isThroughOutPhase());
    CHECK(f.throughAlpha() == 255);
}

TEST(fade_through_negative_excess_clamp) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::FadeThrough, 100);
    f.advance(-50); // 负值按 0 处理
    CHECK(f.isThroughOutPhase());
    const int a = f.throughAlpha();
    CHECK(a >= 0 && a <= 255);
    f.advance(1000); // 超长钳到 duration
    CHECK(!f.active());
    const int b = f.throughAlpha();
    CHECK(b >= 0 && b <= 255);
    CHECK(b == 255);
}
