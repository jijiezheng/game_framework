// vnview.cpp —— v3.1 表现层适配器实现：黑底白字的最小可玩版本
//
// 本文件只保留 Switch / SDL 相关部分：注入测宽与音效回调、把手柄输入映射为
// StageInput、按 Stage 的 const 视图绘制。剧情推进、分页、选项与 cue 状态
// 全部由平台无关的 presentation::Stage 承载。
#include "vnview.h"

// drawText / wrapText 仍由绘制代码使用：brief 要求删这两个 include 的前提
// （assets.h 未实际使用、错误画面不再折行）与现状不符，故保留（控制器裁定）。
#include "assets.h"
#include "textutil.h"

#include <algorithm>
#include <cstdio>

namespace {

constexpr int kScreenW = 1280;
constexpr int kScreenH = 720;

// 正文排版：顶部留给状态栏，底部留出边距
constexpr int kTextX = 70;
constexpr int kTextW = 1140;
constexpr int kBodyTop = 96;
constexpr int kLineH = 40;

// 普通节点一屏行数：(720 - 96 - 60) / 40 = 14
constexpr int kBodyLines = 14;
// 选项模式要给底部选项面板让位，压到 5 行
constexpr int kChoiceBodyLines = 5;

// 选项面板
constexpr int kChoiceRowH = 44;
constexpr int kChoicePadY = 16;
constexpr int kChoiceBottom = 24;

// 状态栏
constexpr int kHudY = 26;

// 测宽回调：与原 wrapText 一致，用 TTF_SizeUTF8 量候选整行的像素宽
int measureText(const std::string &text, void *context) {
    TTF_Font *font = static_cast<TTF_Font *>(context);
    int w = 0;
    int h = 0;
    TTF_SizeUTF8(font, text.c_str(), &w, &h);
    return w;
}

// 音效播放回调：当前 romfs 没有 SE 资源，先记录日志；
// 转换器输出 audio.seList 并补齐资源后，这里改成 Mix_Chunk 查表播放即可。
void playSe(const std::string &asset_id, double volume, void *) {
    printf("VNView: SE %s vol=%.2f\n", asset_id.c_str(), volume);
}

// BGM 播放回调：当前只记日志，不接 Mix_PlayMusic（假回调边界）
void playBgm(const std::string &asset_id, bool play, int fade_ms, bool loop, void *) {
    printf("VNView: BGM %s %s (fade=%dms loop=%d)\n",
           play ? "play" : "stop", asset_id.c_str(), fade_ms, loop ? 1 : 0);
}

} // namespace

VnView::VnView(void *ren, void *font,
               ResolveAssetPathFn resolve_asset, void *resolve_context,
               presentation::PlaySeFn play_se, void *se_context,
               presentation::PlayBgmFn play_bgm, void *bgm_context,
               const presentation::ReadingSettings &reading_settings)
    : mRen(static_cast<SDL_Renderer *>(ren)),
      mFont(static_cast<TTF_Font *>(font)),
      mPace(reading_settings),
      mStage(presentation::StageLayout(kTextW, kBodyLines, kChoiceBodyLines),
             measureText, static_cast<TTF_Font *>(font),
             play_se, se_context, play_bgm, bgm_context),
      mResolveAsset(resolve_asset),
      mResolveContext(resolve_context) {
}

VnView::VnView(SDL_Renderer *ren, TTF_Font *font,
               ResolveAssetPathFn resolve_asset, void *resolve_context)
    : VnView(ren, font, resolve_asset, resolve_context,
             playSe, nullptr, playBgm, nullptr,
             presentation::ReadingSettings()) {
}

VnView::~VnView() {
    // 只释放本类缓存的纹理；font / renderer 仍由 main 管理
    for (std::map<std::string, SDL_Texture *>::iterator it = mTextures.begin();
         it != mTextures.end(); ++it) {
        SDL_DestroyTexture(it->second);
    }
    mTextures.clear();
}

bool VnView::load(const Graph &graph) {
    const bool ok = mStage.load(graph);
    if (!ok) {
        printf("VNView: %s\n", mStage.error().c_str());
        return ok;
    }
    printf("VNView: nodes=%zu edges=%zu entry=%s\n", graph.nodes.size(),
           graph.edges.size(), graph.entry_node_id.c_str());
    return ok;
}

void VnView::update(platform::InputMask down, float dt) {
    if (mStage.finished()) {
        return;
    }
    mPace.observeInput(down != platform::kInputNone);
    // dt 为秒；负数按 0 处理，避免把时间倒流喂给 cue 调度
    const int ms = std::max(0, static_cast<int>(dt * 1000.0f));
    mStage.advanceTime(mPace.scaledDeltaMs(ms));

    const bool confirm = (down & platform::kInputConfirm) != 0;
    const bool cancel = (down & platform::kInputCancel) != 0;
    const bool up = (down & platform::kInputUp) != 0;
    const bool move_down = (down & platform::kInputDown) != 0;

    // 终态只接受确认 → Dismiss
    if (mStage.kind() == StepResult::Kind::Error ||
        mStage.kind() == StepResult::Kind::Ended) {
        if (confirm) {
            mStage.handle(presentation::StageInput::Dismiss);
        }
        return;
    }

    // 取消直接跳到本节点末页：节点动辄上千行，一页页翻不现实
    if (cancel) {
        mStage.handle(presentation::StageInput::SkipToEnd);
        return;
    }

    if (mStage.kind() == StepResult::Kind::NeedChoice) {
        if (up) {
            mStage.handle(presentation::StageInput::ChoiceUp);
        }
        if (move_down) {
            mStage.handle(presentation::StageInput::ChoiceDown);
        }
        if (confirm) {
            mStage.handle(presentation::StageInput::Advance);
        }
        return;
    }

    // NeedAdvance：确认翻页；自动翻页只用原始 ms 计时，且仅本分支生效
    if (mStage.kind() == StepResult::Kind::NeedAdvance) {
        const bool auto_advance = mPace.shouldAutoAdvance(ms);
        if (confirm || auto_advance) {
            mStage.handle(presentation::StageInput::Advance);
        }
    }
}

void VnView::render() {
    SDL_SetRenderDrawColor(mRen, 14, 16, 26, 255);
    SDL_RenderClear(mRen);

    if (mStage.kind() == StepResult::Kind::Error) {
        renderError();
        return;
    }
    renderBackground();
    renderBody();
    renderHud();
    if (mStage.kind() == StepResult::Kind::Ended) {
        renderEnding();
        return;
    }
    renderChoices();
}

void VnView::renderBackground() {
    const std::string &asset_id = mStage.presentation().background_asset_id;
    if (asset_id.empty()) {
        return;
    }
    // 负缓存：失败过的 assetId 只尝试一次，后续帧静默跳过绘制（不崩溃、不阻断正文）
    if (mFailedAssets.find(asset_id) != mFailedAssets.end()) {
        return;
    }

    std::map<std::string, SDL_Texture *>::iterator it = mTextures.find(asset_id);
    if (it == mTextures.end()) {
        if (mResolveAsset == nullptr) {
            mFailedAssets.insert(asset_id);
            printf("VNView: background resolver missing asset=%s\n", asset_id.c_str());
            return;
        }
        const std::string path = mResolveAsset(asset_id, mResolveContext);
        if (path.empty()) {
            mFailedAssets.insert(asset_id);
            printf("VNView: background asset not found: %s\n", asset_id.c_str());
            return;
        }
        SDL_Texture *tex = loadTexture(mRen, path.c_str());
        if (tex == nullptr) {
            mFailedAssets.insert(asset_id);
            printf("VNView: background load failed: %s\n", path.c_str());
            return;
        }
        it = mTextures.insert(std::make_pair(asset_id, tex)).first;
    }
    // 静态背景铺满屏幕；缩放/过渡不属于 M3
    SDL_RenderCopyEx(mRen, it->second, nullptr, nullptr, 0, nullptr, SDL_FLIP_NONE);
}

void VnView::renderBody() {
    // 页大小以 Stage 状态为准，绘制起点不复制 Stage 的分页规则
    const size_t page_size = mStage.pageSize();
    const size_t start = mStage.page() * page_size;
    const SDL_Color body = {234, 238, 248, 255};
    const std::vector<std::string> &lines = mStage.displayLines();
    int y = kBodyTop;
    for (size_t i = 0; i < page_size; ++i) {
        const size_t index = start + i;
        if (index >= lines.size()) {
            break;
        }
        drawText(mRen, mFont, lines[index].c_str(), kTextX, y, body);
        y += kLineH;
    }
}

void VnView::renderChoices() {
    const std::vector<ChoiceView> &choices = mStage.choices();
    if (mStage.kind() != StepResult::Kind::NeedChoice || choices.empty()) {
        return;
    }
    const int n = static_cast<int>(choices.size());
    const int panel_h = n * kChoiceRowH + kChoicePadY * 2;
    const int panel_y = kScreenH - kChoiceBottom - panel_h;

    SDL_SetRenderDrawBlendMode(mRen, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(mRen, 10, 12, 24, 205);
    SDL_Rect box = {kTextX - 20, panel_y, kTextW + 40, panel_h};
    SDL_RenderFillRect(mRen, &box);
    SDL_SetRenderDrawColor(mRen, 110, 150, 210, 210);
    SDL_RenderDrawRect(mRen, &box);

    int y = panel_y + kChoicePadY;
    for (int i = 0; i < n; ++i) {
        const ChoiceView &view = choices[i];
        const bool selected = (i == mStage.choiceIndex());

        SDL_Color color;
        if (!view.selectable) {
            // 锁定项：暗灰，并附上 locked_hint
            color = SDL_Color{120, 126, 140, 255};
        } else if (selected) {
            color = SDL_Color{255, 225, 120, 255};
        } else {
            color = SDL_Color{196, 206, 230, 255};
        }

        std::string label = selected ? "\xE2\x96\xB6 " : "   ";
        label += view.label;
        if (!view.selectable && !view.locked_hint.empty()) {
            label += "  （" + view.locked_hint + "）";
        }
        drawText(mRen, mFont, label.c_str(), kTextX, y, color);
        y += kChoiceRowH;
    }
}

void VnView::renderHud() {
    const SDL_Color dim = {120, 132, 160, 255};

    // 左：节点 id 与页码。页数巨大本身就是节点粒度问题的可见证据
    char left[256];
    snprintf(left, sizeof(left), "%s  %zu/%zu", mStage.nodeId().c_str(),
             mStage.page() + 1, mStage.pageCount());
    drawText(mRen, mFont, left, kTextX, kHudY, dim);

    // 右：按键提示
    const char *hint = "A:翻页  B:末页";
    if (mStage.kind() == StepResult::Kind::NeedChoice) {
        hint = "上下:选择  A:确认  B:末页";
    } else if (mStage.kind() == StepResult::Kind::Ended) {
        hint = "A:结束";
    }
    int w = 0;
    int h = 0;
    TTF_SizeUTF8(mFont, hint, &w, &h);
    drawText(mRen, mFont, hint, kTextX + kTextW - w, kHudY, dim);
}

void VnView::renderEnding() {
    SDL_SetRenderDrawBlendMode(mRen, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(mRen, 0, 0, 0, 180);
    SDL_RenderFillRect(mRen, nullptr);

    const std::string text = "结局: " + mStage.endingId();
    int w = 0;
    int h = 0;
    TTF_SizeUTF8(mFont, text.c_str(), &w, &h);
    drawText(mRen, mFont, text.c_str(), (kScreenW - w) / 2, kScreenH / 2 - h,
             SDL_Color{255, 240, 190, 255});
}

void VnView::renderError() {
    const std::string &stage_error = mStage.error();
    const std::string text = stage_error.empty() ? std::string("核心返回错误") : stage_error;
    const std::vector<std::string> lines = wrapText(mFont, text, kTextW);
    int y = kScreenH / 2 - static_cast<int>(lines.size()) * kLineH / 2;
    for (size_t i = 0; i < lines.size(); ++i) {
        drawText(mRen, mFont, lines[i].c_str(), kTextX, y, SDL_Color{255, 140, 140, 255});
        y += kLineH;
    }
    drawText(mRen, mFont, "按 A 退出", kTextX, y + kLineH, SDL_Color{170, 180, 205, 255});
}
