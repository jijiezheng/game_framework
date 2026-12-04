// pack_index.h —— 平台无关的包索引解析与字体/包 id 选择（header-only）
#pragma once
#include <json.hpp>

#include "manifest/manifest.h"

#include <string>
#include <vector>

namespace shell {

// 包索引：roots 为包根目录列表，font 为可选的统一字体
struct PackIndex {
    std::vector<std::string> roots;
    std::string font;
};

namespace detail {

using json = nlohmann::json;

inline const json *FindMember(const json &obj, const char *key) {
    if (!obj.is_object()) {
        return nullptr;
    }
    json::const_iterator it = obj.find(key);
    if (it == obj.end()) {
        return nullptr;
    }
    return &(*it);
}

} // namespace detail

// 解析 pack_index.json 文本。只接受 index_version == 1 的整数与字符串数组 packs；
// 失败时 error 写入原因，out 保持不变。
inline bool LoadPackIndex(const std::string &raw, PackIndex &out, std::string &error) {
    using detail::json;
    const json doc = json::parse(raw, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        error = "pack index is not a JSON object";
        return false;
    }

    const json *version = detail::FindMember(doc, "index_version");
    if (version == nullptr || !version->is_number_integer() || *version != json(1)) {
        error = "unsupported index_version";
        return false;
    }

    const json *packs = detail::FindMember(doc, "packs");
    if (packs == nullptr || !packs->is_array()) {
        error = "missing or invalid packs";
        return false;
    }

    PackIndex parsed;
    for (json::const_iterator it = packs->begin(); it != packs->end(); ++it) {
        if (!it->is_string()) {
            error = "packs must contain only strings";
            return false;
        }
        parsed.roots.push_back(it->get<std::string>());
    }

    const json *font = detail::FindMember(doc, "font");
    if (font != nullptr && font->is_string()) {
        parsed.font = font->get<std::string>();
    }

    out = parsed;
    error.clear();
    return true;
}

// 字体优先级：索引字体 > 首个非空包字体 > 回退字体
inline std::string ChooseShellFont(const PackIndex &index,
                                   const std::vector<std::string> &pack_fonts,
                                   const std::string &fallback_font) {
    if (!index.font.empty()) {
        return index.font;
    }
    for (size_t i = 0; i < pack_fonts.size(); ++i) {
        if (!pack_fonts[i].empty()) {
            return pack_fonts[i];
        }
    }
    return fallback_font;
}

// 包内 manifest.font 相对包根；索引 font 相对容器根，由调用方另行解析。
// 空字体返回空串；已经是 romfs: 绝对路径时原样返回。
inline std::string ResolvePackFont(const std::string &pack_root,
                                   const std::string &font) {
    if (font.empty()) {
        return std::string();
    }
    if (font.compare(0, 6, "romfs:") == 0) {
        return font;
    }
    return JoinPath(pack_root, font);
}

// 把包根目录映射成稳定 id：非 [A-Za-z0-9_] 字符折叠为 '_'
inline std::string PackIdFromRoot(const std::string &root) {
    std::string id;
    id.reserve(root.size());
    for (size_t i = 0; i < root.size(); ++i) {
        const char c = root[i];
        const bool allowed = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                             (c >= '0' && c <= '9') || c == '_';
        id.push_back(allowed ? c : '_');
    }
    return id;
}

} // namespace shell
