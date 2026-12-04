// shellview.h —— Shell 的 SDL 适配器：只画纯色背景与文字，不读取游戏包美术
#pragma once
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>

#include <string>

#include "shell/shell.h"

// 字体可以为空：此时 render 只清成纯色（启动/字体全空时不能把空路径喂给 TTF）
class ShellViewRenderer {
public:
    // ren / font 为平台后端返回的不透明句柄，nullptr 字体仍按只清屏处理
    ShellViewRenderer(void *ren, void *font);
    void render(const shell::ShellView &view);

private:
    SDL_Renderer *mRen;
    TTF_Font *mFont;
};

// Fatal 屏也归平台适配层：main 只传后端返回的不透明句柄与文案。
// font 为 nullptr 时只清成纯色；只绘制，present 由调用方经后端完成。
void renderFatalScreen(void *ren, void *font, const std::string &message);
