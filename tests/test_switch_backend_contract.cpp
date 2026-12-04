// test_switch_backend_contract.cpp —— Switch 后端可 host 测试的纯逻辑单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt。
// switch_backend.cpp 含 <switch.h>，无法在 host 编译，因此这里只测 header-only 的去重判定。
#include "test_harness.h"

#include "platform/bgm_dedup.h"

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
