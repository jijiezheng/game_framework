// vn.cpp —— 视觉小说引擎实现
#include "vn.h"
#include "assets.h"
#include "textutil.h"
#include <algorithm>
#include <cstdio>

namespace {

constexpr int kScreenW = 1280;
constexpr int kScreenH = 720;

// 对话框几何
constexpr int kBoxX = 60;
constexpr int kBoxY = 505;
constexpr int kBoxW = 1160;
constexpr int kBoxH = 185;
constexpr int kTextX = 92;
constexpr int kTextY = 552;
constexpr int kTextW = 1096;
constexpr int kLineH = 44;

// 演出参数
constexpr float kRevealSpeed = 26.0f;  // 逐字显示速度（字符/秒）
constexpr int kCharHeight = 720;       // 立绘显示高度

// 选项面板几何
constexpr int kChoiceW = 560;
constexpr int kChoiceRowH = 70;

} // namespace

VNEngine::VNEngine(SDL_Renderer *ren, TTF_Font *font) : mRen(ren), mFont(font) {
}

VNEngine::~VNEngine() {
    SDL_DestroyTexture(mBg);
    SDL_DestroyTexture(mChar);
}

SDL_Texture *VNEngine::loadTexture(const std::string &path) {
    if (path.empty()) {
        return nullptr;
    }
    SDL_Texture *tex = IMG_LoadTexture(mRen, path.c_str());
    if (tex == nullptr) {
        printf("VN: 纹理加载失败 %s: %s\n", path.c_str(), IMG_GetError());
    }
    return tex;
}

bool VNEngine::load(const std::string &path) {
    FILE *fp = fopen(path.c_str(), "rb");
    if (fp == nullptr) {
        printf("VN: 无法打开剧本 %s\n", path.c_str());
        return false;
    }
    std::string content;
    char buf[4096];
    size_t n = 0;
    while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) {
        content.append(buf, n);
    }
    fclose(fp);

    // 构建参数禁用了异常，改用不抛异常的解析接口
    json parsed = json::parse(content, nullptr, false);
    if (parsed.is_discarded()) {
        printf("VN: 剧本解析失败（JSON 格式错误）\n");
        return false;
    }
    mScenes = std::move(parsed);
    if (!mScenes.contains("start") || !mScenes.contains("scenes")) {
        printf("VN: 剧本缺少 start 或 scenes\n");
        return false;
    }
    enterScene(mScenes["start"].get<std::string>());
    return true;
}

void VNEngine::enterScene(const std::string &name) {
    if (!mScenes["scenes"].contains(name)) {
        printf("VN: 找不到场景 %s\n", name.c_str());
        mFinished = true;
        return;
    }
    mScene = name;
    mIndex = 0;
    advance();
}

// 执行指令流，遇到需要玩家输入的指令就停下
void VNEngine::advance() {
    while (!mFinished) {
        const json &cmds = mScenes["scenes"][mScene];
        if (mIndex >= cmds.size()) {
            mFinished = true;
            return;
        }
        json cmd = cmds[mIndex++];
        std::string op = cmd.value("op", "");

        if (op == "bg") {
            SDL_DestroyTexture(mBg);
            mBg = loadTexture(cmd.value("path", ""));
        } else if (op == "show") {
            SDL_DestroyTexture(mChar);
            mChar = loadTexture(cmd.value("path", ""));
        } else if (op == "hide") {
            SDL_DestroyTexture(mChar);
            mChar = nullptr;
        } else if (op == "say") {
            startLine(cmd.value("name", ""), cmd.value("text", ""));
            return;
        } else if (op == "choice") {
            startChoice(cmd);
            return;
        } else if (op == "goto") {
            enterScene(cmd.value("target", ""));
        } else if (op == "end") {
            mEndText = cmd.value("text", "");
            mFinished = true;
            return;
        }
    }
}

void VNEngine::startLine(const std::string &name, const std::string &text) {
    mSayer = name;
    mText = text;
    mReveal = 0.0f;
}

void VNEngine::startChoice(const json &cmd) {
    mChoices.clear();
    if (cmd.contains("options")) {
        for (const json &opt : cmd["options"]) {
            mChoices.push_back({opt.value("text", ""), opt.value("target", "")});
        }
    }
    mChoiceIndex = 0;
    mChoiceMode = !mChoices.empty();
}

void VNEngine::handleInput(const PadState *pad) {
    if (mFinished) {
        return;
    }
    u64 down = padGetButtonsDown(pad);

    if (mChoiceMode) {
        int n = (int)mChoices.size();
        if (down & HidNpadButton_Up) {
            mChoiceIndex = (mChoiceIndex - 1 + n) % n;
        }
        if (down & HidNpadButton_Down) {
            mChoiceIndex = (mChoiceIndex + 1) % n;
        }
        if (down & HidNpadButton_A) {
            mChoiceMode = false;
            enterScene(mChoices[mChoiceIndex].target);
        }
        return;
    }

    if (down & HidNpadButton_A) {
        int total = utf8Length(mText);
        if ((int)mReveal < total) {
            mReveal = (float)total;  // 再按一次直接显示整句
        } else {
            advance();
        }
    }
}

void VNEngine::update(const PadState *pad, float dt) {
    handleInput(pad);
    float total = (float)utf8Length(mText);
    if (mReveal < total) {
        mReveal = std::min(total, mReveal + dt * kRevealSpeed);
    }
}

void VNEngine::render() {
    renderBackground();
    renderCharacter();
    renderDialog();
    renderChoices();
    renderEnding();
}

void VNEngine::renderBackground() {
    if (mBg != nullptr) {
        SDL_RenderCopy(mRen, mBg, nullptr, nullptr);
        return;
    }
    SDL_SetRenderDrawColor(mRen, 18, 20, 32, 255);
    SDL_RenderFillRect(mRen, nullptr);
}

void VNEngine::renderCharacter() {
    if (mChar == nullptr) {
        return;
    }
    int w = 0;
    int h = 0;
    SDL_QueryTexture(mChar, nullptr, nullptr, &w, &h);
    if (h <= 0) {
        return;
    }
    int dh = kCharHeight;
    int dw = static_cast<int>(w * (static_cast<float>(dh) / h));
    SDL_Rect dst = {(kScreenW - dw) / 2, kScreenH - dh, dw, dh};
    SDL_RenderCopy(mRen, mChar, nullptr, &dst);
}

void VNEngine::renderDialog() {
    if (mText.empty()) {
        return;
    }
    SDL_SetRenderDrawBlendMode(mRen, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(mRen, 10, 12, 24, 190);
    SDL_Rect box = {kBoxX, kBoxY, kBoxW, kBoxH};
    SDL_RenderFillRect(mRen, &box);
    SDL_SetRenderDrawColor(mRen, 120, 160, 220, 220);
    SDL_RenderDrawRect(mRen, &box);

    if (!mSayer.empty()) {
        SDL_Color c = {130, 210, 255, 255};
        drawText(mRen, mFont, mSayer.c_str(), kTextX, kBoxY - 46, c);
    }

    std::vector<std::string> lines = wrapText(mFont, mText, kTextW);
    int remaining = static_cast<int>(mReveal);
    int y = kTextY;
    SDL_Color body = {235, 238, 248, 255};
    for (const std::string &line : lines) {
        int len = utf8Length(line);
        int take = std::max(0, std::min(len, remaining));
        remaining -= len;
        if (take > 0) {
            std::string part = utf8Prefix(line, take);
            drawText(mRen, mFont, part.c_str(), kTextX, y, body);
        }
        y += kLineH;
    }
}

void VNEngine::renderChoices() {
    if (!mChoiceMode) {
        return;
    }
    int h = 60 + (int)mChoices.size() * kChoiceRowH;
    SDL_SetRenderDrawBlendMode(mRen, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(mRen, 10, 12, 24, 175);
    SDL_Rect box = {kScreenW / 2 - kChoiceW / 2, 180, kChoiceW, h};
    SDL_RenderFillRect(mRen, &box);
    SDL_SetRenderDrawColor(mRen, 120, 160, 220, 200);
    SDL_RenderDrawRect(mRen, &box);

    int y = 205;
    for (size_t i = 0; i < mChoices.size(); i++) {
        bool sel = (static_cast<int>(i) == mChoiceIndex);
        SDL_Color c = sel ? SDL_Color{255, 225, 120, 255} : SDL_Color{190, 200, 225, 255};
        std::string label = sel ? "\xE2\x96\xB6 " : "   ";
        label += mChoices[i].text;
        drawText(mRen, mFont, label.c_str(), kScreenW / 2 - kChoiceW / 2 + 30, y, c);
        y += kChoiceRowH;
    }
}

void VNEngine::renderEnding() {
    if (!mFinished || mEndText.empty()) {
        return;
    }
    SDL_SetRenderDrawBlendMode(mRen, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(mRen, 0, 0, 0, 170);
    SDL_RenderFillRect(mRen, nullptr);

    std::vector<std::string> lines = wrapText(mFont, mEndText, 900);
    int y = kScreenH / 2 - (int)lines.size() * kLineH / 2;
    SDL_Color c = {255, 240, 190, 255};
    for (const std::string &line : lines) {
        int w = 0;
        int h = 0;
        TTF_SizeUTF8(mFont, line.c_str(), &w, &h);
        drawText(mRen, mFont, line.c_str(), (kScreenW - w) / 2, y, c);
        y += kLineH;
    }
    drawText(mRen, mFont, "按 A 结束", kScreenW / 2 - 60, y + 40, SDL_Color{170, 180, 205, 255});
}
