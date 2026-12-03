// textutil.h —— UTF-8 文本测量与换行工具
#pragma once
#include <SDL2/SDL_ttf.h>
#include <string>
#include <vector>

// 统计 UTF-8 字符串的字符数（不是字节数）
int utf8Length(const std::string &s);

// 截取前 maxChars 个字符，用于逐字显示
std::string utf8Prefix(const std::string &s, int maxChars);

// 按像素宽度把文本切成多行，保留原有 \n
std::vector<std::string> wrapText(TTF_Font *font, const std::string &text, int maxWidth);
