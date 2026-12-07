// test_storyline_layout.cpp —— 故事线布局纯函数单测（host，无 SDL/libnx 依赖）
#include "test_harness.h"
#include "manifest/manifest.h"
#include "presentation/storyline.h"

#include <cstddef>
#include <limits>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

StorylineNode MakeNode(const std::string &id, double x, double y, double w, double h) {
    StorylineNode node;
    node.id = id;
    node.x = x;
    node.y = y;
    node.w = w;
    node.h = h;
    return node;
}

StorylineLink MakeLink(const std::string &from, const std::string &to) {
    StorylineLink link;
    link.from = from;
    link.to = to;
    return link;
}

const presentation::StorylineNodeBox *FindByLabel(
    const std::vector<presentation::StorylineNodeBox> &boxes,
                                    const std::string &label) {
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        if (boxes[i].label == label) {
            return &boxes[i];
        }
    }
    return NULL;
}

} // namespace

TEST(storyline_layout_empty_manifest) {
    StorylineManifest manifest;
    std::set<std::string> read_nodes;
    std::vector<presentation::StorylineNodeBox> nodes(2);
    std::vector<std::pair<std::size_t, std::size_t> > links(3);

    CHECK(presentation::LayoutStoryline(manifest, read_nodes, nodes, links) == 0);
    CHECK(nodes.empty());
    CHECK(links.empty());

    // present=true 但无节点/连线，且输出容器需先清空（幂等）。
    manifest.present = true;
    manifest.title = "Storyline";
    nodes.push_back(presentation::StorylineNodeBox());
    links.push_back(std::make_pair(std::size_t(1), std::size_t(2)));
    CHECK(presentation::LayoutStoryline(manifest, read_nodes, nodes, links) == 0);
    CHECK(nodes.empty());
    CHECK(links.empty());
}

TEST(storyline_layout_coordinate_mapping) {
    StorylineManifest manifest;
    manifest.present = true;
    manifest.nodes.push_back(MakeNode("center", 0.5, 0.5, 0.1, 0.1));
    // 0.333*1280=426.24 -> 426；0.666*720=479.52 -> 480（llround 四舍五入）。
    manifest.nodes.push_back(MakeNode("rounding", 0.333, 0.666, 0.001, 0.001));
    // 位置不钳进屏幕：负数 / 超出 1.0 的坐标照常映射。
    manifest.nodes.push_back(MakeNode("outside", -0.1, 1.25, 0.05, 0.05));

    std::set<std::string> read_nodes;
    std::vector<presentation::StorylineNodeBox> nodes;
    std::vector<std::pair<std::size_t, std::size_t> > links;
    CHECK(presentation::LayoutStoryline(manifest, read_nodes, nodes, links) == 3);
    CHECK(nodes.size() == 3);
    if (nodes.size() == 3) {
        CHECK(nodes[0].x == 640 && nodes[0].y == 360);
        CHECK(nodes[0].w == 128 && nodes[0].h == 72);
        CHECK(nodes[1].x == 426 && nodes[1].y == 480);
        CHECK(nodes[1].w == 1 && nodes[1].h == 1);
        CHECK(nodes[2].x == -128 && nodes[2].y == 900);
        CHECK(nodes[2].w == 64 && nodes[2].h == 36);
    }
    CHECK(links.empty());
}

TEST(storyline_layout_label_fallback) {
    StorylineManifest manifest;
    manifest.present = true;
    manifest.nodes.push_back(MakeNode("NODE_A", 0.1, 0.1, 0.1, 0.1));
    StorylineNode with_label = MakeNode("NODE_B", 0.3, 0.1, 0.1, 0.1);
    with_label.label = "Branch Point";
    manifest.nodes.push_back(with_label);
    // id 与 label 皆空：仍输出节点，label 保持空串。
    manifest.nodes.push_back(MakeNode("", 0.5, 0.1, 0.1, 0.1));

    std::set<std::string> read_nodes;
    std::vector<presentation::StorylineNodeBox> nodes;
    std::vector<std::pair<std::size_t, std::size_t> > links;
    CHECK(presentation::LayoutStoryline(manifest, read_nodes, nodes, links) == 3);
    CHECK(nodes.size() == 3);
    if (nodes.size() == 3) {
        CHECK(nodes[0].label == "NODE_A");
        CHECK(nodes[1].label == "Branch Point");
        CHECK(nodes[2].label.empty());
    }
}

TEST(storyline_layout_read_marking_exact_match) {
    StorylineManifest manifest;
    manifest.present = true;
    manifest.nodes.push_back(MakeNode("NODE_A", 0.1, 0.1, 0.1, 0.1));
    manifest.nodes.push_back(MakeNode("NODE_B", 0.3, 0.1, 0.1, 0.1));
    manifest.nodes.push_back(MakeNode("NODE_A_EX", 0.5, 0.1, 0.1, 0.1));

    std::set<std::string> read_nodes;
    read_nodes.insert("NODE_A");
    read_nodes.insert("node_a");
    read_nodes.insert("NODE_A ");
    std::vector<presentation::StorylineNodeBox> nodes;
    std::vector<std::pair<std::size_t, std::size_t> > links;
    CHECK(presentation::LayoutStoryline(manifest, read_nodes, nodes, links) == 3);
    CHECK(nodes.size() == 3);
    if (nodes.size() == 3) {
        CHECK(nodes[0].read);
        CHECK(!nodes[1].read);
        CHECK(!nodes[2].read); // 前缀相同但 id 不同，不得点亮。
    }
}

TEST(storyline_layout_invalid_nodes_skipped) {
    StorylineManifest manifest;
    manifest.present = true;
    manifest.nodes.push_back(MakeNode("zero_w", 0.1, 0.1, 0.0, 0.1));
    manifest.nodes.push_back(MakeNode("zero_h", 0.1, 0.1, 0.1, 0.0));
    manifest.nodes.push_back(MakeNode("neg_w", 0.1, 0.1, -0.1, 0.1));
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    manifest.nodes.push_back(MakeNode("nan_x", nan, 0.1, 0.1, 0.1));
    manifest.nodes.push_back(MakeNode("inf_y", 0.1, inf, 0.1, 0.1));
    manifest.nodes.push_back(MakeNode("nan_w", 0.1, 0.1, nan, 0.1));
    manifest.nodes.push_back(MakeNode("valid", 0.7, 0.7, 0.1, 0.1));

    std::set<std::string> read_nodes;
    std::vector<presentation::StorylineNodeBox> nodes;
    std::vector<std::pair<std::size_t, std::size_t> > links;
    CHECK(presentation::LayoutStoryline(manifest, read_nodes, nodes, links) == 1);
    CHECK(nodes.size() == 1);
    if (!nodes.empty()) {
        CHECK(nodes[0].label == "valid");
        CHECK(nodes[0].x == 896 && nodes[0].y == 504);
    }
    const char *invalid_labels[] = {"zero_w", "zero_h", "neg_w", "nan_x", "inf_y", "nan_w"};
    for (std::size_t i = 0; i < sizeof(invalid_labels) / sizeof(invalid_labels[0]); ++i) {
        CHECK(FindByLabel(nodes, invalid_labels[i]) == NULL);
    }
}

TEST(storyline_layout_link_filtering_and_order) {
    StorylineManifest manifest;
    manifest.present = true;
    // 声明顺序 A, C, B：映射出的索引必须是 0, 1, 2 而非 id 字典序。
    manifest.nodes.push_back(MakeNode("A", 0.1, 0.1, 0.1, 0.1));
    manifest.nodes.push_back(MakeNode("C", 0.3, 0.1, 0.1, 0.1));
    manifest.nodes.push_back(MakeNode("B", 0.5, 0.1, 0.1, 0.1));
    manifest.nodes.push_back(MakeNode("SKIPPED", 0.7, 0.1, 0.0, 0.1));
    manifest.links.push_back(MakeLink("A", "B"));
    manifest.links.push_back(MakeLink("B", "C"));
    manifest.links.push_back(MakeLink("A", "MISSING"));
    manifest.links.push_back(MakeLink("SKIPPED", "B"));
    manifest.links.push_back(MakeLink("C", "A"));
    manifest.links.push_back(MakeLink("MISSING", "UNKNOWN"));

    std::set<std::string> read_nodes;
    std::vector<presentation::StorylineNodeBox> nodes;
    std::vector<std::pair<std::size_t, std::size_t> > links;
    CHECK(presentation::LayoutStoryline(manifest, read_nodes, nodes, links) == 3);
    CHECK(nodes.size() == 3);
    CHECK(links.size() == 3);
    if (links.size() == 3) {
        CHECK(links[0] == std::make_pair(std::size_t(0), std::size_t(2)));
        CHECK(links[1] == std::make_pair(std::size_t(2), std::size_t(1)));
        CHECK(links[2] == std::make_pair(std::size_t(1), std::size_t(0)));
    }
}

TEST(storyline_link_endpoints_facing_sides) {
    using presentation::StorylineNodeBox;
    int x1 = -1, y1 = -1, x2 = -1, y2 = -1;

    // 水平：A 在左，端点应落在 A 右边与 B 左边。
    StorylineNodeBox a;
    a.x = 100; a.y = 100; a.w = 100; a.h = 40;
    StorylineNodeBox b;
    b.x = 400; b.y = 100; b.w = 100; b.h = 40;
    presentation::LinkEndpoints(a, b, x1, y1, x2, y2);
    CHECK(x1 == 200 && y1 == 120);
    CHECK(x2 == 400 && y2 == 120);
    CHECK(x1 >= a.x + a.w - 1 && x2 <= b.x + 1);
    CHECK(y1 >= a.y && y1 <= a.y + a.h && y2 >= b.y && y2 <= b.y + b.h);

    // 垂直：A 在上，端点应落在 A 下边与 B 上边。
    StorylineNodeBox c;
    c.x = 100; c.y = 100; c.w = 40; c.h = 100;
    StorylineNodeBox d;
    d.x = 100; d.y = 400; d.w = 40; d.h = 100;
    presentation::LinkEndpoints(c, d, x1, y1, x2, y2);
    CHECK(x1 == 120 && y1 == 200);
    CHECK(x2 == 120 && y2 == 400);
    CHECK(y1 >= c.y + c.h - 1 && y2 <= d.y + 1);
    CHECK(x1 >= c.x && x1 <= c.x + c.w && x2 >= d.x && x2 <= d.x + d.w);

    // 对角：两个角点，方向正确且数值明确。
    StorylineNodeBox e;
    e.x = 0; e.y = 0; e.w = 100; e.h = 100;
    StorylineNodeBox f;
    f.x = 300; f.y = 300; f.w = 100; f.h = 100;
    presentation::LinkEndpoints(e, f, x1, y1, x2, y2);
    CHECK(x1 == 100 && y1 == 100);
    CHECK(x2 == 300 && y2 == 300);

    // 中心重合（尺寸不同）：dx=dy=0 不得除零，输出双方中心。
    StorylineNodeBox g;
    g.x = 100; g.y = 100; g.w = 100; g.h = 100;
    StorylineNodeBox h;
    h.x = 120; h.y = 120; h.w = 60; h.h = 60;
    presentation::LinkEndpoints(g, h, x1, y1, x2, y2);
    CHECK(x1 == 150 && y1 == 150 && x2 == 150 && y2 == 150);

    // 零尺寸框：退化为自身中心。
    StorylineNodeBox z;
    z.x = 55; z.y = 66; z.w = 0; z.h = 0;
    StorylineNodeBox t;
    t.x = 200; t.y = 66; t.w = 10; t.h = 10;
    presentation::LinkEndpoints(z, t, x1, y1, x2, y2);
    CHECK(x1 == 55 && y1 == 66);
}
