// test_reading_pace.cpp —— 平台无关阅读节奏规则的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
#include "test_harness.h"

#include "presentation/reading_pace.h"

namespace {

using presentation::ReadingPace;
using presentation::ReadingSettings;

} // namespace

TEST(reading_pace_speed_scales_delta) {
    CHECK(ReadingPace(ReadingSettings(0, false)).scaledDeltaMs(100) == 50);
    CHECK(ReadingPace(ReadingSettings(1, false)).scaledDeltaMs(100) == 100);
    CHECK(ReadingPace(ReadingSettings(2, false)).scaledDeltaMs(100) == 150);
    CHECK(ReadingPace(ReadingSettings(3, false)).scaledDeltaMs(100) == 200);
}

TEST(reading_pace_speed_clamped) {
    CHECK(ReadingPace(ReadingSettings(-5, false)).scaledDeltaMs(100) == 50);
    CHECK(ReadingPace(ReadingSettings(9, false)).scaledDeltaMs(100) == 200);
}

TEST(reading_pace_auto_advance_threshold) {
    ReadingPace pace(ReadingSettings(1, true));
    CHECK(pace.shouldAutoAdvance(700) == false);
    CHECK(pace.shouldAutoAdvance(799) == false);
    CHECK(pace.shouldAutoAdvance(1) == true);
    CHECK(pace.shouldAutoAdvance(1500) == true);
    // 命中后必须归零：若不归零，1499 会与旧的 1500 累计而立即命中
    CHECK(pace.shouldAutoAdvance(1499) == false);
    CHECK(pace.shouldAutoAdvance(1) == true);
}

TEST(reading_pace_input_resets_timer) {
    ReadingPace pace(ReadingSettings(1, true));
    CHECK(pace.shouldAutoAdvance(1000) == false);
    pace.observeInput(true);
    CHECK(pace.shouldAutoAdvance(1000) == false);
    CHECK(pace.shouldAutoAdvance(500) == true);
}

TEST(reading_pace_disabled_never_advances) {
    ReadingPace pace(ReadingSettings(1, false));
    for (int i = 0; i < 10; ++i) {
        CHECK(pace.shouldAutoAdvance(10000) == false);
    }
}
