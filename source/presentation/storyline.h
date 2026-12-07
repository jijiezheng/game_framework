// storyline.h —— 故事线图归一化布局 → 屏幕像素的纯函数（header-only）
//
// 不依赖 SDL / libnx / switch.h。manifest 只提供节点白名单与声明式连线，
// 这里换算成 1280×720 的像素框、计算连线端点，供 VnView 覆盖层消费。
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "manifest/manifest.h"

namespace presentation {

// 渲染所需的节点框；默认构造的框为禁用状态。
struct StorylineNodeBox {
    int x = 0, y = 0, w = 0, h = 0;
    std::string label;
    bool read = false;
};

namespace storyline_detail {

const int kScreenW = 1280;
const int kScreenH = 720;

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

// 先乘屏幕尺寸再 llround；全程 long long 中间量，超出 int 范围钳到端点。
inline int mapToScreen(double normalized, int screen_extent) {
    const long long lo = static_cast<long long>(std::numeric_limits<int>::min());
    const long long hi = static_cast<long long>(std::numeric_limits<int>::max());
    const double product = normalized * static_cast<double>(screen_extent);
    if (product <= static_cast<double>(lo)) {
        return static_cast<int>(lo);
    }
    if (product >= static_cast<double>(hi)) {
        return static_cast<int>(hi);
    }
    return clampToInt(std::llround(product));
}

// 非有限坐标（含乘完溢出）整节点无效；位置不要求在屏幕内，宽高映射后必须为正。
inline bool validNode(const StorylineNode &node) {
    return std::isfinite(node.x) && std::isfinite(node.y) &&
           std::isfinite(node.w) && std::isfinite(node.h) &&
           std::isfinite(node.x * static_cast<double>(kScreenW)) &&
           std::isfinite(node.y * static_cast<double>(kScreenH)) &&
           std::isfinite(node.w * static_cast<double>(kScreenW)) &&
           std::isfinite(node.h * static_cast<double>(kScreenH));
}

// 从 box 中心朝 (dx,dy) 方向走到矩形边界的交点；零尺寸/零方向退化为中心。
inline void boundaryPoint(double cx, double cy, double dx, double dy,
                          const StorylineNodeBox &box, int &ox, int &oy) {
    if (dx == 0.0 && dy == 0.0) {
        ox = clampToInt(std::llround(cx));
        oy = clampToInt(std::llround(cy));
        return;
    }
    const double half_w = static_cast<double>(box.w) / 2.0;
    const double half_h = static_cast<double>(box.h) / 2.0;
    double scale = 0.0;
    if (dx == 0.0) {
        // 纯竖直：只受半高约束；零高时退回中心。
        if (half_h > 0.0) {
            scale = half_h / std::fabs(dy);
        }
    } else if (dy == 0.0) {
        // 纯水平：只受半宽约束；零宽时退回中心。
        if (half_w > 0.0) {
            scale = half_w / std::fabs(dx);
        }
    } else {
        const double scale_x = half_w > 0.0 ? half_w / std::fabs(dx) : 0.0;
        const double scale_y = half_h > 0.0 ? half_h / std::fabs(dy) : 0.0;
        scale = std::min(scale_x, scale_y);
    }
    ox = clampToInt(std::llround(cx + dx * scale));
    oy = clampToInt(std::llround(cy + dy * scale));
}

} // namespace storyline_detail

// 把 manifest.storyline 换算成整数像素布局：节点保序，label 空回退 id，
// read 按 read_nodes 精确匹配；连线端点 id 必须都命中有效节点，否则静默丢弃。
// 输出容器先清空，返回有效节点数。
inline size_t LayoutStoryline(const StorylineManifest &manifest,
                              const std::set<std::string> &read_nodes,
                              std::vector<StorylineNodeBox> &out_nodes,
                              std::vector<std::pair<size_t, size_t> > &out_links) {
    out_nodes.clear();
    out_links.clear();
    if (!manifest.present) {
        return 0;
    }

    std::map<std::string, size_t> id_to_index;
    for (size_t i = 0; i < manifest.nodes.size(); ++i) {
        const StorylineNode &node = manifest.nodes[i];
        if (!storyline_detail::validNode(node)) {
            continue;
        }
        const int x = storyline_detail::mapToScreen(node.x, storyline_detail::kScreenW);
        const int y = storyline_detail::mapToScreen(node.y, storyline_detail::kScreenH);
        const int w = storyline_detail::mapToScreen(node.w, storyline_detail::kScreenW);
        const int h = storyline_detail::mapToScreen(node.h, storyline_detail::kScreenH);
        if (w <= 0 || h <= 0) {
            continue;
        }

        StorylineNodeBox box;
        box.x = x;
        box.y = y;
        box.w = w;
        box.h = h;
        box.label = node.label.empty() ? node.id : node.label;
        box.read = read_nodes.find(node.id) != read_nodes.end();
        // 重复 id 时保留首次声明的索引，映射仅覆盖有效 emitted 节点。
        id_to_index.insert(std::make_pair(node.id, out_nodes.size()));
        out_nodes.push_back(box);
    }

    for (size_t i = 0; i < manifest.links.size(); ++i) {
        const StorylineLink &link = manifest.links[i];
        const std::map<std::string, size_t>::const_iterator from =
            id_to_index.find(link.from);
        if (from == id_to_index.end()) {
            continue;
        }
        const std::map<std::string, size_t>::const_iterator to =
            id_to_index.find(link.to);
        if (to == id_to_index.end()) {
            continue;
        }
        out_links.push_back(std::make_pair(from->second, to->second));
    }
    return out_nodes.size();
}

// 两个矩形中心连线与各自身边界的交点；零尺寸或中心重合时退回中心。
inline void LinkEndpoints(const StorylineNodeBox &from, const StorylineNodeBox &to,
                          int &x1, int &y1, int &x2, int &y2) {
    const double fx = static_cast<double>(from.x) + static_cast<double>(from.w) / 2.0;
    const double fy = static_cast<double>(from.y) + static_cast<double>(from.h) / 2.0;
    const double tx = static_cast<double>(to.x) + static_cast<double>(to.w) / 2.0;
    const double ty = static_cast<double>(to.y) + static_cast<double>(to.h) / 2.0;
    const double dx = tx - fx;
    const double dy = ty - fy;

    storyline_detail::boundaryPoint(fx, fy, dx, dy, from, x1, y1);
    storyline_detail::boundaryPoint(tx, ty, -dx, -dy, to, x2, y2);
}

} // namespace presentation
