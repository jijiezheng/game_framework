// assets.h —— 资源加载封装：romfs 纹理 / 字体 / 音效
#pragma once
#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>
#include <SDL2/SDL_mixer.h>

// 挂载 romfs 并初始化 ttf / mixer 子系统，失败返回 false
bool assetsInit();

// 释放子系统并卸载 romfs
void assetsShutdown();

// 写一行日志到 sdmc:/game_dev.log，用于定位启动阶段崩溃
void logStep(const char *msg);

// 从 romfs 加载纹理，路径形如 "romfs:/gfx/sprite.png"
SDL_Texture *loadTexture(SDL_Renderer *ren, const char *path);

// 从 romfs 加载字体
TTF_Font *loadFont(const char *path, int ptSize);

// 从 romfs 加载音效（wav）
Mix_Chunk *loadSound(const char *path);

// 播放一次音效，允许多个叠加
void playSound(Mix_Chunk *snd);

// 在 (x, y) 绘制一行文字
void drawText(SDL_Renderer *ren, TTF_Font *font, const char *text,
              int x, int y, SDL_Color color);
