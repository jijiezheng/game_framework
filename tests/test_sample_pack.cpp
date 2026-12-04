// test_sample_pack.cpp —— Task 1 样例包骨架与占位资源测试
// 本文件由 test_main.cpp 直接包含，不加入 CMake 源文件列表
#include "test_harness.h"
#include "gamepack/game_pack.h"
#include "manifest/manifest.h"
#include "platform/filesystem_provider.h"

#include <string>

TEST(sample_pack_manifest_loads) {
    FilesystemResourceProvider provider;
    GamePack pack;
    std::string error;
    CHECK(LoadGamePack("examples/sample_gamepack", provider, pack, error));
    CHECK(pack.manifest.format_version == 1);
    CHECK(pack.manifest.title == "sample");
    CHECK(pack.manifest.entry == "script/story.graph.json");
    CHECK(pack.manifest.font == "font/sample.otf");
}

TEST(sample_pack_assets_resolve_and_exist) {
    FilesystemResourceProvider provider;
    GamePack pack;
    std::string error;
    CHECK(LoadGamePack("examples/sample_gamepack", provider, pack, error));
    const char *ids[] = {"bg_sample", "bgm_sample", "se_click"};
    for (int i = 0; i < 3; ++i) {
        std::string path;
        CHECK(ResolveAsset(pack.manifest, ids[i], path));
        std::string bytes;
        CHECK(provider.read(JoinPath(pack.root, path), bytes));
        CHECK(!bytes.empty());
    }
    std::string font_bytes;
    CHECK(provider.read(JoinPath(pack.root, pack.manifest.font), font_bytes));
    CHECK(font_bytes.size() > 1024);
}
