// pack_validation.cpp —— 包文件存在性校验与报告格式化实现
#include "pack_validation.h"

#include <map>
#include <string>

namespace {

// 检查单个相对路径是否可读；空路径由调用方跳过。
// detail 记下解析后的完整路径，便于定位（resolver 返回空串时留空）。
void CheckFile(const GamePack &pack, const IResourceProvider &provider,
               PackPathResolver resolver, const std::string &relative,
               const char *code, const std::string &subject,
               bool is_error, PackValidationReport *report) {
    if (relative.empty()) {
        return;
    }
    const std::string path = resolver == nullptr ? std::string() : resolver(pack.root, relative);
    if (!path.empty() && provider.exists(path)) {
        return;
    }
    if (is_error) {
        report->AddError(code, subject, path);
    } else {
        report->AddWarning(code, subject, path);
    }
}

} // namespace

bool PackValidationReport::HasError() const {
    for (size_t i = 0; i < issues.size(); ++i) {
        if (issues[i].error) {
            return true;
        }
    }
    return false;
}

int PackValidationReport::ErrorCount() const {
    int count = 0;
    for (size_t i = 0; i < issues.size(); ++i) {
        if (issues[i].error) {
            ++count;
        }
    }
    return count;
}

int PackValidationReport::WarningCount() const {
    int count = 0;
    for (size_t i = 0; i < issues.size(); ++i) {
        if (!issues[i].error) {
            ++count;
        }
    }
    return count;
}

void PackValidationReport::AddError(const std::string &code, const std::string &subject,
                                    const std::string &detail) {
    PackValidationIssue issue;
    issue.code = code;
    issue.subject = subject;
    issue.detail = detail;
    issue.error = true;
    issues.push_back(issue);
}

void PackValidationReport::AddWarning(const std::string &code, const std::string &subject,
                                      const std::string &detail) {
    PackValidationIssue issue;
    issue.code = code;
    issue.subject = subject;
    issue.detail = detail;
    issue.error = false;
    issues.push_back(issue);
}

void PackValidationReport::Append(const ValidationReport &report) {
    for (size_t i = 0; i < report.issues.size(); ++i) {
        const ValidationIssue &source = report.issues[i];
        PackValidationIssue issue;
        issue.code = source.code;
        issue.subject = source.subject;
        issue.detail = source.detail;
        issue.error = source.error;
        issues.push_back(issue);
    }
}

PackValidationReport ValidatePackFiles(const GamePack &pack, const IResourceProvider &provider,
                                       PackPathResolver resolver) {
    PackValidationReport report;
    CheckFile(pack, provider, resolver, pack.manifest.entry,
              "PACK_ENTRY_UNREADABLE", pack.manifest.entry, true, &report);
    CheckFile(pack, provider, resolver, pack.manifest.font,
              "PACK_FONT_UNREADABLE", pack.manifest.font, false, &report);
    const std::map<std::string, std::string> &assets = pack.manifest.assets;
    for (std::map<std::string, std::string>::const_iterator it = assets.begin();
         it != assets.end(); ++it) {
        CheckFile(pack, provider, resolver, it->second,
                  "PACK_ASSET_UNREADABLE", it->first, false, &report);
    }
    return report;
}

std::string FormatValidationReport(const PackValidationReport &report, int max_error_lines) {
    std::string out;
    int shown = 0;
    int total = 0;
    for (size_t i = 0; i < report.issues.size(); ++i) {
        const PackValidationIssue &issue = report.issues[i];
        if (!issue.error) {
            continue;  // 告警只写日志，不进用户可见文案
        }
        ++total;
        if (shown >= max_error_lines) {
            continue;
        }
        out += "[E] " + issue.code + " " + issue.subject;
        if (!issue.detail.empty()) {
            out += " " + issue.detail;
        }
        out += "\n";
        ++shown;
    }
    if (total > shown) {
        out += "其余 " + std::to_string(total - shown) + " 条详见日志\n";
    }
    return out;
}
