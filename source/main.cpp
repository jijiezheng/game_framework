// main.cpp —— galgame demo 入口
#include <SDL2/SDL.h>
#include <switch.h>
#include <cstdio>
#include "assets.h"
#include "vn.h"

namespace {

constexpr int kScreenW = 1280;
constexpr int kScreenH = 720;
constexpr int kFontSize = 30;

bool initVideo(SDL_Window **win, SDL_Renderer **ren) {
    logStep("V1 SDL_Init video");
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        logStep("V1 SDL_INIT_FAIL");
        return false;
    }
    *win = SDL_CreateWindow("vn demo", 0, 0, kScreenW, kScreenH, 0);
    if (*win == nullptr) {
        logStep("V2 WINDOW_FAIL");
        return false;
    }
    *ren = SDL_CreateRenderer(*win, -1, SDL_RENDERER_SOFTWARE);
    if (*ren == nullptr) {
        *ren = SDL_CreateRenderer(*win, -1, SDL_RENDERER_ACCELERATED);
    }
    if (*ren == nullptr) {
        logStep("V3 RENDERER_FAIL");
        return false;
    }
    logStep("V4 VIDEO_OK");
    return true;
}

} // namespace

int main(int argc, char **argv) {
    logStep("G1 start");

    SDL_Window *win = nullptr;
    SDL_Renderer *ren = nullptr;
    if (!initVideo(&win, &ren)) {
        return 1;
    }

    // 固件 20.x 必须显式声明支持的手柄类型
    hidInitialize();
    hidSetSupportedNpadStyleSet(0x1FF);
    PadState pad;
    padInitializeDefault(&pad);

    if (!assetsInit()) {
        logStep("G2 ASSETS_FAIL");
        return 1;
    }

    TTF_Font *font = loadFont("romfs:/font/NotoSansSC.otf", kFontSize);
    if (font == nullptr) {
        logStep("G3 FONT_FAIL");
        return 1;
    }

    VNEngine vn(ren, font);
    if (!vn.load("romfs:/script/story.json")) {
        logStep("G4 SCRIPT_FAIL");
        return 1;
    }
    logStep("G5 RUNNING");

    Uint32 last = SDL_GetTicks();
    while (appletMainLoop()) {
        padUpdate(&pad);

        Uint32 now = SDL_GetTicks();
        float dt = (now - last) / 1000.0f;
        last = now;
        if (dt > 0.1f) dt = 0.1f;

        vn.update(&pad, dt);

        // + 键随时退出，结局画面按 A 结束
        u64 down = padGetButtonsDown(&pad);
        if (down & HidNpadButton_Plus) {
            break;
        }
        if (vn.isFinished() && (down & HidNpadButton_A)) {
            break;
        }

        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        vn.render();
        SDL_RenderPresent(ren);
    }

    TTF_CloseFont(font);
    assetsShutdown();
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
