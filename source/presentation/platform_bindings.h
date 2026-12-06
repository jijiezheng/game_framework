// platform_bindings.h —— 平台数据占位符替换纯逻辑（header-only）
//
// 只依赖标准库；core 与平台层均不 include 本文件。占位符形如 "{slot0}"、
// "{global.endings}"，键必须完整包裹在单层花括号内。未绑定的键保留原文。
#pragma once
#include <map>
#include <string>

namespace presentation {

// 把文本中的占位符按 values 替换。扫描规则：
// - 遇到 '{' 后取到下一个 '}'（不含嵌套，内部再遇 '{' 视为普通字符）；
// - 完整匹配且在 values 命中才替换；无闭合、空键、未命中一律保留原文；
// - 连续 / 重复占位符全部处理，替换值不参与二次扫描（避免注入循环）。
inline std::string ApplyBindings(const std::string &text,
                                 const std::map<std::string, std::string> &values) {
    if (values.empty() || text.empty()) {
        return text;
    }
    std::string out;
    out.reserve(text.size());
    std::size_t cursor = 0;
    while (cursor < text.size()) {
        const std::size_t open = text.find('{', cursor);
        if (open == std::string::npos) {
            out.append(text, cursor, text.size() - cursor);
            break;
        }
        out.append(text, cursor, open - cursor);
        const std::size_t close = text.find('}', open + 1);
        if (close == std::string::npos) {
            // 无闭合：把剩余原文（含 '{'）原样保留，结束扫描
            out.append(text, open, text.size() - open);
            break;
        }
        const std::string key = text.substr(open, close - open + 1);
        const std::map<std::string, std::string>::const_iterator it = values.find(key);
        if (it != values.end()) {
            out.append(it->second);
        } else {
            out.append(key);
        }
        cursor = close + 1;
    }
    return out;
}

// 解析数据源键 "slot.N.status" 的槽号；非该形状或 N 越界返回 -1。
// 宿主据此查询平台槽位状态；未知数据源键返回 -1，由调用方按空串处理。
inline int SlotFromStatusKey(const std::string &source) {
    if (source.size() != 13 || source.compare(0, 5, "slot.") != 0 ||
        source.compare(6, 7, ".status") != 0) {
        return -1;
    }
    const char digit = source[5];
    return (digit >= '0' && digit <= '2') ? digit - '0' : -1;
}

} // namespace presentation
