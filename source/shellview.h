// shellview.h —— Shell 的 SDL 适配器：只画纯色背景与文字，不读取游戏包美术
#pragma once
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>

#include "shell/shell.h"

// 字体可以为空：此时 render 只清成纯色（启动/字体全空时不能把空路径喂给 TTF）
class ShellViewRenderer {
public:
    ShellViewRenderer(SDL_Renderer *ren, TTF_Font *font);
    void render(const shell::ShellView &view);

private:
    SDL_Renderer *mRen;
    TTF_Font *mFont;
};
