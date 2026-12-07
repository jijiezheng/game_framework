// web_backend.h —— Web 平台后端声明
//
// 本头只依赖平台无关接口头与标准库；平台相关类型全部藏在 Impl 中。
#pragma once
#include "platform/platform_backend.h"
#include <string>

class WebBackend : public platform::PlatformBackend {
public:
    WebBackend();
    virtual ~WebBackend();
    virtual bool init();
    virtual void shutdown();
    virtual bool running();
    virtual platform::InputMask pollInput();
    virtual unsigned nowMs();
    virtual void present();
    virtual void *rendererHandle();
    virtual void *loadFont(const std::string &path, int pt_size);
    virtual platform::AudioSink *audio();
    virtual bool readFile(const std::string &path, std::string &out);
    virtual const std::string &saveFilePath();
    virtual const std::string &logPath();
    virtual void log(const char *message);
private:
    class Impl;
    Impl *mImpl;
    WebBackend(const WebBackend &);
    WebBackend &operator=(const WebBackend &);
};
