// choice_render.h —— 平台无关的地图选项渲染纯函数
//
// 只依赖 ContentView 和标准库；SDL 侧负责把 ChoiceRect 转成实际绘制指令。
// 设计参照 source/presentation/reading_pace.h：header-only，便于 host 单测。
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

#include "presentation/content.h"

namespace presentation {

struct ChoiceRect {
    int x;
    int y;
    int w;
    int h;
};

inline bool UseMapChoiceRendering(const ContentView &view, std::size_t choice_count,
                                  bool map_texture_available) {
    if (!map_texture_available || !view.menu_map.present) {
        return false;
    }
    const std::string &style = view.interaction.choice_style;
    if (style != "map" && style != "hotspot_map") {
        return false;
    }
    return view.menu_map.items.size() == choice_count;
}

// 节点进入时是否启动贴图淡入：复用 map 选项的形状判定，但此时纹理可能尚未
// 解码，不能用 renderer 的 map_texture_available 作为前置条件。
inline bool ShouldStartMapFade(const ContentView &view, std::size_t choice_count) {
    return view.menu_map.fade_ms > 0 && !view.menu_map.map_asset_id.empty() &&
           UseMapChoiceRendering(view, choice_count, true);
}

namespace detail {

// 先按安全区间夹住缩放结果再做 lround：区间端点均为整数且落在 long long 内，
// 保证后续 int 转换不会溢出；lo 可为负，用于保留画面外的起点求交集。
inline long long scaleRectComponent(double value, double scale, double lo, double hi) {
    const double scaled = value * scale;
    if (!std::isfinite(scaled)) {
        return static_cast<long long>(lo);
    }
    if (scaled <= lo) {
        return static_cast<long long>(lo);
    }
    if (scaled >= hi) {
        return static_cast<long long>(hi);
    }
    return static_cast<long long>(std::lround(scaled));
}

} // namespace detail

inline ChoiceRect MapRectToScreen(const std::vector<int> &rect, int screen_w, int screen_h) {
    ChoiceRect out = {0, 0, 0, 0};
    if (screen_w <= 0 || screen_h <= 0) {
        return out;
    }

    long long x = 0;
    long long y = 0;
    long long w = 0;
    long long h = 0;
    if (rect.size() == 5) {
        // 5 元素形状：[mode, x1, y1, x2, y2]；用 64 位相减避免 int 溢出
        x = rect[1];
        y = rect[2];
        w = static_cast<long long>(rect[3]) - static_cast<long long>(rect[1]);
        h = static_cast<long long>(rect[4]) - static_cast<long long>(rect[2]);
    } else if (rect.size() == 4) {
        // 4 元素形状：[x, y, w, h]
        x = rect[0];
        y = rect[1];
        w = rect[2];
        h = rect[3];
    } else {
        return out;
    }
    if (w < 0 || h < 0) {
        return out;
    }

    const double scale_x = static_cast<double>(screen_w) / 1024.0;
    const double scale_y = static_cast<double>(screen_h) / 768.0;
    // 起点保留 [-screen, 2*screen] 的越界量，尺寸夹到 [0, screen]；
    // 随后与画面求交，越界时收缩尺寸而不是平移整块矩形，保持 srcrect/dstrect 对齐。
    const long long mx = detail::scaleRectComponent(
        static_cast<double>(x), scale_x, -static_cast<double>(screen_w),
        2.0 * static_cast<double>(screen_w));
    const long long my = detail::scaleRectComponent(
        static_cast<double>(y), scale_y, -static_cast<double>(screen_h),
        2.0 * static_cast<double>(screen_h));
    const long long mw = detail::scaleRectComponent(
        static_cast<double>(w), scale_x, 0.0, static_cast<double>(screen_w));
    const long long mh = detail::scaleRectComponent(
        static_cast<double>(h), scale_y, 0.0, static_cast<double>(screen_h));

    const long long x0 = std::max<long long>(0, std::min<long long>(screen_w, mx));
    const long long y0 = std::max<long long>(0, std::min<long long>(screen_h, my));
    const long long x1 = std::min<long long>(screen_w, mx + mw);
    const long long y1 = std::min<long long>(screen_h, my + mh);
    out.x = static_cast<int>(x0);
    out.y = static_cast<int>(y0);
    out.w = static_cast<int>(std::max<long long>(0, x1 - x0));
    out.h = static_cast<int>(std::max<long long>(0, y1 - y0));
    return out;
}

// 贴图模式下的标签绘制决策：底图自带按钮文字时作者可设 showChoiceLabels=false
// 关闭 core choice label 的叠加；空 label 一律不绘制（避免画出空白或多余括号）。
inline bool ShowMapChoiceLabel(const ContentView &view, const std::string &label) {
    if (label.empty() || !view.menu_map.show_choice_labels) {
        return false;
    }
    return true;
}

// 系统动作白名单：quit 精确匹配；save:N / load:N 的 N 必须是 0..2 单字符数字。
// 无参数形式（"load"/"save"）、越界槽、多位数、大小写变体一律返回空串，
// 由调用方按普通选项处理，不 Fatal。
inline bool IsSlottedSystemAction(const std::string &action) {
    if (action.size() != 6) {
        return false;
    }
    if (action[0] != 's' || action[1] != 'a' || action[2] != 'v' ||
        action[3] != 'e' || action[4] != ':') {
        if (action[0] != 'l' || action[1] != 'o' || action[2] != 'a' ||
            action[3] != 'd' || action[4] != ':') {
            return false;
        }
    }
    return action[5] >= '0' && action[5] <= '2';
}

inline std::string SystemActionFor(const ContentView &view, std::size_t index) {
    if (index >= view.interaction.choice_actions.size()) {
        return std::string();
    }
    const std::string &action = view.interaction.choice_actions[index];
    if (action == "quit" || IsSlottedSystemAction(action)) {
        return action;
    }
    return std::string();
}

} // namespace presentation
