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

struct Manifest {
    int format_version = 0;
    std::string title;
    std::string entry;
    std::string font;
    std::string bg_dir;
    std::string audio_dir;
    std::string framework_min;
    std::string boot = "menu";
    std::map<std::string, std::string> assets;
    std::vector<CreditLine> credits;
};

// 解析 manifest 文本；失败时 error 写入原因，out 保持不变
ManifestStatus LoadManifest(const std::string &raw, Manifest &out, std::string &error);

// 按 assetId 查资源路径；未找到时返回 false 并清空 path
bool ResolveAsset(const Manifest &manifest, const std::string &asset_id, std::string &path);

// 把相对包根目录的路径拼到 root 下，规范化两者之间的斜杠
std::string JoinPath(const std::string &root, const std::string &relative);
