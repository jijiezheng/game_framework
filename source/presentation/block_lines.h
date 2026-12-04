// block_lines.h —— 平台无关的逻辑行切分与行↔显示页映射（header-only）
//
// 只按 '\n' 切分，不做标点/测宽等启发式判断；保留空段。
// 不依赖任何平台头（SDL / libnx / switch.h / assets.h），也不依赖资源加载。
// 行起点数组 line_starts[] 由 Stage::buildDisplay() 断段时顺带构建（见 Task 2），
// 本头文件只提供在既有数组上做映射的纯函数。
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace presentation {

// 按 '\n' 切分文本，保留空段："" -> []，"a\n" -> ["a", ""]。
inline std::vector<std::string> SplitLines(const std::string &text) {
    std::vector<std::string> lines;
    if (text.empty()) return lines;

    std::size_t start = 0;
    for (;;) {
        const std::size_t pos = text.find('\n', start);
        if (pos == std::string::npos) {
            lines.push_back(text.substr(start));
            break;
        }
        lines.push_back(text.substr(start, pos - start));
        start = pos + 1;
    }
    return lines;
}

// 把行光标钳到 [0, line_count - 1]；line_count == 0 时返回 0。
inline std::size_t ClampLineCursor(std::size_t cursor, std::size_t line_count) {
    if (line_count == 0) return 0;
    if (cursor > line_count - 1) return line_count - 1;
    return cursor;
}

// 行号 -> 显示页号：line_starts[cursor] / page_size。
// 空数组或 page_size == 0 时返回 0；不额外钳制页号（由调用方按 pageCount() 钳）。
inline std::size_t LineToPage(const std::vector<std::size_t> &line_starts,
                              std::size_t cursor, std::size_t page_size) {
    if (line_starts.empty() || page_size == 0) return 0;
    return line_starts[cursor] / page_size;
}

// 显示索引 -> 行号：返回最后一个满足 line_starts[k] <= display_index 的 k。
// 数组升序，遇更大值可提前结束；空数组返回 0。
inline std::size_t PageToLine(const std::vector<std::size_t> &line_starts,
                              std::size_t display_index) {
    if (line_starts.empty()) return 0;
    std::size_t answer = 0;
    for (std::size_t k = 0; k < line_starts.size(); ++k) {
        if (line_starts[k] <= display_index) answer = k;
        else break;
    }
    return answer;
}

}  // namespace presentation
