// platform_backend.h —— 平台无关后端接口（宿主与 Switch 共用）
#pragma once
#include <string>

namespace platform {
enum InputBit {
    kInputNone=0, kInputConfirm=1<<0, kInputCancel=1<<1, kInputUp=1<<2,
    kInputDown=1<<3, kInputLeft=1<<4, kInputRight=1<<5, kInputPlus=1<<6,
    kInputSave=1<<7,
    // 系统菜单与存档共用同一 bit；显式初始化保证枚举值不变。
    kInputMenu=1<<7
};
typedef unsigned InputMask;
class AudioSink {
public:
    virtual ~AudioSink() {}
    virtual void playBgm(const std::string &path, bool play, int fade_ms, bool loop) = 0;
    virtual void playSe(const std::string &path, double volume) = 0;
    virtual void setVolumes(int bgm_0_100, int se_0_100) = 0;
    virtual const std::string &activeBgmPath() const = 0;
    virtual void playVoice(const std::string &path, bool interrupt_previous) = 0;
    // 停播全部 SE；channel 0 的语音保留通道不受影响
    virtual void stopAllSe() = 0;
};
class PlatformBackend {
public:
    virtual ~PlatformBackend() {}
    virtual bool init() = 0;
    virtual void shutdown() = 0;
    virtual bool running() = 0;
    virtual InputMask pollInput() = 0;
    virtual unsigned nowMs() = 0;
    virtual void present() = 0;
    virtual void *rendererHandle() = 0;
    virtual void *loadFont(const std::string &path, int pt_size) = 0;
    virtual AudioSink *audio() = 0;
    virtual bool readFile(const std::string &path, std::string &out) = 0;
    virtual const std::string &saveFilePath() = 0;
    virtual const std::string &logPath() = 0;
    virtual void log(const char *message) = 0;
};
} // namespace platform
