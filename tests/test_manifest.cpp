// test_manifest.cpp —— Task 1 manifest 契约解析测试
#include "test_harness.h"
#include "manifest/manifest.h"

#include <string>

namespace {

const char *kRequiredFields = R"json({
  "format_version": 1,
  "title": "fixture",
  "entry": "script/story.graph.json"
})json";

} // namespace

TEST(manifest_parses_required_fields) {
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(kRequiredFields, manifest, error) == ManifestStatus::Ok);
    CHECK(manifest.title == "fixture");
    CHECK(manifest.entry == "script/story.graph.json");
}

TEST(manifest_font_size_defaults_to_30) {
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(kRequiredFields, manifest, error) == ManifestStatus::Ok);
    CHECK(manifest.font_size == 30);
}

TEST(manifest_font_size_parsed_and_clamped) {
    Manifest manifest;
    std::string error;
    const std::string prefix =
        R"json({"format_version":1,"title":"fixture","entry":"script/story.graph.json","font_size":)json";

    CHECK(LoadManifest(prefix + R"json(34})json", manifest, error) == ManifestStatus::Ok);
    CHECK(manifest.font_size == 34);

    CHECK(LoadManifest(prefix + R"json(5})json", manifest, error) == ManifestStatus::Ok);
    CHECK(manifest.font_size == 12);

    CHECK(LoadManifest(prefix + R"json(100})json", manifest, error) == ManifestStatus::Ok);
    CHECK(manifest.font_size == 72);

    CHECK(LoadManifest(prefix + R"json("big"})json", manifest, error) == ManifestStatus::Ok);
    CHECK(manifest.font_size == 30);
}

TEST(manifest_system_menu_absent_yields_defaults) {
    const std::string raw = R"({"format_version":1,"title":"T","entry":"e"})";
    Manifest m; std::string err;
    CHECK(LoadManifest(raw, m, err) == ManifestStatus::Ok);
    CHECK(!m.system_menu.present);
    CHECK(m.system_menu.items.empty());
}
TEST(manifest_system_menu_parses_items) {
    const std::string raw = R"({"format_version":1,"title":"T","entry":"e",
      "system_menu":{"title":"菜单","items":[
        {"label":"存档","action":"menu:save"},
        {"label":"x","action":"bogus"},
        {"action":"menu:load"}]}})";
    Manifest m; std::string err;
    CHECK(LoadManifest(raw, m, err) == ManifestStatus::Ok);
    CHECK(m.system_menu.present);
    CHECK(m.system_menu.title == "菜单");
    CHECK(m.system_menu.items.size() == 3);
    CHECK(m.system_menu.items[0].label == "存档");
    CHECK(m.system_menu.items[0].action == "menu:save");
    CHECK(m.system_menu.items[2].label.empty());
}
TEST(manifest_system_menu_invalid_falls_back) {
    const std::string raw = R"({"format_version":1,"title":"T","entry":"e",
      "system_menu":42})";
    Manifest m; std::string err;
    CHECK(LoadManifest(raw, m, err) == ManifestStatus::Ok);
    CHECK(!m.system_menu.present);
}

TEST(manifest_unsupported_version_returns_error) {
    const char *raw = R"json({
  "format_version": 2,
  "title": "fixture",
  "entry": "script/story.graph.json"
})json";
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(raw, manifest, error) == ManifestStatus::UnsupportedVersion);
    CHECK(!error.empty());
}

TEST(manifest_missing_entry_returns_error) {
    const char *raw = R"json({
  "format_version": 1,
  "title": "fixture"
})json";
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(raw, manifest, error) == ManifestStatus::MissingField);
    CHECK(!error.empty());
}

TEST(manifest_ignores_unknown_fields) {
    const char *raw = R"json({
  "format_version": 1,
  "title": "fixture",
  "entry": "script/story.graph.json",
  "future_field": 123
})json";
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(raw, manifest, error) == ManifestStatus::Ok);
}

TEST(manifest_resolves_asset) {
    const char *raw = R"json({
  "format_version": 1,
  "title": "fixture",
  "entry": "script/story.graph.json",
  "assets": { "bg_room": "gfx/bg/room.png" }
})json";
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(raw, manifest, error) == ManifestStatus::Ok);
    std::string path;
    CHECK(ResolveAsset(manifest, "bg_room", path));
    CHECK(path == "gfx/bg/room.png");
}

TEST(manifest_missing_asset_returns_false) {
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(kRequiredFields, manifest, error) == ManifestStatus::Ok);
    std::string path = "stale";
    CHECK(!ResolveAsset(manifest, "not_there", path));
    CHECK(path.empty());
}

TEST(manifest_without_assets_still_loads) {
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(kRequiredFields, manifest, error) == ManifestStatus::Ok);
    CHECK(manifest.assets.empty());
}

TEST(manifest_credits_parse_and_ignore_bad_entries) {
    const char *raw = R"json({
  "format_version": 1,
  "title": "fixture",
  "entry": "script/story.graph.json",
  "credits": [
    { "role": "编剧", "name": "甲" },
    { "role": 1, "name": "乙" },
    { "role": "美术" }
  ]
})json";
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(raw, manifest, error) == ManifestStatus::Ok);
    CHECK(manifest.credits.size() == 1);
    CHECK(manifest.credits[0].role == "编剧");
    CHECK(manifest.credits[0].name == "甲");
}

TEST(manifest_without_credits_defaults_empty) {
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(kRequiredFields, manifest, error) == ManifestStatus::Ok);
    CHECK(manifest.credits.empty());
    CHECK(manifest.format_version == 1);
}

TEST(manifest_boot_defaults_to_menu) {
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(kRequiredFields, manifest, error) == ManifestStatus::Ok);
    CHECK(manifest.boot == "menu");
}

TEST(manifest_boot_accepts_game) {
    const char *raw = R"json({
  "format_version": 1,
  "title": "fixture",
  "entry": "script/story.graph.json",
  "boot": "game"
})json";
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(raw, manifest, error) == ManifestStatus::Ok);
    CHECK(manifest.boot == "game");
}

TEST(manifest_boot_ignores_invalid) {
    const char *raw = R"json({
  "format_version": 1,
  "title": "fixture",
  "entry": "script/story.graph.json",
  "boot": "splash"
})json";
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(raw, manifest, error) == ManifestStatus::Ok);
    CHECK(manifest.boot == "menu");
}

TEST(manifest_boot_ignores_non_string) {
    const char *raw = R"json({
  "format_version": 1,
  "title": "fixture",
  "entry": "script/story.graph.json",
  "boot": 7
})json";
    Manifest manifest;
    std::string error;
    CHECK(LoadManifest(raw, manifest, error) == ManifestStatus::Ok);
    CHECK(manifest.boot == "menu");
}
