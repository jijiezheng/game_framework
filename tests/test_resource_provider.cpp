// test_resource_provider.cpp —— Task 2 资源提供者接口测试
#include "test_harness.h"
#include "platform/filesystem_provider.h"

TEST(provider_reads_existing_file) {
    FilesystemResourceProvider provider;
    std::string out;
    CHECK(provider.read("docs/framework-game-contract.md", out));
    CHECK(out.find("format_version") != std::string::npos);
}

TEST(provider_missing_file_returns_false) {
    FilesystemResourceProvider provider;
    std::string out = "stale";
    CHECK(!provider.read("docs/does_not_exist.md", out));
    CHECK(out.empty());
}
