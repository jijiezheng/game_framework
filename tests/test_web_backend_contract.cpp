#include "test_harness.h"
#include <fstream>
#include <iterator>
#include <string>

namespace {
std::string webBackendHeader() {
    std::ifstream in("source/platform/web_backend.h", std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}
}
TEST(web_backend_header_is_platform_neutral) {
    const std::string h = webBackendHeader();
    CHECK(h.find("#include \"platform/platform_backend.h\"") != std::string::npos);
    CHECK(h.find("SDL_") == std::string::npos);
    CHECK(h.find("switch.h") == std::string::npos);
}
TEST(web_backend_header_declares_all_backend_methods) {
    const std::string h = webBackendHeader();
    CHECK(h.find("virtual bool init()") != std::string::npos);
    CHECK(h.find("virtual platform::InputMask pollInput()") != std::string::npos);
    CHECK(h.find("virtual void present()") != std::string::npos);
    CHECK(h.find("virtual platform::AudioSink *audio()") != std::string::npos);
    CHECK(h.find("virtual bool readFile(") != std::string::npos);
}
TEST(web_audio_is_shared_with_switch) {
    std::ifstream in("source/platform/switch_backend.cpp", std::ios::binary);
    const std::string src((std::istreambuf_iterator<char>(in)),
                          std::istreambuf_iterator<char>());
    CHECK(src.find("SdlAudioSink") != std::string::npos);
    CHECK(src.find("class SwitchBackend::SwitchAudioSink") == std::string::npos);
}
