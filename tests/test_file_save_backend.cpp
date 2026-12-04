// test_file_save_backend.cpp —— 平台层文件 SaveBackend 测试
// 由 test_main.cpp 直接 include，不新增 CMake target
#include "test_harness.h"
#include "platform/file_save_backend.h"

#include <cstdio>
#include <fstream>
#include <string>

namespace {

const char *kStorePath = "tests/build/save_backend_test.json";
const char *kBadPath = "tests/build/no_such_dir_for_save_backend/save.json";
const char *kDirPath = "tests/build";  // 已存在但不可作为存储文件打开

} // namespace

TEST(file_backend_save_load_exists_roundtrip) {
    std::remove(kStorePath);
    FileSaveBackend backend(kStorePath, "");
    CHECK(backend.Save("global", "x") == Status::Ok);
    std::string out = "stale";
    CHECK(backend.Load("global", out) == Status::Ok);
    CHECK(out == "x");
    bool exists = false;
    CHECK(backend.Exists("global", exists) == Status::Ok);
    CHECK(exists);
}

TEST(file_backend_missing_key_returns_node_not_found) {
    std::remove(kStorePath);
    FileSaveBackend backend(kStorePath, "");
    std::string out = "stale";
    CHECK(backend.Load("slot_0", out) == Status::NodeNotFound);
    CHECK(out == "stale");
    bool exists = true;
    CHECK(backend.Exists("slot_0", exists) == Status::Ok);
    CHECK(!exists);
}

TEST(file_backend_prefix_isolates_keys) {
    std::remove(kStorePath);
    FileSaveBackend pack_a(kStorePath, "packs/a/");
    FileSaveBackend pack_b(kStorePath, "packs/b/");
    CHECK(pack_a.Save("slot_0", "from_a") == Status::Ok);
    CHECK(pack_b.Save("slot_0", "from_b") == Status::Ok);

    std::string out = "stale";
    CHECK(pack_a.Load("slot_0", out) == Status::Ok);
    CHECK(out == "from_a");
    out = "stale";
    CHECK(pack_b.Load("slot_0", out) == Status::Ok);
    CHECK(out == "from_b");
}

TEST(file_backend_corrupt_file_returns_invalid_session_state) {
    std::remove(kStorePath);
    std::ofstream raw(kStorePath, std::ios::binary | std::ios::trunc);
    raw.write("not json", 8);
    raw.close();

    FileSaveBackend backend(kStorePath, "");
    std::string out = "stale";
    CHECK(backend.Load("global", out) == Status::InvalidSessionState);
    CHECK(out == "stale");
    bool exists = true;
    CHECK(backend.Exists("global", exists) == Status::InvalidSessionState);
}

TEST(file_backend_bad_path_reports_error) {
    std::remove(kStorePath);
    std::remove(kBadPath);
    FileSaveBackend backend(kBadPath, "");
    CHECK(backend.Save("global", "x") != Status::Ok);
}

TEST(file_backend_unreadable_store_returns_error) {
    FileSaveBackend backend(kDirPath, "");
    std::string out = "stale";
    CHECK(backend.Load("global", out) == Status::InvalidSessionState);
    CHECK(out == "stale");
    bool exists = true;
    CHECK(backend.Exists("global", exists) == Status::InvalidSessionState);
}
