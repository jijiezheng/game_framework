// switch_backend.h —— Switch 平台后端声明
//
// 本头只依赖 Task 2 的接口头与标准库；libnx / SDL 调用全部封闭在 switch_backend.cpp。
#pragma once
#include "platform/platform_backend.h"
#include <map>
#include <string>
#include <vector>

class SwitchBackend : public platform::PlatformBackend {
public:
    SwitchBackend();
    ~SwitchBackend();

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
    // 内部音频实现只在 .cpp 定义，避免本头泄漏 SDL 类型
    class SwitchAudioSink;

    SwitchAudioSink *audio_;
    void *window_;
    void *renderer_;
    void *pad_;
    std::vector<void *> fonts_;                 // 字体句柄所有权
    std::map<std::string, void *> font_cache_;  // 路径+字号 → 已加载字体
    bool inited_;
    bool video_ok_;
    bool romfs_ok_;
    bool ttf_ok_;
    bool img_ok_;
    bool mixer_ok_;
    bool hid_ok_;
    bool log_started_;

    SwitchBackend(const SwitchBackend &);
    SwitchBackend &operator=(const SwitchBackend &);
};
