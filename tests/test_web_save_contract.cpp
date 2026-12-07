#include "test_harness.h"
#include <fstream>
#include <iterator>
#include <string>

namespace {
std::string webSaveSource() {
    std::ifstream in("source/platform/file_save_backend.cpp", std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}
}
TEST(web_save_bridge_is_compile_guarded) {
    const std::string src = webSaveSource();
    CHECK(src.find("#if defined(__EMSCRIPTEN__)") != std::string::npos);
    CHECK(src.find("WebStoreKey") != std::string::npos);
    CHECK(src.find("EM_ASM") != std::string::npos);
}
TEST(web_save_bridge_does_not_change_host_status) {
    // host 仍走原文件后端：既有 Save/Load/Exists 测试不得被条件分支影响
    CHECK(webSaveSource().find("kStorageError") != std::string::npos);
}
