// manifest.cpp —— Task 1 manifest 契约解析实现（平台无关）
#include "manifest.h"

#include <json.hpp>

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
    ReadOptionalString(doc, "bg_dir", parsed.bg_dir);
    ReadOptionalString(doc, "audio_dir", parsed.audio_dir);
    ReadOptionalString(doc, "framework_min", parsed.framework_min);
    ReadOptionalString(doc, "boot", parsed.boot);
    if (parsed.boot != "game" && parsed.boot != "menu") {
        parsed.boot = "menu";
    }
    ReadAssets(FindMember(doc, "assets"), parsed.assets);
    ReadCredits(FindMember(doc, "credits"), parsed.credits);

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
