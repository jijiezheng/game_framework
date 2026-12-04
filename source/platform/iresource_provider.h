// iresource_provider.h —— 平台无关的资源读取接口
#pragma once
#include <string>

class IResourceProvider {
public:
    virtual ~IResourceProvider() {}
    virtual bool read(const std::string &path, std::string &out) const = 0;
};
