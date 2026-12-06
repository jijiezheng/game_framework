// screen_flash.h —— 平台无关的全屏闪光纯函数（header-only）
//
// 不依赖 SDL / libnx / switch.h，只负责颜色解析、alpha 与类型判定。
// 贴图淡入的 alpha 由 background_fade.h::BackgroundFade::alpha() 提供，不在此重复实现。
#pragma once

#include <cctype>
#include <cstddef>
#include <string>

namespace presentation {

struct RgbColor {
    int r, g, b;
};

namespace screen_flash_detail {

inline int hexDigit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

inline bool skipSpaces(const std::string &s, std::size_t &pos) {
    while (pos < s.size() &&
           std::isspace(static_cast<unsigned char>(s[pos])) != 0) {
        ++pos;
    }
    return pos < s.size();
}

inline int clampComponent(long long value) {
    if (value < 0) {
        return 0;
    }
    if (value > 255) {
        return 255;
    }
    return static_cast<int>(value);
}

// 解析 rgb(...) 的一个十进制分量；正负号均接受，最终钳到 [0,255]。
// 累加量封顶，避免超长数字溢出。
inline bool parseComponent(const std::string &s, std::size_t &pos, int &out) {
    skipSpaces(s, pos);
    bool negative = false;
    if (pos < s.size() && (s[pos] == '+' || s[pos] == '-')) {
        negative = (s[pos] == '-');
        ++pos;
    }
    const std::size_t first_digit = pos;
    long long magnitude = 0;
    while (pos < s.size() &&
           std::isdigit(static_cast<unsigned char>(s[pos])) != 0) {
        if (magnitude <= 256) {
            magnitude = magnitude * 10 + (s[pos] - '0');
        }
        ++pos;
    }
    if (pos == first_digit) {
        return false;
    }
    out = clampComponent(negative ? -magnitude : magnitude);
    return true;
}

} // namespace screen_flash_detail

// 支持 "#RRGGBB" 与 "rgb(r,g,b)"（分量允许空白与正负号）。
// 非法输入返回 false 且不改写 out，调用方自行决定回退色。
inline bool ParseColor(const std::string &s, RgbColor &out) {
    if (s.size() == 7 && s[0] == '#') {
        int components[3] = {0, 0, 0};
        for (int i = 0; i < 3; ++i) {
            const int hi = screen_flash_detail::hexDigit(s[1 + i * 2]);
            const int lo = screen_flash_detail::hexDigit(s[2 + i * 2]);
            if (hi < 0 || lo < 0) {
                return false;
            }
            components[i] = hi * 16 + lo;
        }
        RgbColor parsed = {components[0], components[1], components[2]};
        out = parsed;
        return true;
    }

    if (s.size() < 5 || s[0] != 'r' || s[1] != 'g' || s[2] != 'b' ||
        s[3] != '(') {
        return false;
    }
    std::size_t pos = 4;
    int components[3] = {0, 0, 0};
    for (int i = 0; i < 3; ++i) {
        if (!screen_flash_detail::parseComponent(s, pos, components[i])) {
            return false;
        }
        screen_flash_detail::skipSpaces(s, pos);
        if (i < 2) {
            if (pos >= s.size() || s[pos] != ',') {
                return false;
            }
            ++pos;
        }
    }
    screen_flash_detail::skipSpaces(s, pos);
    if (pos + 1 != s.size() || s[pos] != ')') {
        return false;
    }
    RgbColor parsed = {components[0], components[1], components[2]};
    out = parsed;
    return true;
}

// 线性 0..255；时长非正直接全亮，已过时长钳到全亮。
inline int FlashAlpha(int elapsed_ms, int duration_ms) {
    if (duration_ms <= 0) {
        return 255;
    }
    if (elapsed_ms <= 0) {
        return 0;
    }
    if (elapsed_ms >= duration_ms) {
        return 255;
    }
    const long long raw = static_cast<long long>(elapsed_ms) * 255 / duration_ms;
    return raw > 255 ? 255 : static_cast<int>(raw);
}

// 本轮只渲染严格匹配 "flash" 的效果；未知类型静默忽略，不 Fatal。
inline bool ShouldRenderFlash(const std::string &type) {
    return type == "flash";
}

} // namespace presentation
