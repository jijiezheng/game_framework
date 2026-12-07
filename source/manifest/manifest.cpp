// manifest.cpp —— Task 1 manifest 契约解析实现（平台无关）
#include "manifest.h"

#include <json.hpp>

#include <algorithm>
#include <cmath>

namespace {

using json = nlohmann::json;

// 查找成员；缺失或顶层不是对象时返回空指针
const json *FindMember(const json &obj, const char *key) {
    if (!obj.is_object()) {
        return nullptr;
    }
    json::const_iterator it = obj.find(key);
    if (it == obj.end()) {
        return nullptr;
    }
    return &(*it);
}

// 可选字符串字段：类型不符时当作未声明，保持默认值
void ReadOptionalString(const json &obj, const char *key, std::string &out) {
    const json *value = FindMember(obj, key);
    if (value != nullptr && value->is_string()) {
        out = value->get<std::string>();
    }
}

// rect 只接受长度 4 的有限数字数组；每项须落在 [0,1]，且宽高为正。
bool ReadRect(const json *value, double &x, double &y, double &w, double &h) {
    if (value == nullptr || !value->is_array() || value->size() != 4) {
        return false;
    }
    double components[4] = {0.0, 0.0, 0.0, 0.0};
    std::size_t index = 0;
    for (json::const_iterator it = value->begin(); it != value->end(); ++it, ++index) {
        if (!it->is_number()) {
            return false;
        }
        const double number = it->get<double>();
        if (!std::isfinite(number) || number < 0.0 || number > 1.0) {
            return false;
        }
        components[index] = number;
    }
    if (components[2] <= 0.0 || components[3] <= 0.0) {
        return false;
    }
    x = components[0];
    y = components[1];
    w = components[2];
    h = components[3];
    return true;
}

// 可选数值：类型不符或非有限时保留默认值，否则钳到 [lo, hi]。
double ClampNumber(const json *value, double lo, double hi, double fallback) {
    if (value == nullptr || !value->is_number()) {
        return fallback;
    }
    const double number = value->get<double>();
    if (!std::isfinite(number)) {
        return fallback;
    }
    return std::max(lo, std::min(hi, number));
}

int ClampInteger(const json *value, int lo, int hi, int fallback) {
    if (value == nullptr || !value->is_number()) {
        return fallback;
    }
    const double number = value->get<double>();
    if (!std::isfinite(number)) {
        return fallback;
    }
    if (number <= lo) {
        return lo;
    }
    if (number >= hi) {
        return hi;
    }
    return static_cast<int>(number);
}

void ReadNameplate(const json *value, NameplateManifest &out);

// rect / text_rect 任一非法时整项视为未声明，保持 out 的默认禁用状态；
// 局部其它字段非法只禁用该项，不影响 manifest 其余字段。
void ReadDialogueBox(const json *value, DialogueBoxManifest &out) {
    if (value == nullptr || !value->is_object()) {
        return;
    }
    DialogueBoxManifest parsed;
    if (!ReadRect(FindMember(*value, "rect"), parsed.x, parsed.y,
                  parsed.w, parsed.h)) {
        return;
    }
    // 声明了 text_rect 但非法 → 整个 dialogue_box 禁用；未声明才走内缩推导。
    const json *text_rect = FindMember(*value, "text_rect");
    if (text_rect != nullptr) {
        if (!ReadRect(text_rect, parsed.text_x, parsed.text_y,
                      parsed.text_w, parsed.text_h)) {
            return;
        }
        parsed.text_rect_present = true;
    }
    parsed.present = true;
    ReadOptionalString(*value, "color", parsed.color);
    parsed.opacity =
        ClampNumber(FindMember(*value, "opacity"), 0.0, 1.0, parsed.opacity);
    parsed.line_height = ClampInteger(FindMember(*value, "line_height"), 8, 96,
                                      parsed.line_height);
    parsed.choice_lines = ClampInteger(FindMember(*value, "choice_lines"), 1, 14,
                                       parsed.choice_lines);
    ReadNameplate(FindMember(*value, "nameplate"), parsed.nameplate);
    out = parsed;
}

// 名牌非法只影响自身：rect/text_rect 非法时保持 out 的默认禁用状态。
void ReadNameplate(const json *value, NameplateManifest &out) {
    if (value == nullptr || !value->is_object()) {
        return;
    }
    NameplateManifest parsed;
    if (!ReadRect(FindMember(*value, "rect"), parsed.x, parsed.y,
                  parsed.w, parsed.h)) {
        return;
    }
    const json *text_rect = FindMember(*value, "text_rect");
    if (text_rect != nullptr) {
        if (!ReadRect(text_rect, parsed.text_x, parsed.text_y,
                      parsed.text_w, parsed.text_h)) {
            return;
        }
        parsed.text_rect_present = true;
    }
    parsed.present = true;
    ReadOptionalString(*value, "color", parsed.color);
    ReadOptionalString(*value, "text_color", parsed.text_color);
    parsed.opacity =
        ClampNumber(FindMember(*value, "opacity"), 0.0, 1.0, parsed.opacity);
    out = parsed;
}

// assets 是 assetId → 相对包根目录路径的映射；非字符串项忽略
void ReadAssets(const json *value, std::map<std::string, std::string> &out) {
    if (value == nullptr || !value->is_object()) {
        return;
    }
    for (json::const_iterator it = value->begin(); it != value->end(); ++it) {
        if (it.value().is_string()) {
            out[it.key()] = it.value().get<std::string>();
        }
    }
}

// credits 是制作人员数组；仅接受 role/name 均为字符串的对象条目，其余忽略
void ReadCredits(const json *value, std::vector<CreditLine> &out) {
    if (value == nullptr || !value->is_array()) {
        return;
    }
    for (json::const_iterator it = value->begin(); it != value->end(); ++it) {
        if (!it->is_object()) {
            continue;
        }
        const json *role = FindMember(*it, "role");
        const json *name = FindMember(*it, "name");
        if (role == nullptr || name == nullptr ||
            !role->is_string() || !name->is_string()) {
            continue;
        }
        CreditLine line;
        line.role = role->get<std::string>();
        line.name = name->get<std::string>();
        out.push_back(line);
    }
}

// system_menu 可选对象：非对象整体按缺省处理；items 非数组时忽略；
// 单项须为对象且含字符串 action，label 可选；未知 action 由表现层过滤。
void ReadSystemMenu(const json *value, SystemMenuManifest &out) {
    if (value == nullptr || !value->is_object()) {
        return;
    }
    SystemMenuManifest parsed;
    parsed.present = true;
    ReadOptionalString(*value, "title", parsed.title);
    const json *items = FindMember(*value, "items");
    if (items == nullptr || !items->is_array()) {
        out = parsed;
        return;
    }
    for (json::const_iterator it = items->begin(); it != items->end(); ++it) {
        if (!it->is_object()) {
            continue;
        }
        const json *action = FindMember(*it, "action");
        if (action == nullptr || !action->is_string()) {
            continue;
        }
        SystemMenuItem item;
        item.action = action->get<std::string>();
        ReadOptionalString(*it, "label", item.label);
        parsed.items.push_back(item);
    }
    out = parsed;
}

// storyline 可选对象：非对象整体按缺省处理；nodes/links 非数组时忽略；
// 节点须含字符串 id 与数值 x/y/w/h，label 可选；连线须含字符串 from/to。
// 非法条目静默跳过，不改 present，不触发 Fatal；未知字段忽略，合法条目保序。
void ReadStoryline(const json *value, StorylineManifest &out) {
    if (value == nullptr || !value->is_object()) {
        return;
    }
    StorylineManifest parsed;
    parsed.present = true;
    ReadOptionalString(*value, "title", parsed.title);

    const json *nodes = FindMember(*value, "nodes");
    if (nodes != nullptr && nodes->is_array()) {
        for (json::const_iterator it = nodes->begin(); it != nodes->end(); ++it) {
            if (!it->is_object()) {
                continue;
            }
            const json *id = FindMember(*it, "id");
            const json *x = FindMember(*it, "x");
            const json *y = FindMember(*it, "y");
            const json *w = FindMember(*it, "w");
            const json *h = FindMember(*it, "h");
            if (id == nullptr || !id->is_string() ||
                x == nullptr || !x->is_number() ||
                y == nullptr || !y->is_number() ||
                w == nullptr || !w->is_number() ||
                h == nullptr || !h->is_number()) {
                continue;
            }
            StorylineNode node;
            node.id = id->get<std::string>();
            ReadOptionalString(*it, "label", node.label);
            node.x = x->get<double>();
            node.y = y->get<double>();
            node.w = w->get<double>();
            node.h = h->get<double>();
            parsed.nodes.push_back(node);
        }
    }

    const json *links = FindMember(*value, "links");
    if (links != nullptr && links->is_array()) {
        for (json::const_iterator it = links->begin(); it != links->end(); ++it) {
            if (!it->is_object()) {
                continue;
            }
            const json *from = FindMember(*it, "from");
            const json *to = FindMember(*it, "to");
            if (from == nullptr || to == nullptr ||
                !from->is_string() || !to->is_string()) {
                continue;
            }
            StorylineLink link;
            link.from = from->get<std::string>();
            link.to = to->get<std::string>();
            parsed.links.push_back(link);
        }
    }
    out = parsed;
}

ManifestStatus Fail(ManifestStatus status, const char *message, std::string &error) {
    error = message;
    return status;
}

} // namespace

ManifestStatus LoadManifest(const std::string &raw, Manifest &out, std::string &error) {
    const json doc = json::parse(raw, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        return Fail(ManifestStatus::ParseError, "manifest is not a JSON object", error);
    }

    const json *version = FindMember(doc, "format_version");
    if (version == nullptr || !version->is_number_integer() || *version != json(1)) {
        return Fail(ManifestStatus::UnsupportedVersion, "unsupported format_version", error);
    }

    const json *title = FindMember(doc, "title");
    if (title == nullptr || !title->is_string() || title->get<std::string>().empty()) {
        return Fail(ManifestStatus::MissingField, "missing or invalid title", error);
    }
    const json *entry = FindMember(doc, "entry");
    if (entry == nullptr || !entry->is_string() || entry->get<std::string>().empty()) {
        return Fail(ManifestStatus::MissingField, "missing or invalid entry", error);
    }

    Manifest parsed;
    parsed.format_version = 1;
    parsed.title = title->get<std::string>();
    parsed.entry = entry->get<std::string>();
    ReadOptionalString(doc, "font", parsed.font);
    ReadSystemMenu(FindMember(doc, "system_menu"), parsed.system_menu);
    ReadStoryline(FindMember(doc, "storyline"), parsed.storyline);
    parsed.font_size =
        ClampInteger(FindMember(doc, "font_size"), 12, 72, parsed.font_size);
    ReadOptionalString(doc, "bg_dir", parsed.bg_dir);
    ReadOptionalString(doc, "audio_dir", parsed.audio_dir);
    ReadOptionalString(doc, "framework_min", parsed.framework_min);
    ReadOptionalString(doc, "boot", parsed.boot);
    if (parsed.boot != "game" && parsed.boot != "menu") {
        parsed.boot = "menu";
    }
    ReadAssets(FindMember(doc, "assets"), parsed.assets);
    ReadCredits(FindMember(doc, "credits"), parsed.credits);
    ReadDialogueBox(FindMember(doc, "dialogue_box"), parsed.dialogue_box);

    out = parsed;
    error.clear();
    return ManifestStatus::Ok;
}

bool ResolveAsset(const Manifest &manifest, const std::string &asset_id, std::string &path) {
    std::map<std::string, std::string>::const_iterator it = manifest.assets.find(asset_id);
    if (it == manifest.assets.end()) {
        path.clear();
        return false;
    }
    path = it->second;
    return true;
}

std::string JoinPath(const std::string &root, const std::string &relative) {
    size_t root_end = root.size();
    while (root_end > 0 && root[root_end - 1] == '/') {
        --root_end;
    }
    size_t rel_start = 0;
    while (rel_start < relative.size() && relative[rel_start] == '/') {
        ++rel_start;
    }
    const std::string trimmed_root = root.substr(0, root_end);
    const std::string trimmed_relative = relative.substr(rel_start);
    if (trimmed_root.empty()) {
        return trimmed_relative;
    }
    if (trimmed_relative.empty()) {
        return trimmed_root;
    }
    return trimmed_root + "/" + trimmed_relative;
}
