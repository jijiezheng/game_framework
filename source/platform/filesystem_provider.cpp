// filesystem_provider.cpp —— 用 C 标准 IO 读取文件系统资源
// 契约要求使用标准 C fopen/fread，屏蔽 MSVC 的 secure-CRT 弃用警告
#define _CRT_SECURE_NO_WARNINGS
#include "platform/filesystem_provider.h"

#include <cstdio>

#if defined(__EMSCRIPTEN__)
#include "platform/web_path.h"
#endif

namespace {
// Web 虚拟 FS 不使用 Switch 的冒号目录；其余平台原样使用框架路径。
std::string NativePath(const std::string &path) {
#if defined(__EMSCRIPTEN__)
    return platform::WebVirtualPath(path);
#else
    return path;
#endif
}
} // namespace

bool FilesystemResourceProvider::read(const std::string &path, std::string &out) const {
    out.clear();
    FILE *file = std::fopen(NativePath(path).c_str(), "rb");
    if (file == nullptr) {
        return false;
    }

    char buffer[4096];
    size_t count = 0;
    while ((count = std::fread(buffer, 1, sizeof(buffer), file)) > 0) {
        out.append(buffer, count);
    }
    const bool ok = std::ferror(file) == 0;
    std::fclose(file);

    if (!ok) {
        out.clear();
    }
    return ok;
}

bool FilesystemResourceProvider::exists(const std::string &path) const {
    FILE *file = std::fopen(NativePath(path).c_str(), "rb");
    if (file == nullptr) {
        return false;
    }
    std::fclose(file);
    return true;
}
