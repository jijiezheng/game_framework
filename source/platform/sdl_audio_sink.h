// sdl_audio_sink.h —— SDL_mixer 音频输出共享实现（Switch / Web 共用）
//
// 平台无关：不依赖 libnx；日志通过 AudioLogFn 回调注入。
#pragma once
#include "platform/bgm_dedup.h"
#include "platform/platform_backend.h"

#include <SDL2/SDL_mixer.h>

#include <map>
#include <string>

typedef void (*AudioLogFn)(const char *message, void *context);

class SdlAudioSink : public platform::AudioSink {
public:
    SdlAudioSink(AudioLogFn log, void *context) : log_(log), context_(context) {}
    virtual ~SdlAudioSink() {}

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
            log_((std::string("VOICE_LOAD_FAIL ") + path).c_str(), context_);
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
    static int Clamp(int value, int lo, int hi) {
        if (value < lo) return lo;
        if (value > hi) return hi;
        return value;
    }

    // 设置/音源的 0..100 音量 → SDL_mixer 的 0..128
    static int MapVolume(int v0_100) {
        return Clamp(v0_100, 0, 100) * MIX_MAX_VOLUME / 100;
    }

    Mix_Music *FindOrLoadMusic(const std::string &path) {
        std::map<std::string, Mix_Music *>::iterator it = musics_.find(path);
        if (it != musics_.end()) {
            return it->second;
        }
        Mix_Music *music = Mix_LoadMUS(path.c_str());
        if (music == nullptr) {
            log_((std::string("BGM_LOAD_FAIL ") + path).c_str(), context_);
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
            log_((std::string("SE_LOAD_FAIL ") + path).c_str(), context_);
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

    AudioLogFn log_;
    void *context_;
    std::string active_;
    int se_volume_ = 80;
    std::map<std::string, Mix_Music *> musics_;
    std::map<std::string, Mix_Chunk *> chunks_;
    std::map<std::string, Mix_Chunk *> voice_chunks_;
};
