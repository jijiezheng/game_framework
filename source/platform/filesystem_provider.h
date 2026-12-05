// filesystem_provider.h —— 从文件系统读取资源的提供者
#pragma once
#include "platform/iresource_provider.h"
#include <string>

class FilesystemResourceProvider : public IResourceProvider {
public:
    bool read(const std::string &path, std::string &out) const override;
    bool exists(const std::string &path) const override;
};
