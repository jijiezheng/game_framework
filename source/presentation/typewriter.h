// typewriter.h —— 平台无关的打字机进度与文本截断规则（header-only）
//
// 不依赖任何平台头（SDL / libnx / switch.h / assets.h），也不依赖资源加载。
// 复用 stage.h 的 detail::Utf8CharBytes 逐 UTF-8 字符计数，禁止按字节切字。
#pragma once
#include "presentation/stage.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace presentation {

// 单页打字机进度：字符数、已显数、不足一个字符的时间余量
struct Typewriter {
    std::size_t total;      // 本页可见字符数
    std::size_t revealed;   // 本页已显字符数，<= total
    long long carry_ms;     // 不足一个字符的余量

    Typewriter() : total(0), revealed(0), carry_ms(0) {}

    // 换页 / 换节点：进度与余量都归零；chars==0 时立即 completed
    void configure(std::size_t chars) {
        total = chars;
        revealed = 0;
        carry_ms = 0;
    }

    void revealAll() {
        revealed = total;
    }

    bool completed() const {
        return revealed >= total;
    }

    // 基准 30 字符/秒：1000/30 毫秒出一个字符（整数除法得 33）。
    // 返回本次实际新增字符数；钳制到 total 后余量归零，不返回被钳制掉的量。
    std::size_t advance(int scaled_delta_ms) {
        const long long ms_per_char = 1000 / 30;
        carry_ms += static_cast<long long>(scaled_delta_ms);
        std::size_t added = 0;
        while (revealed < total && carry_ms >= ms_per_char) {
            carry_ms -= ms_per_char;
            ++revealed;
            ++added;
        }
        if (completed()) {
            carry_ms = 0;
        }
        return added;
    }
};

namespace detail {

// 逐 UTF-8 字符统计可见字符数；非法尾字节按单字节处理，与 Utf8CharBytes 一致
inline std::size_t Utf8CharCount(const std::string &text) {
    std::size_t i = 0;
    std::size_t count = 0;
    while (i < text.size()) {
        const std::size_t step = std::min(
            Utf8CharBytes(static_cast<unsigned char>(text[i])), text.size() - i);
        i += step;
        ++count;
    }
    return count;
}

} // namespace detail

// 第 page 页起点之前的全局字符数（lines 为 Stage::displayLines()）
inline std::size_t PageCharOffset(const std::vector<std::string> &lines,
                                  std::size_t page, std::size_t page_size) {
    if (page_size == 0 || page == 0) {
        return 0;
    }
    const std::size_t begin = page * page_size;
    const std::size_t limit = std::min(begin, lines.size());
    std::size_t offset = 0;
    for (std::size_t i = 0; i < limit; ++i) {
        offset += detail::Utf8CharCount(lines[i]);
    }
    return offset;
}

// 第 page 页的全局字符数；页大小为行数，末页可能不足
inline std::size_t PageCharCount(const std::vector<std::string> &lines,
                                 std::size_t page, std::size_t page_size) {
    if (page_size == 0) {
        return 0;
    }
    const std::size_t begin = page * page_size;
    if (begin >= lines.size()) {
        return 0;
    }
    const std::size_t end = std::min(begin + page_size, lines.size());
    std::size_t count = 0;
    for (std::size_t i = begin; i < end; ++i) {
        count += detail::Utf8CharCount(lines[i]);
    }
    return count;
}

// global_revealed 为全局 UTF-8 字符序号；返回与 lines 等长的前缀集合
inline std::vector<std::string> VisiblePrefix(const std::vector<std::string> &lines,
                                              std::size_t global_revealed) {
    std::vector<std::string> result;
    result.reserve(lines.size());
    std::size_t remaining = global_revealed;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string &line = lines[i];
        if (remaining == 0 || line.empty()) {
            result.push_back(std::string());
            continue;
        }
        std::size_t bytes = 0;
        std::size_t chars = 0;
        while (bytes < line.size() && chars < remaining) {
            const std::size_t step = std::min(
                detail::Utf8CharBytes(static_cast<unsigned char>(line[bytes])),
                line.size() - bytes);
            bytes += step;
            ++chars;
        }
        result.push_back(line.substr(0, bytes));
        remaining -= chars;
    }
    return result;
}

} // namespace presentation
