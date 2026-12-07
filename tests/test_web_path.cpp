#include "test_harness.h"
#include "platform/web_path.h"
#include <string>

TEST(web_virtual_path_maps_sdmc) {
    CHECK(platform::WebVirtualPath("sdmc:/game_dev/packs/index.json") ==
          "/sdmc:/game_dev/packs/index.json");
}
TEST(web_virtual_path_maps_romfs) {
    CHECK(platform::WebVirtualPath("romfs:/packs/index.json") ==
          "/romfs:/packs/index.json");
}
TEST(web_virtual_path_keeps_absolute_and_relative) {
    CHECK(platform::WebVirtualPath("/already/absolute") == "/already/absolute");
    CHECK(platform::WebVirtualPath("relative/path") == "relative/path");
}
TEST(web_store_key_is_stable) {
    CHECK(platform::WebStoreKey("sdmc:/game_dev_save.json") ==
          "vn_framework_store:sdmc:/game_dev_save.json");
}
