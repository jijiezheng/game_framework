// test_pack_validation.cpp —— 平台无关包校验模块测试
#include "test_harness.h"
#include "core/validator.h"
#include "gamepack/game_pack.h"
#include "gamepack/pack_validation.h"
#include "platform/iresource_provider.h"

#include <set>
#include <string>

namespace {

// 内存 provider：只按集合判定存在性，不触碰磁盘
struct PackValidationMemoryProvider : IResourceProvider {
    std::set<std::string> files;

    bool read(const std::string &path, std::string &out) const override {
        if (files.count(path) == 1) {
            out = "content";
            return true;
        }
        out.clear();
        return false;
    }

    bool exists(const std::string &path) const override {
        return files.count(path) == 1;
    }
};

// resolver 替身：普通相对路径拼到 root 下；带 scheme 的路径原样返回
std::string PackValidationTestResolver(const std::string &root,
                                       const std::string &relative) {
    if (relative.compare(0, 5, "sdmc:") == 0 ||
        relative.compare(0, 6, "romfs:") == 0) {
        return relative;
    }
    return root + "/" + relative;
}

} // namespace

TEST(pack_validation_entry_unreadable_is_error) {
    PackValidationMemoryProvider provider;
    GamePack pack;
    pack.root = "packs/demo";
    pack.manifest.entry = "script/missing.json";

    const PackValidationReport report = ValidatePackFiles(pack, provider, PackValidationTestResolver);
    CHECK(report.HasError());
    CHECK(report.ErrorCount() == 1);
    CHECK(report.issues.size() == 1);
    if (!report.issues.empty()) {
        CHECK(report.issues[0].code == "PACK_ENTRY_UNREADABLE");
    }
}

TEST(pack_validation_missing_font_is_warning) {
    PackValidationMemoryProvider provider;
    GamePack pack;
    pack.root = "packs/demo";
    pack.manifest.font = "font/missing.ttf";

    PackValidationReport report = ValidatePackFiles(pack, provider, PackValidationTestResolver);
    CHECK(!report.HasError());
    CHECK(report.WarningCount() == 1);
    CHECK(report.issues.size() == 1);
    if (!report.issues.empty()) {
        CHECK(report.issues[0].code == "PACK_FONT_UNREADABLE");
    }

    pack.manifest.font.clear();
    report = ValidatePackFiles(pack, provider, PackValidationTestResolver);
    CHECK(report.issues.empty());
}

TEST(pack_validation_asset_unreadable_is_warning) {
    PackValidationMemoryProvider provider;
    provider.files.insert("packs/demo/bgm/ok.ogg");
    GamePack pack;
    pack.root = "packs/demo";
    pack.manifest.assets["bgm_ok"] = "bgm/ok.ogg";
    pack.manifest.assets["bgm_missing"] = "bgm/missing.ogg";

    const PackValidationReport report = ValidatePackFiles(pack, provider, PackValidationTestResolver);
    CHECK(!report.HasError());
    CHECK(report.WarningCount() == 1);
    CHECK(report.issues.size() == 1);
    if (!report.issues.empty()) {
        CHECK(report.issues[0].code == "PACK_ASSET_UNREADABLE");
        CHECK(report.issues[0].subject.find("bgm_missing") != std::string::npos);
    }

    provider.files.insert("packs/demo/bgm/missing.ogg");
    const PackValidationReport clean = ValidatePackFiles(pack, provider, PackValidationTestResolver);
    CHECK(clean.issues.empty());
}

TEST(pack_validation_scheme_path_preserved) {
    PackValidationMemoryProvider provider;
    provider.files.insert("sdmc:/packs/x/script.json");
    GamePack pack;
    pack.root = "packs/demo";
    pack.manifest.entry = "sdmc:/packs/x/script.json";

    const PackValidationReport report = ValidatePackFiles(pack, provider, PackValidationTestResolver);
    CHECK(report.ErrorCount() == 0);
    CHECK(report.issues.empty());
}

TEST(pack_validation_reports_clean_pack) {
    PackValidationMemoryProvider provider;
    provider.files.insert("packs/demo/script/main.json");
    provider.files.insert("packs/demo/font/ui.ttf");
    provider.files.insert("packs/demo/img/bg.png");
    GamePack pack;
    pack.root = "packs/demo";
    pack.manifest.entry = "script/main.json";
    pack.manifest.font = "font/ui.ttf";
    pack.manifest.assets["bg"] = "img/bg.png";

    const PackValidationReport report = ValidatePackFiles(pack, provider, PackValidationTestResolver);
    CHECK(report.issues.empty());
}

TEST(pack_validation_append_preserves_graph_issue) {
    ValidationReport graph_report;
    graph_report.AddError("INVALID_EDGE_TARGET", "edge_x", "node_y");
    graph_report.AddWarning("UNREACHABLE_NODE", "node_z", "");

    PackValidationReport report;
    report.Append(graph_report);
    CHECK(report.issues.size() == 2);
    if (report.issues.size() == 2) {
        CHECK(report.issues[0].code == "INVALID_EDGE_TARGET");
        CHECK(report.issues[0].subject == "edge_x");
        CHECK(report.issues[0].detail == "node_y");
        CHECK(report.issues[0].error);
        CHECK(report.issues[1].code == "UNREACHABLE_NODE");
        CHECK(report.issues[1].subject == "node_z");
        CHECK(report.issues[1].detail.empty());
        CHECK(!report.issues[1].error);
    }
    CHECK(report.ErrorCount() == 1);
    CHECK(report.WarningCount() == 1);
}

TEST(pack_validation_format_lists_errors_only) {
    PackValidationReport report;
    report.AddError("PACK_ENTRY_UNREADABLE", "script/missing.json");
    report.AddWarning("PACK_ASSET_UNREADABLE", "asset_x");
    report.AddWarning("PACK_FONT_UNREADABLE", "font_x");

    const std::string text = FormatValidationReport(report);
    CHECK(text.find("[E] PACK_ENTRY_UNREADABLE") != std::string::npos);
    CHECK(text.find("PACK_ASSET_UNREADABLE") == std::string::npos);
    CHECK(text.find("\n") != std::string::npos);
}

TEST(pack_validation_format_caps_error_lines) {
    PackValidationReport report;
    for (int i = 0; i < 7; ++i) {
        report.AddError("PACK_ENTRY_UNREADABLE",
                        "script/e" + std::to_string(i) + ".json");
    }

    const std::string text = FormatValidationReport(report);
    int error_lines = 0;
    size_t start = 0;
    while (start < text.size()) {
        const size_t end = text.find('\n', start);
        const std::string line = text.substr(
            start, end == std::string::npos ? std::string::npos : end - start);
        if (line.compare(0, 3, "[E]") == 0) {
            ++error_lines;
        }
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    CHECK(error_lines == 5);
    CHECK(text.find("其余") != std::string::npos);
    CHECK(text.find("2") != std::string::npos);
}

TEST(pack_validation_format_empty_report_is_empty) {
    PackValidationReport report;
    CHECK(FormatValidationReport(report).empty());
}
