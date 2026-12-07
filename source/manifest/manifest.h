// manifest.h —— 平台无关的 manifest.json 契约解析器
#pragma once
#include <map>
#include <string>
#include <vector>

enum class ManifestStatus {
    Ok,
    ParseError,
    MissingField,
    UnsupportedVersion
};

// 制作人员条目：role 为职责、name 为姓名
struct CreditLine {
    std::string role;
    std::string name;
};

// 说话人名牌配置：依附于 dialogue_box 的子对象，坐标同样是 0..1 归一化值。
// 颜色只保存原始字符串，由表现层负责解析，避免 manifest 反向依赖 presentation。
struct NameplateManifest {
    bool present = false;
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double h = 0.0;
    double text_x = 0.0;
    double text_y = 0.0;
    double text_w = 0.0;
    double text_h = 0.0;
    bool text_rect_present = false;
    std::string color;
    std::string text_color;
    double opacity = -1.0; // 负数表示未声明，布局层沿用父对话框透明度
};

// 全局对话框配置：坐标均为 0..1 归一化值（相对 1280×720），颜色只保存原始字符串，
// 由表现层负责解析，避免 manifest 反向依赖 presentation。
struct DialogueBoxManifest {
    bool present = false;
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double h = 0.0;
    std::string color;
    double opacity = 1.0;
    double text_x = 0.0;
    double text_y = 0.0;
    double text_w = 0.0;
    double text_h = 0.0;
    bool text_rect_present = false;
    int line_height = 40;
    int choice_lines = -1; // 负数表示未声明，布局层按 min(body_lines, 2) 推导
    NameplateManifest nameplate;
};

// 游戏内系统菜单条目：action 为框架能力白名单动作，未知动作由表现层过滤。
struct SystemMenuItem {
    std::string label;
    std::string action;
};

// 可选 manifest 对象；absent/非法输入保持 present=false，由表现层提供默认四项。
struct SystemMenuManifest {
    bool present = false;
    std::string title;
    std::vector<SystemMenuItem> items;
};

// 故事线图节点：id 对应 graph 节点；坐标为 0..1 归一化矩形，由布局层转像素。
struct StorylineNode {
    std::string id;
    std::string label;
    double x = 0.0, y = 0.0, w = 0.0, h = 0.0;
};

// 故事线图连线：声明顺序即绘制顺序，端点 id 由布局层映射到节点。
struct StorylineLink {
    std::string from;
    std::string to;
};

// 可选 manifest 对象；absent/非对象输入保持 present=false，非法条目静默跳过。
struct StorylineManifest {
    bool present = false;
    std::string title;
    std::vector<StorylineNode> nodes;
    std::vector<StorylineLink> links;
};

struct Manifest {
    int format_version = 0;
    std::string title;
    std::string entry;
    std::string font;
    int font_size = 30; // TTF 打开字号（像素）；缺省 30，旧包逐像素不变
    std::string bg_dir;
    std::string audio_dir;
    std::string framework_min;
    std::string boot = "menu";
    std::map<std::string, std::string> assets;
    std::vector<CreditLine> credits;
    DialogueBoxManifest dialogue_box;
    SystemMenuManifest system_menu;
    StorylineManifest storyline;
};

// 解析 manifest 文本；失败时 error 写入原因，out 保持不变
ManifestStatus LoadManifest(const std::string &raw, Manifest &out, std::string &error);

// 按 assetId 查资源路径；未找到时返回 false 并清空 path
bool ResolveAsset(const Manifest &manifest, const std::string &asset_id, std::string &path);

// 把相对包根目录的路径拼到 root 下，规范化两者之间的斜杠
std::string JoinPath(const std::string &root, const std::string &relative);
