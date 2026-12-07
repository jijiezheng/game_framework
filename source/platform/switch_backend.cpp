// switch_backend.cpp —— 唯一的 libnx / SDL 平台实现文件
//
// 所有 <switch.h> / SDL 头调用只出现在本文件；对外只暴露 platform_backend.h 的句柄契约。
#include "platform/switch_backend.h"

#include "platform/bgm_dedup.h"
#include "platform/filesystem_provider.h"
#include "platform/sdl_audio_sink.h"

#include <switch.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_mixer.h>
#include <SDL2/SDL_ttf.h>

#include <cstdio>
#include <map>
#include <new>
#include <string>

namespace {

const int kScreenW = 1280;
const int kScreenH = 720;
const char kSaveFilePath[] = "sdmc:/game_dev_save.json";
const char kLogFilePath[] = "sdmc:/game_dev.log";

void AudioLog(const char *message, void *context) {
    static_cast<SwitchBackend *>(context)->log(message);
}

} // namespace

// ---- AudioSink 内部实现 ----------------------------------------------------
// switch_backend.h 保留了不透明前向声明；实现全部由共享 SdlAudioSink 提供。
struct SwitchBackend::SwitchAudioSink : public SdlAudioSink {
    explicit SwitchAudioSink(SwitchBackend *owner) : SdlAudioSink(&AudioLog, owner) {}
};

// ---- PlatformBackend 实现 --------------------------------------------------

SwitchBackend::SwitchBackend()
    : audio_(nullptr),
      window_(nullptr),
      renderer_(nullptr),
      pad_(nullptr),
      inited_(false),
      video_ok_(false),
      romfs_ok_(false),
      ttf_ok_(false),
      img_ok_(false),
      mixer_ok_(false),
      hid_ok_(false),
      log_started_(false) {
    // 构造不做 IO：平台初始化全部推迟到 init()
}

SwitchBackend::~SwitchBackend() {
    shutdown();
}

bool SwitchBackend::init() {
    if (inited_) {
        return true;
    }

    log("S1 SDL video");
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        log("S1 SDL_INIT_FAIL");
        shutdown();
        return false;
    }
    video_ok_ = true;

    window_ = SDL_CreateWindow("galgame", 0, 0, kScreenW, kScreenH, 0);
    if (window_ == nullptr) {
        log("S2 WINDOW_FAIL");
        shutdown();
        return false;
    }
    renderer_ = SDL_CreateRenderer(static_cast<SDL_Window *>(window_), -1,
                                   SDL_RENDERER_SOFTWARE);
    if (renderer_ == nullptr) {
        renderer_ = SDL_CreateRenderer(static_cast<SDL_Window *>(window_), -1,
                                       SDL_RENDERER_ACCELERATED);
    }
    if (renderer_ == nullptr) {
        log("S3 RENDERER_FAIL");
        shutdown();
        return false;
    }

    log("S4 romfsInit");
    if (R_FAILED(romfsInit())) {
        log("S4 ROMFS_FAIL");
        shutdown();
        return false;
    }
    romfs_ok_ = true;

    log("S5 TTF_Init");
    if (TTF_Init() != 0) {
        log("S5 TTF_FAIL");
        shutdown();
        return false;
    }
    ttf_ok_ = true;

    // PNG/JPEG 解码器必须显式初始化；缺这一步 IMG_LoadTexture 会静默返回空纹理，
    // 表现为「文字正常、背景/立绘空白」。失败不致命：交给每帧的负缓存兜底。
    log("S5 IMG_Init");
    const int img_flags = IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);
    if ((img_flags & (IMG_INIT_PNG | IMG_INIT_JPG)) == 0) {
        log("S5 IMG_INIT_FAIL");
    } else {
        img_ok_ = true;
    }

    // 音频失败不致命：audio() 返回 nullptr，main 静音继续
    log("S6 SDL audio subsystem");
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        log("S6 AUDIO_SUBSYS_FAIL");
    } else if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048) != 0) {
        log("S7 MIX_OPEN_FAIL");
    } else {
        Mix_AllocateChannels(8);
        Mix_ReserveChannels(1);  // channel 0 专供语音；SE 用 -1 自动选未保留通道
        mixer_ok_ = true;
        audio_ = new (std::nothrow) SwitchAudioSink(this);
        if (audio_ == nullptr) {
            log("S7 AUDIO_SINK_ALLOC_FAIL");
        } else {
            log("S8 AUDIO_OK");
        }
    }

    // 固件 20.x 必须先声明支持的手柄类型，否则所有按键都读成 0
    hidInitialize();
    hid_ok_ = true;
    hidSetSupportedNpadStyleSet(0x1FF);
    pad_ = new (std::nothrow) PadState();
    if (pad_ == nullptr) {
        log("S9 PAD_ALLOC_FAIL");
    } else {
        padInitializeDefault(static_cast<PadState *>(pad_));
    }

    inited_ = true;
    return true;
}

void SwitchBackend::shutdown() {
    // 逆序释放；每个句柄判空，保证重复调用与 init 中途失败都安全
    for (size_t i = 0; i < fonts_.size(); ++i) {
        if (fonts_[i] != nullptr) {
            TTF_CloseFont(static_cast<TTF_Font *>(fonts_[i]));
        }
    }
    fonts_.clear();
    font_cache_.clear();

    if (mixer_ok_) {
        Mix_HaltMusic();
        Mix_HaltChannel(-1);
    }
    if (audio_ != nullptr) {
        audio_->clear();
        delete audio_;
        audio_ = nullptr;
    }
    if (mixer_ok_) {
        Mix_CloseAudio();
        mixer_ok_ = false;
    }

    if (ttf_ok_) {
        TTF_Quit();
        ttf_ok_ = false;
    }
    if (img_ok_) {
        IMG_Quit();
        img_ok_ = false;
    }
    if (romfs_ok_) {
        romfsExit();
        romfs_ok_ = false;
    }
    if (renderer_ != nullptr) {
        SDL_DestroyRenderer(static_cast<SDL_Renderer *>(renderer_));
        renderer_ = nullptr;
    }
    if (window_ != nullptr) {
        SDL_DestroyWindow(static_cast<SDL_Window *>(window_));
        window_ = nullptr;
    }
    if (pad_ != nullptr) {
        delete static_cast<PadState *>(pad_);
        pad_ = nullptr;
    }
    if (hid_ok_) {
        hidExit();
        hid_ok_ = false;
    }
    if (video_ok_) {
        SDL_Quit();
        video_ok_ = false;
    }
    inited_ = false;
    log("Z9 shutdown");
}

bool SwitchBackend::running() {
    return appletMainLoop() != 0;
}

platform::InputMask SwitchBackend::pollInput() {
    if (pad_ == nullptr) {
        return platform::kInputNone;
    }
    PadState *pad = static_cast<PadState *>(pad_);
    padUpdate(pad);
    const u64 down = padGetButtonsDown(pad);

    platform::InputMask mask = platform::kInputNone;
    if (down & HidNpadButton_A) mask |= platform::kInputConfirm;
    if (down & HidNpadButton_B) mask |= platform::kInputCancel;
    if (down & HidNpadButton_Up) mask |= platform::kInputUp;
    if (down & HidNpadButton_Down) mask |= platform::kInputDown;
    if (down & HidNpadButton_Left) mask |= platform::kInputLeft;
    if (down & HidNpadButton_Right) mask |= platform::kInputRight;
    if (down & HidNpadButton_Plus) mask |= platform::kInputPlus;
    if (down & HidNpadButton_X) mask |= platform::kInputSave;
    return mask;
}

unsigned SwitchBackend::nowMs() {
    return static_cast<unsigned>(SDL_GetTicks());
}

void SwitchBackend::present() {
    if (renderer_ != nullptr) {
        SDL_RenderPresent(static_cast<SDL_Renderer *>(renderer_));
    }
}

void *SwitchBackend::rendererHandle() {
    return renderer_;
}

void *SwitchBackend::loadFont(const std::string &path, int pt_size) {
    const std::string key = path + "@" + std::to_string(pt_size);
    std::map<std::string, void *>::iterator cached = font_cache_.find(key);
    if (cached != font_cache_.end()) {
        return cached->second;
    }

    TTF_Font *font = TTF_OpenFont(path.c_str(), pt_size);
    if (font == nullptr) {
        log((std::string("FONT_LOAD_FAIL ") + path).c_str());
        return nullptr;
    }
    fonts_.push_back(font);
    font_cache_[key] = font;
    return font;
}

platform::AudioSink *SwitchBackend::audio() {
    return audio_;
}

bool SwitchBackend::readFile(const std::string &path, std::string &out) {
    FilesystemResourceProvider provider;
    return provider.read(path, out);
}

const std::string &SwitchBackend::saveFilePath() {
    static const std::string path(kSaveFilePath);
    return path;
}

const std::string &SwitchBackend::logPath() {
    static const std::string path(kLogFilePath);
    return path;
}

void SwitchBackend::log(const char *message) {
    if (message == nullptr) {
        return;
    }
    // 不依赖 SDL / romfs：首次以 "w" 截断，后续以 "a" 追加，写完立即 fflush。
    // 这样 init() 之前、失败路径以及 shutdown() 之后的日志都能落盘。
    const char *mode = log_started_ ? "a" : "w";
    log_started_ = true;
    std::FILE *file = std::fopen(logPath().c_str(), mode);
    if (file == nullptr) {
        return;
    }
    std::fprintf(file, "%s\n", message);
    std::fflush(file);
    std::fclose(file);
}
