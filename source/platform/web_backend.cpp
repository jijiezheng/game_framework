// web_backend.cpp —— Web/Emscripten 平台后端实现
//
// 所有 SDL / Emscripten 类型与调用封闭在本文件；web_backend.h 保持平台无关。
#include "platform/web_backend.h"

#include "platform/sdl_audio_sink.h"
#include "platform/web_input_map.h"
#include "platform/web_path.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_mixer.h>
#include <SDL2/SDL_ttf.h>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#else
#ifndef EMSCRIPTEN_KEEPALIVE
#define EMSCRIPTEN_KEEPALIVE
#endif
#endif

#include <cstdio>
#include <deque>
#include <fstream>
#include <iterator>
#include <map>
#include <new>
#include <string>
#include <vector>

namespace {

const int kScreenW = 1280;
const int kScreenH = 720;
const char kSaveFilePath[] = "sdmc:/game_dev_save.json";
const char kLogFilePath[] = "sdmc:/game_dev.log";

// JS 侧通过 web_push_key 投递原始 KeyboardEvent.code；pollInput 每帧全部取走。
std::deque<std::string> &WebKeyQueue() {
    static std::deque<std::string> queue;
    return queue;
}

// 浏览器不关闭标签页：退出只是停止 C++ 主循环。
bool &WebRunningFlag() {
    static bool running = true;
    return running;
}

void AudioLog(const char *message, void *context) {
    static_cast<WebBackend *>(context)->log(message);
}

} // namespace

// Task 7 的 HTML 外壳可直接调用：
//   Module.ccall('web_push_key', null, ['string'], ["Enter"]) —— 投递 DOM code
//   Module._web_request_quit()     —— 请求停止主循环（不关闭标签页）
extern "C" {

EMSCRIPTEN_KEEPALIVE void web_push_key(const char *code) {
    if (code == nullptr) {
        return;
    }
    WebKeyQueue().push_back(std::string(code));
}

EMSCRIPTEN_KEEPALIVE void web_request_quit() {
    WebRunningFlag() = false;
}

} // extern "C"

// ---- WebBackend 内部实现 ---------------------------------------------------

struct WebBackend::Impl {
    SDL_Window *window;
    SDL_Renderer *renderer;
    std::vector<TTF_Font *> fonts;              // 字体句柄所有权
    std::map<std::string, void *> font_cache;   // 路径+字号 → 已加载字体
    SdlAudioSink *audio;
    bool inited;
    bool video_ok;
    bool ttf_ok;
    bool img_ok;
    bool mixer_ok;
    std::deque<std::string> *input_queue;

    Impl()
        : window(nullptr),
          renderer(nullptr),
          audio(nullptr),
          inited(false),
          video_ok(false),
          ttf_ok(false),
          img_ok(false),
          mixer_ok(false),
          input_queue(&WebKeyQueue()) {}
};

// ---- PlatformBackend 实现 --------------------------------------------------

WebBackend::WebBackend() : mImpl(new (std::nothrow) Impl()) {}

WebBackend::~WebBackend() {
    shutdown();
    delete mImpl;
    mImpl = nullptr;
}

bool WebBackend::init() {
    if (mImpl == nullptr) {
        return false;
    }
    if (mImpl->inited) {
        return true;
    }

    log("W1 SDL video");
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        log("W1 SDL_INIT_FAIL");
        shutdown();
        return false;
    }
    mImpl->video_ok = true;

    mImpl->window = SDL_CreateWindow("galgame", 0, 0, kScreenW, kScreenH,
                                     SDL_WINDOW_SHOWN);
    if (mImpl->window == nullptr) {
        log("W2 WINDOW_FAIL");
        shutdown();
        return false;
    }
    mImpl->renderer = SDL_CreateRenderer(mImpl->window, -1, SDL_RENDERER_SOFTWARE);
    if (mImpl->renderer == nullptr) {
        mImpl->renderer = SDL_CreateRenderer(mImpl->window, -1,
                                             SDL_RENDERER_ACCELERATED);
    }
    if (mImpl->renderer == nullptr) {
        log("W3 RENDERER_FAIL");
        shutdown();
        return false;
    }

    log("W5 TTF_Init");
    if (TTF_Init() != 0) {
        log("W5 TTF_FAIL");
        shutdown();
        return false;
    }
    mImpl->ttf_ok = true;

    // 解码器失败不致命：交给表现层的负缓存兜底，与 Switch 行为一致。
    log("W5 IMG_Init");
    const int img_flags = IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);
    if ((img_flags & (IMG_INIT_PNG | IMG_INIT_JPG)) == 0) {
        log("W5 IMG_INIT_FAIL");
    } else {
        mImpl->img_ok = true;
    }

    // 音频失败不致命：audio() 返回 nullptr，main 静音继续。
    log("W6 SDL audio subsystem");
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        log("W6 AUDIO_SUBSYS_FAIL");
    } else if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048) != 0) {
        log("W7 MIX_OPEN_FAIL");
    } else {
        Mix_AllocateChannels(8);
        Mix_ReserveChannels(1);  // channel 0 专供语音；SE 用 -1 自动选通道
        mImpl->mixer_ok = true;
        mImpl->audio = new (std::nothrow) SdlAudioSink(&AudioLog, this);
        if (mImpl->audio == nullptr) {
            log("W7 AUDIO_SINK_ALLOC_FAIL");
        } else {
            log("W8 AUDIO_OK");
        }
    }

    mImpl->inited = true;
    return true;
}

void WebBackend::shutdown() {
    if (mImpl == nullptr) {
        return;
    }
    // 逆序释放；每个句柄判空，保证重复调用与 init 中途失败都安全。
    for (size_t i = 0; i < mImpl->fonts.size(); ++i) {
        if (mImpl->fonts[i] != nullptr) {
            TTF_CloseFont(mImpl->fonts[i]);
        }
    }
    mImpl->fonts.clear();
    mImpl->font_cache.clear();

    if (mImpl->mixer_ok) {
        Mix_HaltMusic();
        Mix_HaltChannel(-1);
    }
    if (mImpl->audio != nullptr) {
        mImpl->audio->clear();
        delete mImpl->audio;
        mImpl->audio = nullptr;
    }
    if (mImpl->mixer_ok) {
        Mix_CloseAudio();
        mImpl->mixer_ok = false;
    }
    if (mImpl->ttf_ok) {
        TTF_Quit();
        mImpl->ttf_ok = false;
    }
    if (mImpl->img_ok) {
        IMG_Quit();
        mImpl->img_ok = false;
    }
    if (mImpl->renderer != nullptr) {
        SDL_DestroyRenderer(mImpl->renderer);
        mImpl->renderer = nullptr;
    }
    if (mImpl->window != nullptr) {
        SDL_DestroyWindow(mImpl->window);
        mImpl->window = nullptr;
    }
    if (mImpl->video_ok) {
        SDL_Quit();
        mImpl->video_ok = false;
    }
    mImpl->inited = false;
    log("Z9 shutdown");
}

bool WebBackend::running() {
    return WebRunningFlag();
}

platform::InputMask WebBackend::pollInput() {
#if defined(__EMSCRIPTEN__)
    // Asyncify 让出点放在所有帧入口：启动/标题外壳循环只调用 pollInput，
    // 不调用 present()，若只在 present 让出会阻塞浏览器事件派发。
    // 每帧仅此一处 sleep（游戏循环同时调用 pollInput 与 present）。
    emscripten_sleep(1);
#endif
    if (mImpl == nullptr || mImpl->input_queue == nullptr) {
        return platform::kInputNone;
    }
    platform::InputMask mask = platform::kInputNone;
    std::deque<std::string> &queue = *mImpl->input_queue;
    while (!queue.empty()) {
        mask |= platform::InputMaskFromWebKey(queue.front());
        queue.pop_front();
    }
    return mask;
}

unsigned WebBackend::nowMs() {
    return static_cast<unsigned>(SDL_GetTicks());
}

void WebBackend::present() {
    if (mImpl != nullptr && mImpl->renderer != nullptr) {
        SDL_RenderPresent(mImpl->renderer);
    }
    // 渲染专用：Asyncify 让出点已移到 pollInput()，避免同一帧 sleep 两次。
}

void *WebBackend::rendererHandle() {
    return mImpl == nullptr ? nullptr : mImpl->renderer;
}

void *WebBackend::loadFont(const std::string &path, int pt_size) {
    if (mImpl == nullptr) {
        return nullptr;
    }
    const std::string key = path + "@" + std::to_string(pt_size);
    std::map<std::string, void *>::iterator cached = mImpl->font_cache.find(key);
    if (cached != mImpl->font_cache.end()) {
        return cached->second;
    }

    TTF_Font *font = TTF_OpenFont(platform::WebVirtualPath(path).c_str(), pt_size);
    if (font == nullptr) {
        log((std::string("FONT_LOAD_FAIL ") + path).c_str());
        return nullptr;
    }
    mImpl->fonts.push_back(font);
    mImpl->font_cache[key] = font;
    return font;
}

platform::AudioSink *WebBackend::audio() {
    return mImpl == nullptr ? nullptr : mImpl->audio;
}

bool WebBackend::readFile(const std::string &path, std::string &out) {
    std::ifstream stream(platform::WebVirtualPath(path).c_str(), std::ios::binary);
    if (!stream) {
        return false;
    }
    out.assign(std::istreambuf_iterator<char>(stream),
               std::istreambuf_iterator<char>());
    return true;
}

const std::string &WebBackend::saveFilePath() {
    static const std::string path(kSaveFilePath);
    return path;
}

const std::string &WebBackend::logPath() {
    static const std::string path(kLogFilePath);
    return path;
}

void WebBackend::log(const char *message) {
    if (message == nullptr) {
        return;
    }
    // 虚拟 FS 日志：每次追加并立即 flush，init 前后与失败路径都能落盘。
    std::FILE *file = std::fopen(platform::WebVirtualPath(logPath()).c_str(), "a");
    if (file != nullptr) {
        std::fprintf(file, "%s\n", message);
        std::fflush(file);
        std::fclose(file);
    }
#if defined(__EMSCRIPTEN__)
    EM_ASM({ console.log(UTF8ToString($0)); }, message);
#endif
}
