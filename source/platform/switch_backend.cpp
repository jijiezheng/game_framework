// switch_backend.cpp —— 唯一的 libnx / SDL 平台实现文件
//
// 所有 <switch.h> / SDL 头调用只出现在本文件；对外只暴露 platform_backend.h 的句柄契约。
#include "platform/switch_backend.h"

#include "platform/bgm_dedup.h"
#include "platform/filesystem_provider.h"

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

int Clamp(int value, int lo, int hi) {
    if (value < lo) return lo;
    if (value > hi) return hi;
    return value;
}

// 设置/音源的 0..100 音量 → SDL_mixer 的 0..128
int MapVolume(int v0_100) {
    return Clamp(v0_100, 0, 100) * MIX_MAX_VOLUME / 100;
}

} // namespace

// ---- AudioSink 内部实现 ----------------------------------------------------

class SwitchBackend::SwitchAudioSink : public platform::AudioSink {
public:
    explicit SwitchAudioSink(SwitchBackend *owner) : owner_(owner) {}

    virtual void playBgm(const std::string &path, bool play,
                         int fade_ms, bool loop) {
        if (!ShouldPlayBgm(path, active_, play, Mix_PlayingMusic() != 0)) {
            return;  // 同名 BGM 重复请求且仍在播放：不打断当前淡入/播放
        }
        if (!play || path.empty()) {
            // 空路径视为显式停止/清场，永远执行
            if (fade_ms > 0) {
                Mix_FadeOutMusic(fade_ms);
            } else {
                Mix_HaltMusic();
            }
            active_.clear();
            return;
        }

        Mix_Music *music = FindOrLoadMusic(path);
        if (music == nullptr) {
            return;  // 加载失败不修改 active_，下次仍可重试
        }
        const int loops = loop ? -1 : 0;
        Mix_FadeInMusic(music, loops, fade_ms);
        active_ = path;
    }

    virtual void playSe(const std::string &path, double volume) {
        if (path.empty()) {
            return;
        }
        Mix_Chunk *chunk = FindOrLoadChunk(path);
        if (chunk == nullptr) {
            return;
        }
        // cue 的 volume 是 0..1 倍率（默认 1.0）；按 0..100 → 0..128 映射到 chunk 音量，
        // 与 setVolumes 设置的全局 channel 音量相乘。
        const int percent = Clamp(static_cast<int>(volume * 100.0 + 0.5), 0, 100);
        Mix_VolumeChunk(chunk, MapVolume(percent));
        Mix_PlayChannel(-1, chunk, 0);
    }

    virtual void setVolumes(int bgm_0_100, int se_0_100) {
        Mix_VolumeMusic(MapVolume(bgm_0_100));
        Mix_Volume(-1, MapVolume(se_0_100));
        se_volume_ = se_0_100;
    }

    virtual void playVoice(const std::string &path, bool interrupt_previous) {
        if (path.empty()) {
            return;
        }
        Mix_Chunk *chunk = FindOrLoadVoiceChunk(path);
        if (chunk == nullptr) {
            owner_->log((std::string("VOICE_LOAD_FAIL ") + path).c_str());
            return;  // 语音加载失败非致命：不打断游戏流程
        }
        if (interrupt_previous) {
            Mix_HaltChannel(0);
        }
        // channel 0 专供语音；用 0..100 → 0..128 映射，不传原始 0..100 给 Mix_Volume
        Mix_Volume(0, MapVolume(se_volume_));
        Mix_PlayChannel(0, chunk, 0);
    }

    virtual void stopAllSe() override {
        // 只停 SE 通道：channel 0 由 Mix_ReserveChannels(1) 预留给语音，
        // Mix_HaltChannel(-1) 会连它一起停掉，因此逐通道跳过 channel 0。
        const int total = Mix_AllocateChannels(-1);
        for (int ch = 1; ch < total; ++ch) {
            if (Mix_Playing(ch)) {
                Mix_HaltChannel(ch);
            }
        }
    }

    virtual const std::string &activeBgmPath() const {
        return active_;
    }

    // shutdown 调用：先清 active_，再释放缓存的 Mix 资源
    void clear() {
        active_.clear();
        for (std::map<std::string, Mix_Music *>::iterator it = musics_.begin();
             it != musics_.end(); ++it) {
            Mix_FreeMusic(it->second);
        }
        musics_.clear();
        for (std::map<std::string, Mix_Chunk *>::iterator it = chunks_.begin();
             it != chunks_.end(); ++it) {
            Mix_FreeChunk(it->second);
        }
        chunks_.clear();
        for (std::map<std::string, Mix_Chunk *>::iterator it = voice_chunks_.begin();
             it != voice_chunks_.end(); ++it) {
            Mix_FreeChunk(it->second);
        }
        voice_chunks_.clear();
    }

private:
    Mix_Music *FindOrLoadMusic(const std::string &path) {
        std::map<std::string, Mix_Music *>::iterator it = musics_.find(path);
        if (it != musics_.end()) {
            return it->second;
        }
        Mix_Music *music = Mix_LoadMUS(path.c_str());
        if (music == nullptr) {
            owner_->log((std::string("BGM_LOAD_FAIL ") + path).c_str());
            return nullptr;
        }
        musics_[path] = music;
        return music;
    }

    Mix_Chunk *FindOrLoadChunk(const std::string &path) {
        std::map<std::string, Mix_Chunk *>::iterator it = chunks_.find(path);
        if (it != chunks_.end()) {
            return it->second;
        }
        Mix_Chunk *chunk = Mix_LoadWAV(path.c_str());
        if (chunk == nullptr) {
            owner_->log((std::string("SE_LOAD_FAIL ") + path).c_str());
            return nullptr;
        }
        chunks_[path] = chunk;
        return chunk;
    }

    // 语音使用独立 chunk 缓存：SE 的 Mix_VolumeChunk 不会改动语音音量
    Mix_Chunk *FindOrLoadVoiceChunk(const std::string &path) {
        std::map<std::string, Mix_Chunk *>::iterator it = voice_chunks_.find(path);
        if (it != voice_chunks_.end()) {
            return it->second;
        }
        Mix_Chunk *chunk = Mix_LoadWAV(path.c_str());
        if (chunk == nullptr) {
            return nullptr;
        }
        voice_chunks_[path] = chunk;
        return chunk;
    }

    SwitchBackend *owner_;
    std::string active_;
    int se_volume_ = 80;
    std::map<std::string, Mix_Music *> musics_;
    std::map<std::string, Mix_Chunk *> chunks_;
    std::map<std::string, Mix_Chunk *> voice_chunks_;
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
