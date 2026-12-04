// bgm_dedup.h —— BGM 去重判定（header-only 纯逻辑，不依赖任何平台头）
#pragma once
#include <string>

// play 为真、请求路径非空且与当前播放路径相同 → 跳过重复播放；
// 停止请求（play=false）与空路径（清场）永远不去重。
inline bool ShouldPlayBgm(const std::string &requested,
                          const std::string &active,
                          bool play) {
    return !(play && !requested.empty() && requested == active);
}
