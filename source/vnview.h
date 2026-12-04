// vnview.h —— v3.1 表现层：把核心的 StepResult 渲染成可玩的画面
//
// 分层约定：本文件属于表现层，可以依赖 SDL2 / libnx，也可以依赖 source/core/；
// 反过来核心绝不依赖这里。核心只输出 content_raw（不透明字符串）与选项列表，
// 所以"怎么把 content 画出来"完全由这里决定，加字段不需要动核心。
#pragma once
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <switch.h>

#include <string>
#include <vector>

#include "core/graph.h"
#include "core/machine.h"
#include "presentation/content.h"
#include "presentation/cue.h"

class VnView {
public:
    VnView(SDL_Renderer *ren, TTF_Font *font);

    // 加载 v3.1 剧本图并推进到第一个挂起点；失败返回 false
    bool load(const std::string &path);

    // 处理输入与推进状态
    void update(const PadState *pad, float dt);

    // 绘制当前帧
    void render();

    // 玩家按 A 结束（仅 Ended / Error 态有效）
    bool isFinished() const { return mFinished; }

    // 最近一次错误描述，供 main 打印
    const std::string &lastError() const { return mError; }

private:
    SDL_Renderer *mRen;
    TTF_Font *mFont;

    Graph mGraph;      // 必须常驻：Session 持有指向它的裸指针
    Session mSession;
    StepResult mStep;

    // 表现层解析结果：content 必须是 v3.1 契约形状，解析器不做旧结构回退
    presentation::ContentView mContent;
    presentation::TypewriterCueDispatcher mCues;

    std::vector<std::string> mDisplay;  // 当前节点已换行后的显示行
    size_t mPage;
    size_t mPageSize;
    int mChoiceIndex;
    bool mFinished;
    std::string mError;
    std::string mNodeId;

    // 接管一次核心返回；Error 时记录 mError 并返回 false
    bool applyStep(StepResult step);

    // 把契约字段 dialogue.text 按换行/屏宽拆行，结果写入 mDisplay
    void buildDisplay();

    // 当前节点的总页数，至少为 1
    size_t pageCount() const;

    // 是否是本节点最后一页
    bool onLastPage() const;

    // 提交当前选中的选项；锁定项不提交
    void submitChoice();

    void renderBody();
    void renderChoices();
    void renderHud();
    void renderEnding();
    void renderError();
};
