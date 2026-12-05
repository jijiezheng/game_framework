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

struct ReadOnlyProvider : IResourceProvider {
    bool read(const std::string &path, std::string &out) const override {
        if (path == "known") { out = "data"; return true; }
        out.clear();
        return false;
    }
};

TEST(provider_default_exists_falls_back_to_read) {
    ReadOnlyProvider provider;
    CHECK(provider.exists("known"));
    CHECK(!provider.exists("unknown"));
}

TEST(provider_filesystem_exists_detects_presence) {
    FilesystemResourceProvider provider;
    CHECK(provider.exists("docs/framework-game-contract.md"));
    CHECK(!provider.exists("docs/does_not_exist.md"));
}
