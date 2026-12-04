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

inline ChoiceRect MapRectToScreen(const std::vector<int> &rect, int screen_w, int screen_h) {
    ChoiceRect out = {0, 0, 0, 0};
    if (screen_w <= 0 || screen_h <= 0) {
        return out;
    }

    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    if (rect.size() == 5) {
        // 5 元素形状：[mode, x1, y1, x2, y2]
        x = rect[1];
        y = rect[2];
        w = rect[3] - rect[1];
        h = rect[4] - rect[2];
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
    out.x = static_cast<int>(std::lround(static_cast<double>(x) * scale_x));
    out.y = static_cast<int>(std::lround(static_cast<double>(y) * scale_y));
    out.w = static_cast<int>(std::lround(static_cast<double>(w) * scale_x));
    out.h = static_cast<int>(std::lround(static_cast<double>(h) * scale_y));

    // 钳制到画面内，避免热点越界导致点击命中错位。
    out.w = std::max(0, std::min(out.w, screen_w));
    out.h = std::max(0, std::min(out.h, screen_h));
    out.x = std::max(0, std::min(out.x, screen_w - out.w));
    out.y = std::max(0, std::min(out.y, screen_h - out.h));
    return out;
}

inline std::string SystemActionFor(const ContentView &view, std::size_t index) {
    if (index >= view.interaction.choice_actions.size()) {
        return std::string();
    }
    const std::string &action = view.interaction.choice_actions[index];
    if (action == "load" || action == "quit") {
        return action;
    }
    return std::string();
}

} // namespace presentation
