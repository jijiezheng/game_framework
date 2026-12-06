// test_switch_backend_contract.cpp —— Switch 后端可 host 测试的纯逻辑单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt。
// switch_backend.cpp 含 <switch.h>，无法在 host 编译，因此这里只测 header-only 的去重判定。
#include "test_harness.h"

#include "platform/bgm_dedup.h"
#include "platform/platform_backend.h"

#include <string>

TEST(switch_backend_same_bgm_is_deduped) {
    CHECK(ShouldPlayBgm("a.wav", "a.wav", true) == false);
}

TEST(switch_backend_new_bgm_is_played) {
    CHECK(ShouldPlayBgm("b.wav", "a.wav", true) == true);
}

TEST(switch_backend_stop_is_always_applied) {
    CHECK(ShouldPlayBgm("a.wav", "a.wav", false) == true);
}

TEST(switch_backend_empty_request_never_plays) {
    // 空路径表示停止/清场，不去重：即使 active_ 同名也必须允许调用方清理
    CHECK(ShouldPlayBgm("", "a.wav", true) == true);
}

TEST(switch_backend_ended_bgm_is_replayed) {
    // 非循环 BGM 自然结束后 active_ 仍保留路径，但音乐已停：同名请求必须重播
    CHECK(ShouldPlayBgm("a.wav", "a.wav", true, false) == true);
}

TEST(input_mask_save_bit_is_distinct) {
    platform::InputMask save = platform::kInputSave;  // 非常量，避免 CHECK 的常量表达式告警
    CHECK(save == 128);
    CHECK((save & platform::kInputConfirm) == 0);
    CHECK((save & platform::kInputCancel) == 0);
    CHECK((save & platform::kInputUp) == 0);
    CHECK((save & platform::kInputDown) == 0);
    CHECK((save & platform::kInputLeft) == 0);
    CHECK((save & platform::kInputRight) == 0);
    CHECK((save & platform::kInputPlus) == 0);
}

namespace {

std::string g_voice_path;
bool g_voice_interrupt = false;
int g_voice_calls = 0;
int g_stop_all_se_calls = 0;

// host 不链接 <switch.h>：用最小测试替身验证 AudioSink 的语音契约
struct VoiceProbe : platform::AudioSink {
    virtual void playBgm(const std::string &, bool, int, bool) {}
    virtual void playSe(const std::string &, double) {}
    virtual void setVolumes(int, int) {}
    virtual const std::string &activeBgmPath() const {
        static const std::string empty;
        return empty;
    }
    virtual void playVoice(const std::string &path, bool interrupt_previous) override {
        g_voice_path = path;
        g_voice_interrupt = interrupt_previous;
        ++g_voice_calls;
    }
    virtual void stopAllSe() override {
        ++g_stop_all_se_calls;
    }
};

} // namespace

TEST(audio_sink_has_voice_interface) {
    VoiceProbe probe;
    probe.playVoice("sdmc:/voice/test.ogg", true);
    CHECK(g_voice_calls == 1);
    CHECK(g_voice_path == "sdmc:/voice/test.ogg");
    CHECK(g_voice_interrupt == true);
}

TEST(audio_sink_has_stop_all_se_interface) {
    VoiceProbe probe;
    probe.stopAllSe();
    CHECK(g_stop_all_se_calls == 1);
}
