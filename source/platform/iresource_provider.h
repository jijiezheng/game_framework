// iresource_provider.h —— 平台无关的资源读取接口
#pragma once
#include <string>

class IResourceProvider {
public:
    virtual ~IResourceProvider() {}
    virtual bool read(const std::string &path, std::string &out) const = 0;
    virtual bool exists(const std::string &path) const { std::string ignored; return read(path, ignored); }
};
