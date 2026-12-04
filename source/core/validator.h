// validator.h —— M3 静态图合法性校验器：剧本加载后、运行前拦截结构性缺陷
#pragma once
#include "graph.h"

#include <string>
#include <vector>

// 一条校验结论：code 是问题分类，subject 是问题主体，detail 是补充说明
struct ValidationIssue {
    std::string code;
    std::string subject;
    std::string detail;
    bool error;  // true 表示阻断级错误，false 表示告警
};

// 校验报告：issues 按检查顺序排列
// 顺序：入口引用 → 可达性 → 分流确定性 → 出边确定性与选项可玩性
struct ValidationReport {
    std::vector<ValidationIssue> issues;

    // 是否存在阻断级错误
    bool HasError() const;

    // 追加阻断级错误；detail 为空表示无补充说明
    void AddError(const std::string &code, const std::string &subject,
                  const std::string &detail = "");

    // 追加告警级问题；detail 为空表示无补充说明
    void AddWarning(const std::string &code, const std::string &subject,
                    const std::string &detail = "");
};

// 校验整张图的静态合法性
// 纯函数：不修改 graph，不改写任何 Guard，只产出报告
//
// 契约：本函数只校验 LoadGraph 产出的图；但对手写的 Guard 也会给出
// INVALID_GUARD_KIND，不静默放过未知条件种类
ValidationReport ValidateGraph(const Graph &graph);
