// vnview.h —— v3.1 表现层：把 Stage 的状态渲染成可玩的画面
//
// 分层约定：本文件属于表现层，可以依赖 SDL2 / libnx，也可以依赖 source/core/；
// 反过来核心绝不依赖这里。核心只输出 content_raw（不透明字符串）与选项列表，
// 所以"怎么把 content 画出来"完全由这里决定，加字段不需要动核心。
//
// M2 起本类只保留平台相关部分：按键映射、平台回调注入与 SDL 绘制；
// 剧情推进 / 分页 / 选项 / cue 状态全部由平台无关的 presentation::Stage 承载。
#pragma once
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <switch.h>

#include <map>
#include <set>
#include <string>

#include "core/graph.h"
#include "presentation/stage.h"

// 把 assetId 解析成可直接喂给 loadTexture 的完整路径；未找到时返回空串
typedef std::string (*ResolveAssetPathFn)(const std::string &asset_id, void *context);

class VnView {
public:
    VnView(SDL_Renderer *ren, TTF_Font *font,
           ResolveAssetPathFn resolve_asset, void *resolve_context);
    ~VnView();

    // 加载 v3.1 剧本图并推进到第一个挂起点；失败返回 false
    // Graph 必须活得比 VnView 久（Stage 持有指向它的裸指针）
    bool load(const Graph &graph);

    // 处理输入与推进状态
    void update(const PadState *pad, float dt);

    // 绘制当前帧
    void render();

    // 玩家按 A 结束（仅 Ended / Error 态有效）
    bool isFinished() const { return mStage.finished(); }

    // 最近一次错误描述，供 main 打印
    const std::string &lastError() const { return mStage.error(); }

    // 供 main 在回溯后驱动 Stage 静默接管会话（attach + onAfterRestore）
    presentation::Stage &stage() { return mStage; }

private:
    SDL_Renderer *mRen;
    TTF_Font *mFont;
    presentation::Stage mStage;
    ResolveAssetPathFn mResolveAsset;
    void *mResolveContext;
    std::map<std::string, SDL_Texture *> mTextures;
    // 解析/加载失败过的 assetId：负缓存，避免每帧重复日志与文件 I/O
    std::set<std::string> mFailedAssets;

    void renderBackground();
    void renderBody();
    void renderChoices();
    void renderHud();
    void renderEnding();
    void renderError();
};
