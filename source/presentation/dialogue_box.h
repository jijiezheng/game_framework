// dialogue_box.h —— 对话框归一化布局 → 屏幕像素的纯函数（header-only）
//
// 不依赖 SDL / libnx / switch.h。manifest 只提供归一化矩形与颜色字符串，
// 这里换算成 1280×720（或任意正尺寸屏幕）的像素布局，供 VnView 消费。
#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

#include "manifest/manifest.h"
#include "presentation/screen_flash.h"

namespace presentation {

// 渲染所需的整数布局；默认构造即禁用，老包无需改动调用方。
struct DialogueBoxLayout {
    bool enabled = false;
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    RgbColor color = {0, 0, 0};
    int alpha = 0;
    int text_x = 0;
    int text_y = 0;
    int text_w = 0;
    int text_h = 0;
    int line_height = 0;
    int body_lines = 0;
    int choice_lines = 0;
};

namespace dialogue_box_detail {

inline int clampToInt(long long value) {
    const long long lo = static_cast<long long>(std::numeric_limits<int>::min());
    const long long hi = static_cast<long long>(std::numeric_limits<int>::max());
    if (value < lo) {
        return static_cast<int>(lo);
    }
    if (value > hi) {
        return static_cast<int>(hi);
    }
    return static_cast<int>(value);
}

// 先乘屏幕尺寸再取整；全程用 long long 中间量，非有限/越界值退到 int 端点。
inline long long mapToScreen(double normalized, int screen_extent) {
    const double product = normalized * static_cast<double>(screen_extent);
    if (!std::isfinite(product)) {
        return 0;
    }
    const long long lo = static_cast<long long>(std::numeric_limits<int>::min());
    const long long hi = static_cast<long long>(std::numeric_limits<int>::max());
    if (product <= static_cast<double>(lo)) {
        return lo;
    }
    if (product >= static_cast<double>(hi)) {
        return hi;
    }
    return std::llround(product);
}

// 归一化矩形每项必须在 [0,1]，且宽高为正；非有限值一并拒绝。
inline bool validQuad(double x, double y, double w, double h) {
    return std::isfinite(x) && std::isfinite(y) &&
           std::isfinite(w) && std::isfinite(h) &&
           x >= 0.0 && x <= 1.0 && y >= 0.0 && y <= 1.0 &&
           w > 0.0 && w <= 1.0 && h > 0.0 && h <= 1.0;
}

} // namespace dialogue_box_detail

// 把 manifest 的对话框配置换算成整数像素布局。
// 禁用、非法矩形或非法屏幕尺寸一律返回全 0 布局，调用方据此走旧路径。
inline DialogueBoxLayout BuildDialogueBoxLayout(const DialogueBoxManifest &src,
                                                 int screen_w, int screen_h) {
    DialogueBoxLayout out;
    if (!src.present || screen_w <= 0 || screen_h <= 0 ||
        !dialogue_box_detail::validQuad(src.x, src.y, src.w, src.h)) {
        return out;
    }

    const long long px = dialogue_box_detail::mapToScreen(src.x, screen_w);
    const long long py = dialogue_box_detail::mapToScreen(src.y, screen_h);
    const long long pw = dialogue_box_detail::mapToScreen(src.w, screen_w);
    const long long ph = dialogue_box_detail::mapToScreen(src.h, screen_h);
    if (pw <= 0 || ph <= 0) {
        return out;
    }

    long long tx = 0;
    long long ty = 0;
    long long tw = 0;
    long long th = 0;
    if (src.text_rect_present) {
        // 声明了但非法：整项禁用，返回全 0 布局。
        if (!dialogue_box_detail::validQuad(src.text_x, src.text_y,
                                            src.text_w, src.text_h)) {
            return out;
        }
        tx = dialogue_box_detail::mapToScreen(src.text_x, screen_w);
        ty = dialogue_box_detail::mapToScreen(src.text_y, screen_h);
        tw = dialogue_box_detail::mapToScreen(src.text_w, screen_w);
        th = dialogue_box_detail::mapToScreen(src.text_h, screen_h);
    } else {
        // 未声明文字区：从框体内缩 24×16 像素推导。
        tx = px + 24;
        ty = py + 16;
        tw = std::max(0LL, pw - 48);
        th = std::max(0LL, ph - 32);
    }

    double opacity = src.opacity;
    if (!std::isfinite(opacity)) {
        opacity = 0.0;
    }
    opacity = std::max(0.0, std::min(1.0, opacity));

    out.enabled = true;
    out.x = dialogue_box_detail::clampToInt(px);
    out.y = dialogue_box_detail::clampToInt(py);
    out.w = dialogue_box_detail::clampToInt(pw);
    out.h = dialogue_box_detail::clampToInt(ph);
    out.alpha = static_cast<int>(std::llround(opacity * 255.0));
    out.text_x = dialogue_box_detail::clampToInt(tx);
    out.text_y = dialogue_box_detail::clampToInt(ty);
    out.text_w = dialogue_box_detail::clampToInt(tw);
    out.text_h = dialogue_box_detail::clampToInt(th);
    out.line_height = src.line_height > 0 ? src.line_height : 40;
    out.body_lines = std::max(
        1, static_cast<int>(std::floor(static_cast<double>(out.text_h) /
                                       out.line_height)));
    out.choice_lines = src.choice_lines >= 1
                           ? std::min(src.choice_lines, 14)
                           : std::min(out.body_lines, 2);

    // 非法/缺失颜色沿用框架固定深蓝，ParseColor 失败时不改写 out。
    RgbColor color = {14, 16, 26};
    ParseColor(src.color, color);
    out.color = color;
    return out;
}

} // namespace presentation
