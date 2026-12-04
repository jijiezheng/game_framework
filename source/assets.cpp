// assets.cpp —— 纯 SDL 资源工具实现；平台初始化 / 日志全部收归平台后端
#include "assets.h"
#include <cstdio>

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
    Mix_Chunk *chunk = Mix_LoadWAV(path);
    if (chunk == nullptr) {
        printf("加载音效失败 %s: %s\n", path, Mix_GetError());
    }
    return chunk;
}

void playSound(Mix_Chunk *snd) {
    if (snd != nullptr) {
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
