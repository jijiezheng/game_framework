// web_path.h —— Web/Emscripten 虚拟路径与 localStorage 存档键的纯函数（header-only）
#pragma once
#include <string>

namespace platform {

// Switch 的 sdmc:/romfs: 前缀映射到 Emscripten 虚拟 FS 的 /sdmc/ 与 /romfs/。
// emcc 会把预加载目标里的 ':' 改写成 ';'，因此虚拟目录不能用冒号；
// 已经是绝对路径或其他字符串原样返回，不做规范化/大小写处理。
inline std::string WebVirtualPath(const std::string &switch_path) {
    if (switch_path.compare(0, 5, "sdmc:") == 0) {
        const std::string rest = switch_path.substr(5);
        return "/sdmc" + (rest.empty() || rest[0] != '/' ? "/" + rest : rest);
    }
    if (switch_path.compare(0, 6, "romfs:") == 0) {
        const std::string rest = switch_path.substr(6);
        return "/romfs" + (rest.empty() || rest[0] != '/' ? "/" + rest : rest);
    }
    return switch_path;
}

// localStorage 存档键：固定前缀 + 原始路径。
inline std::string WebStoreKey(const std::string &file_path) {
    return "vn_framework_store:" + file_path;
}

} // namespace platform
