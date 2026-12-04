// game_pack.h —— 平台无关的游戏包契约：manifest + 资源提供者驱动
#pragma once
#include "core/graph.h"
#include "manifest/manifest.h"
#include "platform/iresource_provider.h"

#include <string>

struct GamePack {
    std::string root;
    Manifest manifest;
};

// 从 root/manifest.json 加载游戏包；失败时 error 写入原因，out 保持不变
bool LoadGamePack(const std::string &root, const IResourceProvider &provider,
                  GamePack &out, std::string &error);

// 按 manifest.entry 从包内加载剧本图；失败时 error 写入原因，out 保持不变
// content 交给 LoadGraph 原样透传，本层不解析也不改写
bool LoadGraphFromPack(const GamePack &pack, const IResourceProvider &provider,
                       Graph &out, std::string &error);
