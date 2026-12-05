// pack_validation.h —— 平台无关的游戏包文件校验：只读检查，不改写 GamePack
#pragma once
#include "core/validator.h"
#include "gamepack/game_pack.h"
#include "platform/iresource_provider.h"

#include <string>
#include <vector>

// 一条包校验结论：code 是问题分类，subject 是问题主体，detail 是补充说明
struct PackValidationIssue {
    std::string code;
    std::string subject;
    std::string detail;
    bool error;  // true 表示阻断级错误，false 表示告警
};

// 包校验报告：issues 按检查顺序排列（entry → font → assets）
struct PackValidationReport {
    std::vector<PackValidationIssue> issues;

    bool HasError() const;
    int ErrorCount() const;
    int WarningCount() const;

    void AddError(const std::string &code, const std::string &subject,
                  const std::string &detail = "");
    void AddWarning(const std::string &code, const std::string &subject,
                    const std::string &detail = "");

    // 合并图校验报告，error 字段原样保留
    void Append(const ValidationReport &report);
};

// 把包内相对路径解析为 provider 可识别的完整路径；带 scheme 的路径由调用方原样返回
typedef std::string (*PackPathResolver)(const std::string &root, const std::string &relative);

// 依次检查 entry（error）、font（warning）、assets 逐项（warning）；
// 空路径跳过，resolver 返回空串按不可读处理
PackValidationReport ValidatePackFiles(const GamePack &pack, const IResourceProvider &provider,
                                       PackPathResolver resolver);

// 只列出阻断级错误，每条一行；超出 max_error_lines 时追加省略行
std::string FormatValidationReport(const PackValidationReport &report, int max_error_lines = 5);
