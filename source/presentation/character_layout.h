// character_layout.h —— 立绘分层定位的纯逻辑（header-only）
//
// 不依赖 SDL / libnx / switch.h，只负责把角色的归一化变换换算成屏幕矩形，
// 与背景过渡（background_fade.h）、闪光（screen_flash.h）同属平台无关层。
// 渲染由调用方（VnView）按 Rect 自行绘制；本文件不读 content 之外的状态。
#pragma once

#include <cmath>
#include <limits>

#include "presentation/content.h"

namespace presentation {

// anchor 分数：纹理上的哪个点对齐到 (x,y) 指定的屏幕位置。
struct AnchorFrac {
    double x, y;
};

inline AnchorFrac anchorFraction(Anchor anchor) {
    switch (anchor) {
        case Anchor::TopLeft:     { AnchorFrac f = {0.0, 0.0}; return f; }
        case Anchor::Top:         { AnchorFrac f = {0.5, 0.0}; return f; }
        case Anchor::TopRight:    { AnchorFrac f = {1.0, 0.0}; return f; }
        case Anchor::Left:        { AnchorFrac f = {0.0, 0.5}; return f; }
        case Anchor::Center:      { AnchorFrac f = {0.5, 0.5}; return f; }
        case Anchor::Right:       { AnchorFrac f = {1.0, 0.5}; return f; }
        case Anchor::BottomLeft:  { AnchorFrac f = {0.0, 1.0}; return f; }
        case Anchor::Bottom:      { AnchorFrac f = {0.5, 1.0}; return f; }
        case Anchor::BottomRight: { AnchorFrac f = {1.0, 1.0}; return f; }
    }
    AnchorFrac fallback = {0.5, 0.5};
    return fallback;
}

// 目标矩形；坐标允许为负（原作角色可超出屏幕），不做夹紧。
struct Rect {
    int x, y, w, h;
};

namespace character_layout_detail {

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

inline double clampUnit(double value, double fallback) {
    if (!std::isfinite(value)) {
        return fallback;
    }
    if (value < 0.0) {
        return 0.0;
    }
    if (value > 1.0) {
        return 1.0;
    }
    return value;
}

inline double clampScale(double value) {
    if (!std::isfinite(value) || value <= 0.0) {
        return 1.0;
    }
    if (value < 0.01) {
        return 0.01;
    }
    if (value > 100.0) {
        return 100.0;
    }
    return value;
}

// 先乘法后取整，全程 long long，避免 tex_w * scale 在 int 上溢出。
inline long long scaledSize(int tex_size, double scale) {
    const double product = static_cast<double>(tex_size) * scale;
    if (!std::isfinite(product) || product <= 0.0) {
        return 0;
    }
    const double capped = product > static_cast<double>(std::numeric_limits<int>::max())
                              ? static_cast<double>(std::numeric_limits<int>::max())
                              : product;
    return std::llround(capped);
}

} // namespace character_layout_detail

// 按归一化位置 + anchor + 缩放计算一层的目标矩形。
// 非法纹理尺寸 / 屏幕尺寸返回全 0 矩形；调用方据此跳过绘制。
inline Rect layerRect(int tex_w, int tex_h, double x, double y,
                      double scale, Anchor anchor, int screen_w, int screen_h) {
    Rect out = {0, 0, 0, 0};
    if (tex_w <= 0 || tex_h <= 0 || screen_w <= 0 || screen_h <= 0) {
        return out;
    }
    const double nx = character_layout_detail::clampUnit(x, 0.5);
    const double ny = character_layout_detail::clampUnit(y, 1.0);
    const double sc = character_layout_detail::clampScale(scale);
    const AnchorFrac frac = anchorFraction(anchor);

    const long long dw = character_layout_detail::scaledSize(tex_w, sc);
    const long long dh = character_layout_detail::scaledSize(tex_h, sc);
    if (dw <= 0 || dh <= 0) {
        return out;
    }
    // 锚点屏幕坐标 = 归一化位置 × 屏幕尺寸；乘数均为有限值且.screen 为 int，
    // 结果落在 double 精确表示范围内，最后统一钳到 int。
    const double anchor_screen_x = nx * static_cast<double>(screen_w);
    const double anchor_screen_y = ny * static_cast<double>(screen_h);
    const double left = anchor_screen_x - frac.x * static_cast<double>(dw);
    const double top = anchor_screen_y - frac.y * static_cast<double>(dh);

    out.w = character_layout_detail::clampToInt(dw);
    out.h = character_layout_detail::clampToInt(dh);
    out.x = character_layout_detail::clampToInt(std::llround(left));
    out.y = character_layout_detail::clampToInt(std::llround(top));
    return out;
}

// 跨角色绘制顺序：先 z（可为负，小者先画），再 slot 字典序。
// 同 slot 不应同时存在于快照，相等时返回 false 保持严格弱序。
inline bool characterLess(const CharacterSpec &a, const CharacterSpec &b) {
    if (a.z != b.z) {
        return a.z < b.z;
    }
    return a.slot < b.slot;
}

} // namespace presentation
