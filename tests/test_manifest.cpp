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

TEST(manifest_storyline_absent_yields_defaults) {
    Manifest m; std::string err;
    CHECK(LoadManifest(kRequiredFields, m, err) == ManifestStatus::Ok);
    CHECK(!m.storyline.present);
    CHECK(m.storyline.title.empty());
    CHECK(m.storyline.nodes.empty());
    CHECK(m.storyline.links.empty());

    const std::string non_object = R"({"format_version":1,"title":"T","entry":"e","storyline":42})";
    CHECK(LoadManifest(non_object, m, err) == ManifestStatus::Ok);
    CHECK(!m.storyline.present);
    const std::string null_value = R"({"format_version":1,"title":"T","entry":"e","storyline":null})";
    CHECK(LoadManifest(null_value, m, err) == ManifestStatus::Ok);
    CHECK(!m.storyline.present);
}

TEST(manifest_storyline_parses_full_object) {
    const std::string raw = R"json({
  "format_version": 1,
  "title": "fixture",
  "entry": "script/story.graph.json",
  "storyline": {
    "title": "故事线",
    "nodes": [
      {"id":"_START","label":"序章","x":0.125,"y":0.25,"w":0.5,"h":0.75},
      {"id":"STITLE","label":"分歧点","x":0.0625,"y":0.375,"w":0.25,"h":0.5}
    ],
    "links": [
      {"from":"_START","to":"STITLE"},
      {"from":"STITLE","to":"_START"}
    ]
  }
})json";
    Manifest m; std::string err;
    CHECK(LoadManifest(raw, m, err) == ManifestStatus::Ok);
    CHECK(m.storyline.present);
    CHECK(m.storyline.title == "故事线");
    CHECK(m.storyline.nodes.size() == 2);
    if (m.storyline.nodes.size() == 2) {
        CHECK(m.storyline.nodes[0].id == "_START");
        CHECK(m.storyline.nodes[0].label == "序章");
        CHECK(m.storyline.nodes[0].x == 0.125);
        CHECK(m.storyline.nodes[0].y == 0.25);
        CHECK(m.storyline.nodes[0].w == 0.5);
        CHECK(m.storyline.nodes[0].h == 0.75);
        CHECK(m.storyline.nodes[1].id == "STITLE");
        CHECK(m.storyline.nodes[1].label == "分歧点");
        CHECK(m.storyline.nodes[1].x == 0.0625);
        CHECK(m.storyline.nodes[1].y == 0.375);
        CHECK(m.storyline.nodes[1].w == 0.25);
        CHECK(m.storyline.nodes[1].h == 0.5);
    }
    CHECK(m.storyline.links.size() == 2);
    if (m.storyline.links.size() == 2) {
        CHECK(m.storyline.links[0].from == "_START");
        CHECK(m.storyline.links[0].to == "STITLE");
        CHECK(m.storyline.links[1].from == "STITLE");
        CHECK(m.storyline.links[1].to == "_START");
    }
}

TEST(manifest_storyline_skips_malformed_nodes) {
    const std::string raw = R"json({
  "format_version": 1,
  "title": "fixture",
  "entry": "script/story.graph.json",
  "storyline": {
    "nodes": [
      42,
      {"label":"no-id","x":0.1,"y":0.2,"w":0.3,"h":0.4},
      {"id":"bad-x","label":"bad","x":"0.1","y":0.2,"w":0.3,"h":0.4},
      {"id":"ok","label":"good","x":0.125,"y":0.25,"w":0.5,"h":0.75},
      {"id":"no-label","x":0.0625,"y":0.375,"w":0.25,"h":0.5}
    ]
  }
})json";
    Manifest m; std::string err;
    CHECK(LoadManifest(raw, m, err) == ManifestStatus::Ok);
    CHECK(m.storyline.present);
    CHECK(m.storyline.nodes.size() == 2);
    if (m.storyline.nodes.size() == 2) {
        CHECK(m.storyline.nodes[0].id == "ok");
        CHECK(m.storyline.nodes[0].label == "good");
        CHECK(m.storyline.nodes[0].x == 0.125);
        CHECK(m.storyline.nodes[1].id == "no-label");
        CHECK(m.storyline.nodes[1].label.empty());
    }
}

TEST(manifest_storyline_skips_malformed_links) {
    const std::string raw = R"json({
  "format_version": 1,
  "title": "fixture",
  "entry": "script/story.graph.json",
  "storyline": {
    "links": [
      {"from":"a"},
      {"from":7,"to":"b"},
      {"to":"c"},
      {"from":"a","to":"b"}
    ]
  }
})json";
    Manifest m; std::string err;
    CHECK(LoadManifest(raw, m, err) == ManifestStatus::Ok);
    CHECK(m.storyline.present);
    CHECK(m.storyline.links.size() == 1);
    if (m.storyline.links.size() == 1) {
        CHECK(m.storyline.links[0].from == "a");
        CHECK(m.storyline.links[0].to == "b");
    }
}

TEST(manifest_storyline_invalid_title_yields_empty) {
    const std::string empty = R"({"format_version":1,"title":"T","entry":"e","storyline":{"title":""}})";
    const std::string non_string = R"({"format_version":1,"title":"T","entry":"e","storyline":{"title":9}})";
    Manifest m; std::string err;
    CHECK(LoadManifest(empty, m, err) == ManifestStatus::Ok);
    CHECK(m.storyline.present);
    CHECK(m.storyline.title.empty());
    CHECK(LoadManifest(non_string, m, err) == ManifestStatus::Ok);
    CHECK(m.storyline.present);
    CHECK(m.storyline.title.empty());
}

TEST(manifest_storyline_ignores_unknown_fields) {
    const std::string raw = R"json({
  "format_version": 1,
  "title": "fixture",
  "entry": "script/story.graph.json",
  "future_field": 123,
  "storyline": {
    "title": "故事线",
    "nodes": [],
    "links": [],
    "future_inner": {"x": 1}
  }
})json";
    Manifest m; std::string err;
    CHECK(LoadManifest(raw, m, err) == ManifestStatus::Ok);
    CHECK(m.storyline.present);
    CHECK(m.storyline.title == "故事线");
}

TEST(manifest_storyline_empty_arrays_yield_present_empty) {
    const std::string raw = R"({"format_version":1,"title":"T","entry":"e","storyline":{"title":"S","nodes":[],"links":[]}})";
    Manifest m; std::string err;
    CHECK(LoadManifest(raw, m, err) == ManifestStatus::Ok);
    CHECK(m.storyline.present);
    CHECK(m.storyline.title == "S");
    CHECK(m.storyline.nodes.empty());
    CHECK(m.storyline.links.empty());
}
