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

} // namespace

VnView::VnView(SDL_Renderer *ren, TTF_Font *font)
    : mRen(ren),
      mFont(font),
      mStage(presentation::StageLayout(kTextW, kBodyLines, kChoiceBodyLines),
             measureText, font, playSe, nullptr) {
}

bool VnView::load(const Graph &graph) {
    printf("VNView: nodes=%zu edges=%zu entry=%s\n", graph.nodes.size(),
           graph.edges.size(), graph.entry_node_id.c_str());
    const bool ok = mStage.load(graph);
    if (!ok) {
        printf("VNView: %s\n", mStage.error().c_str());
    }
    return ok;
}

void VnView::update(const PadState *pad, float dt) {
    mStage.advanceTime(static_cast<int>(dt * 1000.0f));
    const u64 down = padGetButtonsDown(pad);

    // 终态只接受 A → Dismiss
    if (mStage.kind() == StepResult::Kind::Error ||
        mStage.kind() == StepResult::Kind::Ended) {
        if (down & HidNpadButton_A) {
            mStage.handle(presentation::StageInput::Dismiss);
        }
        return;
    }

    // B 直接跳到本节点末页：节点动辄上千行，一页页翻不现实
    if (down & HidNpadButton_B) {
        mStage.handle(presentation::StageInput::SkipToEnd);
        return;
    }

    if (mStage.kind() == StepResult::Kind::NeedChoice) {
        if (down & HidNpadButton_Up) {
            mStage.handle(presentation::StageInput::ChoiceUp);
        }
        if (down & HidNpadButton_Down) {
            mStage.handle(presentation::StageInput::ChoiceDown);
        }
        if (down & HidNpadButton_A) {
            mStage.handle(presentation::StageInput::Advance);
        }
        return;
    }

    // NeedAdvance：翻页，末页再按 A 才真正推进核心
    if (down & HidNpadButton_A) {
        mStage.handle(presentation::StageInput::Advance);
    }
}

void VnView::render() {
    SDL_SetRenderDrawColor(mRen, 14, 16, 26, 255);
    SDL_RenderClear(mRen);

    if (mStage.kind() == StepResult::Kind::Error) {
        renderError();
        return;
    }
    renderBody();
    renderHud();
    if (mStage.kind() == StepResult::Kind::Ended) {
        renderEnding();
        return;
    }
    renderChoices();
}

void VnView::renderBody() {
    // Stage 的页大小由节点种类决定，与注入的 StageLayout 同源
    const int page_size = (mStage.kind() == StepResult::Kind::NeedChoice)
                              ? kChoiceBodyLines
                              : kBodyLines;
    const size_t start = mStage.page() * static_cast<size_t>(page_size);
    const SDL_Color body = {234, 238, 248, 255};
    const std::vector<std::string> &lines = mStage.displayLines();
    int y = kBodyTop;
    for (int i = 0; i < page_size; ++i) {
        const size_t index = start + static_cast<size_t>(i);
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
