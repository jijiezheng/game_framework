// textutil.cpp —— UTF-8 处理实现
#include "textutil.h"
#include <cstddef>

namespace {

// 根据首字节判断该 UTF-8 字符占几个字节
int charBytes(unsigned char c) {
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

} // namespace

int utf8Length(const std::string &s) {
    int count = 0;
    for (size_t i = 0; i < s.size();) {
        i += charBytes(static_cast<unsigned char>(s[i]));
        count++;
    }
    return count;
}

std::string utf8Prefix(const std::string &s, int maxChars) {
    int count = 0;
    size_t i = 0;
    while (i < s.size() && count < maxChars) {
        i += charBytes(static_cast<unsigned char>(s[i]));
        count++;
    }
    return s.substr(0, i);
}

std::vector<std::string> wrapText(TTF_Font *font, const std::string &text, int maxWidth) {
    std::vector<std::string> lines;
    std::string cur;

    for (size_t i = 0; i < text.size();) {
        int n = charBytes(static_cast<unsigned char>(text[i]));
        std::string ch = text.substr(i, n);
        i += n;

        if (ch == "\n") {
            lines.push_back(cur);
            cur.clear();
            continue;
        }

        std::string probe = cur + ch;
        int w = 0;
        int h = 0;
        TTF_SizeUTF8(font, probe.c_str(), &w, &h);

        if (w > maxWidth && !cur.empty()) {
            lines.push_back(cur);
            cur = ch;
        } else {
            cur = probe;
        }
    }

    if (!cur.empty() || lines.empty()) {
        lines.push_back(cur);
    }
    return lines;
}
