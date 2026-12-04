// test_vnview_contract.cpp —— VnView 平台无关注入契约的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt。
// VnView / ShellViewRenderer 需要 SDL 上下文，这里只验证注入回调与阅读设置的形状，
// 不构造 VnView 也不链接平台实现。
#include "test_harness.h"

#include "presentation/cue.h"
#include "presentation/reading_pace.h"
#include "presentation/stage.h"

#include <string>

namespace {

// 与 VnView 注入点同形的回调：调用后把参数记入静态变量，便于断言参数未错位
struct Shot {
    static std::string se_asset;
    static double se_volume;
    static std::string bgm_asset;
    static bool bgm_play;
    static int bgm_fade_ms;
    static bool bgm_loop;

    static void se(const std::string &asset_id, double volume, void *) {
        se_asset = asset_id;
        se_volume = volume;
    }
    static void bgm(const std::string &asset_id, bool play, int fade_ms, bool loop,
                    void *) {
        bgm_asset = asset_id;
        bgm_play = play;
        bgm_fade_ms = fade_ms;
        bgm_loop = loop;
    }
};

std::string Shot::se_asset;
double Shot::se_volume = 0.0;
std::string Shot::bgm_asset;
bool Shot::bgm_play = false;
int Shot::bgm_fade_ms = 0;
bool Shot::bgm_loop = false;

} // namespace

TEST(vnview_reading_pace_settings_default) {
    const presentation::ReadingSettings settings;
    CHECK(settings.text_speed == 1);
    CHECK(!settings.auto_advance);
}

TEST(vnview_injected_callbacks_shape) {
    presentation::PlaySeFn play_se = &Shot::se;
    presentation::PlayBgmFn play_bgm = &Shot::bgm;

    play_se("click.wav", 0.5, nullptr);
    CHECK(Shot::se_asset == "click.wav");
    CHECK(Shot::se_volume == 0.5);

    play_bgm("theme.ogg", true, 300, true, nullptr);
    CHECK(Shot::bgm_asset == "theme.ogg");
    CHECK(Shot::bgm_play);
    CHECK(Shot::bgm_fade_ms == 300);
    CHECK(Shot::bgm_loop);
}
