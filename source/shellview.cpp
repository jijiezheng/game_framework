// shellview.cpp —— 用 drawText / wrapText 画 ShellView 快照
#include "shellview.h"

#include "assets.h"
#include "textutil.h"

#include <cstddef>
#include <string>
#include <vector>

namespace {

const int kScreenH = 720;
const int kTextX = 90;
const int kTextW = 1100;
const int kLineH = 46;
const int kTitleY = 64;
const int kListY = 160;

void drawLine(SDL_Renderer *ren, TTF_Font *font, const std::string &text,
              int x, int y, SDL_Color color) {
    drawText(ren, font, text.c_str(), x, y, color);
}

void drawLines(SDL_Renderer *ren, TTF_Font *font,
               const std::vector<std::string> &lines, int y, int line_h,
               SDL_Color color) {
    for (size_t i = 0; i < lines.size(); ++i) {
        drawLine(ren, font, lines[i], kTextX, y + static_cast<int>(i) * line_h, color);
    }
}

// 提示/错误按像素宽度折行，从底部往上排，避免长串超出屏幕
void drawFooter(SDL_Renderer *ren, TTF_Font *font, const std::string &text,
                SDL_Color color) {
    if (text.empty()) {
        return;
    }
    const std::vector<std::string> lines = wrapText(font, text, kTextW);
    int y = kScreenH - 60 - static_cast<int>(lines.size()) * 34;
    if (y < kListY) {
        y = kListY;
    }
    for (size_t i = 0; i < lines.size(); ++i) {
        drawLine(ren, font, lines[i], kTextX, y + static_cast<int>(i) * 34, color);
    }
}

} // namespace

ShellViewRenderer::ShellViewRenderer(void *ren, void *font,
                                     const std::string &bg_path)
    : mRen(static_cast<SDL_Renderer *>(ren)),
      mFont(static_cast<TTF_Font *>(font)),
      mBg(nullptr) {
    // 背景可选：路径为空时保持纯色；加载失败也只退回纯色，不阻断标题
    if (!bg_path.empty() && mRen != nullptr) {
        mBg = loadTexture(mRen, bg_path.c_str());
    }
}

ShellViewRenderer::~ShellViewRenderer() {
    if (mBg != nullptr) {
        SDL_DestroyTexture(mBg);
        mBg = nullptr;
    }
}

void renderFatalScreen(void *ren, void *font, const std::string &message) {
    SDL_Renderer *renderer = static_cast<SDL_Renderer *>(ren);
    TTF_Font *ttf_font = static_cast<TTF_Font *>(font);

    SDL_SetRenderDrawColor(renderer, 20, 10, 10, 255);
    SDL_RenderClear(renderer);
    // 无字体时只画纯色；wrapText / drawText 都需要有效 TTF_Font
    if (ttf_font == nullptr) {
        return;
    }

    const std::vector<std::string> lines = wrapText(ttf_font, message, 1140);
    int y = 200;
    for (size_t i = 0; i < lines.size(); ++i) {
        drawText(renderer, ttf_font, lines[i].c_str(), 70, y,
                 SDL_Color{255, 140, 140, 255});
        y += 44;
    }
    drawText(renderer, ttf_font, "按 + 退出", 70, y + 44,
             SDL_Color{180, 180, 200, 255});
}

void ShellViewRenderer::render(const shell::ShellView &view) {
    SDL_SetRenderDrawColor(mRen, 18, 22, 34, 255);
    SDL_RenderClear(mRen);

    // 有标题背景先铺满；文字仍叠在其上。背景纹理可选，缺失时保持纯色。
    if (mBg != nullptr) {
        SDL_RenderCopyEx(mRen, mBg, nullptr, nullptr, 0, nullptr, SDL_FLIP_NONE);
    }

    // 无字体时只画背景/纯色，不调用 wrapText / drawText（它们依赖有效 TTF_Font）
    if (mFont == nullptr) {
        SDL_RenderPresent(mRen);
        return;
    }

    const SDL_Color kTitleColor = {235, 235, 245, 255};
    const SDL_Color kItemColor = {205, 210, 225, 255};
    const SDL_Color kCursorColor = {255, 215, 120, 255};
    const SDL_Color kErrorColor = {255, 150, 150, 255};
    const SDL_Color kHintColor = {160, 200, 180, 255};

    if (!view.pack_title.empty()) {
        drawLine(mRen, mFont, view.pack_title, kTextX, kTitleY, kTitleColor);
    }

    if (view.mode == shell::ShellMode::Gallery) {
        drawLines(mRen, mFont, view.gallery_lines, kListY, 38, kItemColor);
    } else if (view.mode == shell::ShellMode::Credits) {
        drawLines(mRen, mFont, view.credit_lines, kListY, 46, kItemColor);
    } else {
        for (size_t i = 0; i < view.items.size(); ++i) {
            const std::string line = (i == view.cursor ? "> " : "  ") + view.items[i];
            drawLine(mRen, mFont, line, kTextX,
                     kListY + static_cast<int>(i) * kLineH,
                     i == view.cursor ? kCursorColor : kItemColor);
        }
    }

    if (!view.error.empty()) {
        drawFooter(mRen, mFont, view.error, kErrorColor);
    } else if (!view.hint.empty()) {
        drawFooter(mRen, mFont, view.hint, kHintColor);
    }

    SDL_RenderPresent(mRen);
}
