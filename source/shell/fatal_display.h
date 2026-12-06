// fatal_display.h —— Fatal 屏无字体时的 ASCII 诊断显示（平台无关纯逻辑）
//
// 三级字体回退全空时，TTF 不可用，Fatal 屏不能显示任何文字。这里提供一套
// 与 SDL 无关的 5x7 点阵字形和文案归一化：把启动错误转成可绘制的 ASCII，
// 由 platform 适配层用方块像素画出。仅供 Fatal 屏使用，不进入游戏文本渲染。
#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace shell {
namespace fatal_display_detail {

struct Replacement {
    const char *from;
    const char *to;
};

// 启动期已知中文文案 → 稳定诊断码；正文里的 ASCII 错误串原样保留。
const Replacement kExactReplacements[] = {
    {"包索引读取失败", "E01 PACK INDEX READ FAIL"},
    {"包索引 packs 为空，没有可加载的游戏包", "E02 PACK INDEX HAS NO PACKS"},
    {"启动失败", "STARTUP FAILED"},
    {"剧本图加载失败", "E04 GRAPH LOAD FAIL"},
    {"剧本加载失败", "E05 SCRIPT LOAD FAIL"},
    {"游戏包加载失败", "E06 GAME PACK LOAD FAIL"},
    {"字体不可用，无法进入游戏", "E07 FONT UNAVAILABLE"},
    {"选中的游戏包不可用", "E08 PACK UNAVAILABLE"},
};

const Replacement kPhraseReplacements[] = {
    {"详见日志", "SEE LOG"},
};

struct Glyph {
    unsigned char ch;
    unsigned char rows[7];
};

// 5x7 点阵：每行低 5 位从左（bit4）到右（bit0）。只收录归一化后会出现的字符。
const Glyph kGlyphs[] = {
    {' ', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
    {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}},
    {':', {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}},
    {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}},
    {'_', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F}},
    {'/', {0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10}},
    {'[', {0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E}},
    {']', {0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E}},
    {'!', {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04}},
    {'?', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04}},
    {'+', {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}},
    {'#', {0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A}},
    {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
    {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
    {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}},
    {'3', {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E}},
    {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}},
    {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
    {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}},
    {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
    {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}},
    {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
    {'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
    {'B', {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}},
    {'C', {0x0F, 0x10, 0x10, 0x10, 0x10, 0x10, 0x0F}},
    {'D', {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E}},
    {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
    {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
    {'G', {0x0F, 0x10, 0x10, 0x17, 0x11, 0x11, 0x0F}},
    {'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
    {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}},
    {'J', {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}},
    {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}},
    {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
    {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
    {'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}},
    {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
    {'Q', {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}},
    {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
    {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}},
    {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
    {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
    {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}},
    {'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
    {'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}},
    {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
};

inline bool IsDisplayable(unsigned char c) {
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ') {
        return true;
    }
    return c == '.' || c == ':' || c == '-' || c == '_' || c == '/' ||
           c == '[' || c == ']' || c == '!' || c == '?' || c == '+' || c == '#';
}

inline void ReplaceAll(std::string &text, const char *from, const char *to) {
    const std::string needle(from);
    const std::string replacement(to);
    if (needle.empty()) {
        return;
    }
    std::string::size_type pos = 0;
    while ((pos = text.find(needle, pos)) != std::string::npos) {
        text.replace(pos, needle.size(), replacement);
        pos += replacement.size();
    }
}

inline void WrapSegment(const std::string &segment, std::size_t columns,
                        std::vector<std::string> &out) {
    std::string line;
    std::string::size_type i = 0;
    while (i <= segment.size()) {
        const std::string::size_type space = segment.find(' ', i);
        const std::string word = segment.substr(i, space == std::string::npos
                                                       ? std::string::npos
                                                       : space - i);
        if (!word.empty()) {
            std::string::size_type offset = 0;
            while (offset < word.size()) {
                const std::size_t used = line.empty() ? 0 : line.size() + 1;
                const std::size_t room = used >= columns ? 0 : columns - used;
                if (!line.empty() && word.size() - offset <= room) {
                    line += ' ';
                    line += word.substr(offset);
                    offset = word.size();
                    break;
                }
                if (!line.empty()) {
                    out.push_back(line);
                    line.clear();
                    continue;
                }
                const std::size_t take = word.size() - offset < columns
                                             ? word.size() - offset
                                             : columns;
                line = word.substr(offset, take);
                offset += take;
                if (offset < word.size()) {
                    out.push_back(line);
                    line.clear();
                }
            }
        }
        if (space == std::string::npos) {
            break;
        }
        i = space + 1;
    }
    if (!line.empty()) {
        out.push_back(line);
    }
}

} // namespace fatal_display_detail

// 将任意 Fatal 文案转成 5x7 点阵可绘制的 ASCII 文本。
inline std::string ToFatalDisplayText(const std::string &message) {
    using namespace fatal_display_detail;
    for (std::size_t i = 0;
         i < sizeof(kExactReplacements) / sizeof(kExactReplacements[0]); ++i) {
        if (message == kExactReplacements[i].from) {
            return kExactReplacements[i].to;
        }
    }

    std::string text(message);
    for (std::size_t i = 0;
         i < sizeof(kPhraseReplacements) / sizeof(kPhraseReplacements[0]); ++i) {
        ReplaceAll(text, kPhraseReplacements[i].from, kPhraseReplacements[i].to);
    }

    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char raw = static_cast<unsigned char>(text[i]);
        unsigned char c = raw;
        if (raw >= 'a' && raw <= 'z') {
            c = static_cast<unsigned char>(raw - ('a' - 'A'));
        }
        if (!IsDisplayable(c) && c != '\n') {
            c = '?';
        }
        out.push_back(static_cast<char>(c));
    }
    return out;
}

// 按列宽折行；换行符强制断行，超长词按硬切处理，不丢字符。
inline std::vector<std::string> WrapFatalDisplayText(const std::string &text,
                                                     std::size_t columns) {
    using namespace fatal_display_detail;
    std::vector<std::string> out;
    if (columns == 0) {
        columns = 1;
    }
    std::string::size_type start = 0;
    while (true) {
        const std::string::size_type newline = text.find('\n', start);
        WrapSegment(text.substr(start, newline == std::string::npos
                                           ? std::string::npos
                                           : newline - start),
                    columns, out);
        if (newline == std::string::npos) {
            break;
        }
        start = newline + 1;
    }
    return out;
}

// 返回 7 行 5-bit 字形；不支持的字符返回 nullptr。
inline const unsigned char *FatalGlyph(unsigned char ch) {
    using namespace fatal_display_detail;
    for (std::size_t i = 0; i < sizeof(kGlyphs) / sizeof(kGlyphs[0]); ++i) {
        if (kGlyphs[i].ch == ch) {
            return kGlyphs[i].rows;
        }
    }
    return nullptr;
}

} // namespace shell
