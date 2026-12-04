// vnview.cpp —— v3.1 表现层实现：黑底白字的最小可玩版本
//
// 只消费 v3.1 契约字段，不认识任何旧结构；剧本由迁移器生成为契约形状。
// 当前剧本没有 scene / audio / media 指令，因此只渲染 dialogue.text 与选项。
#include "vnview.h"

#include "assets.h"
#include "textutil.h"

#include <cstdio>
#include <utility>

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

const char *StatusName(Status status) {
    switch (status) {
        case Status::Ok: return "Ok";
        case Status::InvalidStateRef: return "InvalidStateRef";
        case Status::UnsupportedEffect: return "UnsupportedEffect";
        case Status::TypeMismatch: return "TypeMismatch";
        case Status::InvalidGraph: return "InvalidGraph";
        case Status::UnknownGuardKind: return "UnknownGuardKind";
        case Status::NodeNotFound: return "NodeNotFound";
        case Status::RewindTargetNotFound: return "RewindTargetNotFound";
        case Status::InvalidSessionState: return "InvalidSessionState";
    }
    return "Unknown";
}

// 音效播放回调：当前 romfs 没有 SE 资源，先记录日志；
// 转换器输出 audio.seList 并补齐资源后，这里改成 Mix_Chunk 查表播放即可。
void playSe(const std::string &asset_id, double volume, void *) {
    printf("VNView: SE %s vol=%.2f\n", asset_id.c_str(), volume);
}

// 读整个文件；失败返回空串
std::string ReadFile(const std::string &path) {
    FILE *fp = fopen(path.c_str(), "rb");
    if (fp == nullptr) {
        return std::string();
    }
    std::string text;
    char buf[8192];
    size_t n = 0;
    while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) {
        text.append(buf, n);
    }
    fclose(fp);
    return text;
}

} // namespace

VnView::VnView(SDL_Renderer *ren, TTF_Font *font)
    : mRen(ren),
      mFont(font),
      mPage(0),
      mPageSize(kBodyLines),
      mChoiceIndex(0),
      mFinished(false) {
}

bool VnView::load(const std::string &path) {
    const std::string text = ReadFile(path);
    if (text.empty()) {
        mError = "无法读取剧本: " + path;
        return false;
    }

    const Status status = LoadGraph(text, mGraph);
    if (status != Status::Ok) {
        mError = std::string("剧本加载失败: ") + StatusName(status);
        return false;
    }
    printf("VNView: nodes=%zu edges=%zu entry=%s\n", mGraph.nodes.size(),
           mGraph.edges.size(), mGraph.entry_node_id.c_str());

    // Session 只持有裸指针与状态，初始化后即可反复推进
    mSession.graph = &mGraph;
    mSession.diag = nullptr;
    mSession.state = State();
    mSession.silent_steps = 0;
    mSession.max_silent_steps = 64;
    mSession.suspend_kind = SuspendKind::None;

    return applyStep(StepUntilSuspendOrEnd(mSession));
}

bool VnView::applyStep(StepResult step) {
    mStep = std::move(step);

    if (mStep.kind == StepResult::Kind::Error) {
        mError = std::string("核心返回错误: ") + StatusName(mStep.status) +
                 " node=" + mStep.node_id;
        printf("VNView: %s\n", mError.c_str());
        return false;
    }

    // 核心不解析 content；这里才把演出指令取出来并装载本节点的音效 cue
    mContent = presentation::parseContent(mStep.content_raw);
    mCues.configure(mContent.audio.se_list, playSe, nullptr);
    mCues.onEnter();

    mNodeId = mStep.node_id;
    mPage = 0;
    mChoiceIndex = 0;
    // 选项模式下正文只占上半屏，页大小必须在换行前定好
    mPageSize = (mStep.kind == StepResult::Kind::NeedChoice) ? kChoiceBodyLines : kBodyLines;
    buildDisplay();
    return true;
}

void VnView::buildDisplay() {
    mDisplay.clear();
    // 只消费契约字段 dialogue.text；旧式 lines[] 由迁移器在剧本里合成好
    const std::string &text = mContent.dialogue.text;
    if (text.empty()) {
        return;
    }

    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) {
            end = text.size();
        }
        const std::string line = text.substr(start, end - start);
        if (!line.empty()) {
            int w = 0;
            int h = 0;
            TTF_SizeUTF8(mFont, line.c_str(), &w, &h);
            if (w <= kTextW) {
                mDisplay.push_back(line);
            } else {
                const std::vector<std::string> wrapped = wrapText(mFont, line, kTextW);
                for (size_t k = 0; k < wrapped.size(); ++k) {
                    mDisplay.push_back(wrapped[k]);
                }
            }
        }
        if (end == text.size()) {
            break;
        }
        start = end + 1;
    }
}

size_t VnView::pageCount() const {
    if (mDisplay.empty() || mPageSize == 0) {
        return 1;
    }
    return (mDisplay.size() + mPageSize - 1) / mPageSize;
}

bool VnView::onLastPage() const {
    return mPage + 1 >= pageCount();
}

void VnView::submitChoice() {
    if (mChoiceIndex < 0 || mChoiceIndex >= static_cast<int>(mStep.choices.size())) {
        return;
    }
    const ChoiceView &view = mStep.choices[mChoiceIndex];
    if (!view.selectable) {
        return;  // 锁定项：核心也会拒绝，这里直接不提交，避免产生 Error
    }
    mCues.onInstantReveal(false);
    applyStep(SubmitPlayerChoice(mSession, view.edge_id));
}

void VnView::update(const PadState *pad, float dt) {
    (void)dt;
    if (mFinished) {
        return;
    }
    mCues.advanceTime(static_cast<int>(dt * 1000.0f));
    const u64 down = padGetButtonsDown(pad);

    if (mStep.kind == StepResult::Kind::Error) {
        if (down & HidNpadButton_A) {
            mFinished = true;
        }
        return;
    }
    if (mStep.kind == StepResult::Kind::Ended) {
        if (down & HidNpadButton_A) {
            mFinished = true;
        }
        return;
    }

    // B 直接跳到本节点末页：节点动辄上千行，一页页翻不现实
    if (down & HidNpadButton_B) {
        mCues.onInstantReveal(true);  // 快进不补播，避免音效叠加
        mPage = pageCount() - 1;
        return;
    }

    if (mStep.kind == StepResult::Kind::NeedChoice) {
        const int n = static_cast<int>(mStep.choices.size());
        if (n > 0) {
            if (down & HidNpadButton_Up) {
                mChoiceIndex = (mChoiceIndex - 1 + n) % n;
            }
            if (down & HidNpadButton_Down) {
                mChoiceIndex = (mChoiceIndex + 1) % n;
            }
        }
        if (down & HidNpadButton_A) {
            if (!onLastPage()) {
                ++mPage;
                return;
            }
            submitChoice();
        }
        return;
    }

    // NeedAdvance：翻页，末页再按 A 才真正推进核心
    if (down & HidNpadButton_A) {
        if (!onLastPage()) {
            ++mPage;
            return;
        }
        mCues.onInstantReveal(false);
        applyStep(SubmitAdvance(mSession));
    }
}

void VnView::render() {
    SDL_SetRenderDrawColor(mRen, 14, 16, 26, 255);
    SDL_RenderClear(mRen);

    if (mStep.kind == StepResult::Kind::Error) {
        renderError();
        return;
    }
    renderBody();
    renderHud();
    if (mStep.kind == StepResult::Kind::Ended) {
        renderEnding();
        return;
    }
    renderChoices();
}

void VnView::renderBody() {
    const size_t start = mPage * mPageSize;
    const SDL_Color body = {234, 238, 248, 255};
    int y = kBodyTop;
    for (size_t i = 0; i < mPageSize; ++i) {
        const size_t index = start + i;
        if (index >= mDisplay.size()) {
            break;
        }
        drawText(mRen, mFont, mDisplay[index].c_str(), kTextX, y, body);
        y += kLineH;
    }
}

void VnView::renderChoices() {
    if (mStep.kind != StepResult::Kind::NeedChoice || mStep.choices.empty()) {
        return;
    }
    const int n = static_cast<int>(mStep.choices.size());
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
        const ChoiceView &view = mStep.choices[i];
        const bool selected = (i == mChoiceIndex);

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
    snprintf(left, sizeof(left), "%s  %zu/%zu", mNodeId.c_str(), mPage + 1, pageCount());
    drawText(mRen, mFont, left, kTextX, kHudY, dim);

    // 右：按键提示
    const char *hint = "A:翻页  B:末页";
    if (mStep.kind == StepResult::Kind::NeedChoice) {
        hint = "上下:选择  A:确认  B:末页";
    } else if (mStep.kind == StepResult::Kind::Ended) {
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

    const std::string text = "结局: " + mStep.ending_id;
    int w = 0;
    int h = 0;
    TTF_SizeUTF8(mFont, text.c_str(), &w, &h);
    drawText(mRen, mFont, text.c_str(), (kScreenW - w) / 2, kScreenH / 2 - h,
             SDL_Color{255, 240, 190, 255});
}

void VnView::renderError() {
    const std::string text = mError.empty() ? std::string("核心返回错误") : mError;
    const std::vector<std::string> lines = wrapText(mFont, text, kTextW);
    int y = kScreenH / 2 - static_cast<int>(lines.size()) * kLineH / 2;
    for (size_t i = 0; i < lines.size(); ++i) {
        drawText(mRen, mFont, lines[i].c_str(), kTextX, y, SDL_Color{255, 140, 140, 255});
        y += kLineH;
    }
    drawText(mRen, mFont, "按 A 退出", kTextX, y + kLineH, SDL_Color{170, 180, 205, 255});
}
