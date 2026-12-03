// assets.cpp —— 资源子系统实现（含启动日志）
#include "assets.h"
#include <switch.h>
#include <cstdio>

namespace {
bool gInited = false;
bool gAudioOk = false;
FILE *gLog = nullptr;
}

void logStep(const char *msg) {
    if (gLog == nullptr) {
        gLog = fopen("sdmc:/game_dev.log", "w");
    }
    if (gLog != nullptr) {
        fprintf(gLog, "%s\n", msg);
        fflush(gLog);  // 立即落盘，崩溃前的日志才不会丢
    }
}

bool assetsInit() {
    logStep("A1 romfsInit");
    if (R_FAILED(romfsInit())) {
        logStep("A1 ROMFS_FAIL");
        return false;
    }

    logStep("A2 TTF_Init");
    if (TTF_Init() != 0) {
        logStep("A2 TTF_FAIL");
        romfsExit();
        return false;
    }

    // 音频初始化失败不致命，降级为静音继续运行
    logStep("A3 SDL audio subsystem");
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        logStep("A3 AUDIO_SUBSYS_FAIL");
    } else {
        logStep("A4 Mix_OpenAudio");
        if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048) != 0) {
            logStep("A4 MIX_OPEN_FAIL");
        } else {
            Mix_AllocateChannels(8);
            gAudioOk = true;
            logStep("A5 AUDIO_OK");
        }
    }

    gInited = true;
    return true;
}

void assetsShutdown() {
    if (!gInited) {
        return;
    }
    if (gAudioOk) {
        Mix_CloseAudio();
    }
    TTF_Quit();
    romfsExit();
    gInited = false;
    logStep("Z9 shutdown");
    if (gLog != nullptr) {
        fclose(gLog);
        gLog = nullptr;
    }
}

SDL_Texture *loadTexture(SDL_Renderer *ren, const char *path) {
    SDL_Texture *tex = IMG_LoadTexture(ren, path);
    if (tex == nullptr) {
        printf("加载纹理失败 %s: %s\n", path, IMG_GetError());
    }
    return tex;
}

TTF_Font *loadFont(const char *path, int ptSize) {
    TTF_Font *font = TTF_OpenFont(path, ptSize);
    if (font == nullptr) {
        printf("加载字体失败 %s: %s\n", path, TTF_GetError());
    }
    return font;
}

Mix_Chunk *loadSound(const char *path) {
    if (!gAudioOk) {
        return nullptr;
    }
    Mix_Chunk *chunk = Mix_LoadWAV(path);
    if (chunk == nullptr) {
        printf("加载音效失败 %s: %s\n", path, Mix_GetError());
    }
    return chunk;
}

void playSound(Mix_Chunk *snd) {
    if (snd != nullptr && gAudioOk) {
        Mix_PlayChannel(-1, snd, 0);
    }
}

void drawText(SDL_Renderer *ren, TTF_Font *font, const char *text,
              int x, int y, SDL_Color color) {
    if (font == nullptr || text == nullptr) {
        return;
    }
    SDL_Surface *surf = TTF_RenderUTF8_Blended(font, text, color);
    if (surf == nullptr) {
        return;
    }
    SDL_Texture *tex = SDL_CreateTextureFromSurface(ren, surf);
    if (tex != nullptr) {
        SDL_Rect dst = {x, y, surf->w, surf->h};
        SDL_RenderCopy(ren, tex, nullptr, &dst);
        SDL_DestroyTexture(tex);
    }
    SDL_FreeSurface(surf);
}
