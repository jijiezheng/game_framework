// shellview.h —— Shell 的 SDL 适配器：可画游戏包标题背景图与文字
#pragma once
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>

#include <string>

#include "shell/shell.h"

// 字体可以为空：此时 render 只画背景（或纯色），不调用依赖字体的绘制。
// 标题背景可选：bg_path 非空且能加载时绘制，否则保持纯色（向后兼容）。
// 纹理由本类加载并持有，析构时释放；renderer 须比本类晚销毁。
class ShellViewRenderer {
public:
    // ren / font 为平台后端返回的不透明句柄；bg_path 为空或加载失败时按纯色处理
    ShellViewRenderer(void *ren, void *font, const std::string &bg_path = std::string());
    ~ShellViewRenderer();
    void render(const shell::ShellView &view);

private:
    SDL_Renderer *mRen;
    TTF_Font *mFont;
    SDL_Texture *mBg;
};

// Fatal 屏也归平台适配层：main 只传后端返回的不透明句柄与文案。
// font 为 nullptr 时用内置 5x7 点阵画 ASCII 诊断，不再只清成纯色；
// 只绘制，present 由调用方经后端完成。
void renderFatalScreen(void *ren, void *font, const std::string &message);
