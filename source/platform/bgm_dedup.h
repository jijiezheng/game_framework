// bgm_dedup.h —— BGM 去重判定（header-only 纯逻辑，不依赖任何平台头）
#pragma once
#include <string>

// play 为真、音乐确实还在播放、请求路径非空且与当前播放路径相同 → 跳过重复播放；
// 停止请求（play=false）、空路径（清场）与非循环 BGM 自然结束后（music_playing=false）永远不去重。
inline bool ShouldPlayBgm(const std::string &requested,
                          const std::string &active,
                          bool play,
                          bool music_playing) {
    return !(play && music_playing && !requested.empty() && requested == active);
}

// 保留原 3 参数签名：既有调用方按“音乐仍在播放”处理，行为不变。
inline bool ShouldPlayBgm(const std::string &requested,
                          const std::string &active,
                          bool play) {
    return ShouldPlayBgm(requested, active, play, true);
}
