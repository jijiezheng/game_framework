// shellview.cpp —— 用 drawText / wrapText 画 ShellView 快照
#include "shellview.h"

#include "assets.h"
#include "shell/fatal_display.h"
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

// 定义放在 renderFatalScreen 之后；无 TTF 时用点阵字形画 ASCII 诊断
void drawAsciiText(SDL_Renderer *ren, const std::string &text, int x, int y,
                   int scale, SDL_Color color);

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

    // 无 TTF 时不能再只画纯色：用内置 5x7 点阵把诊断信息画出来。
    // 这只用于 Fatal 屏；游戏文本仍要求有效 TTF，包选择逻辑不变。
    if (ttf_font == nullptr) {
        const std::vector<std::string> lines = shell::WrapFatalDisplayText(
            shell::ToFatalDisplayText(message), 48);
        int y = 140;
        for (size_t i = 0; i < lines.size() && i < 12; ++i) {
            drawAsciiText(renderer, lines[i], 70, y, 4,
                          SDL_Color{255, 160, 160, 255});
            y += 40;
        }
        drawAsciiText(renderer, "PRESS PLUS TO EXIT", 70, y + 20, 3,
                      SDL_Color{180, 180, 200, 255});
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

namespace {

// 逐点画 5x7 字形；字符步进 6*scale，像素块边长 scale。
void drawAsciiText(SDL_Renderer *ren, const std::string &text, int x, int y,
                   int scale, SDL_Color color) {
    if (ren == nullptr || scale < 1) {
        return;
    }
    SDL_SetRenderDrawColor(ren, color.r, color.g, color.b, color.a);
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(text[i]);
        const unsigned char *glyph = shell::FatalGlyph(ch);
        if (glyph == nullptr) {
            continue;
        }
        const int char_x = x + static_cast<int>(i) * 6 * scale;
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if ((glyph[row] & (1u << (4 - col))) == 0) {
                    continue;
                }
                SDL_Rect pixel = {char_x + col * scale, y + row * scale,
                                  scale, scale};
                SDL_RenderFillRect(ren, &pixel);
            }
        }
    }
}

} // namespace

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

    // 平台化收缩：通用页只画平台菜单项（新游戏 / 设置 / 退出、包列表、设置项）。
    // 游戏内读取 / 鉴赏 / 制作人员页由包自绘，Shell 不再持有这些模式。
    for (size_t i = 0; i < view.items.size(); ++i) {
        const std::string line = (i == view.cursor ? "> " : "  ") + view.items[i];
        drawLine(mRen, mFont, line, kTextX,
                 kListY + static_cast<int>(i) * kLineH,
                 i == view.cursor ? kCursorColor : kItemColor);
    }

    if (!view.error.empty()) {
        drawFooter(mRen, mFont, view.error, kErrorColor);
    } else if (!view.hint.empty()) {
        drawFooter(mRen, mFont, view.hint, kHintColor);
    }

    SDL_RenderPresent(mRen);
}
