// vn.h —— 轻量视觉小说引擎：读取剧本 JSON，按指令流播放
#pragma once
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <switch.h>
#include <json.hpp>
#include <string>
#include <vector>

using json = nlohmann::json;

// 一条选项：显示文本 + 跳转目标
struct VNChoice {
    std::string text;
    std::string target;
};

// 引擎负责剧本解释与画面呈现，不含任何具体剧情内容
class VNEngine {
public:
    VNEngine(SDL_Renderer *ren, TTF_Font *font);
    ~VNEngine();

    // 加载剧本，失败返回 false
    bool load(const std::string &path);

    // 处理输入并推进状态
    void update(const PadState *pad, float dt);

    // 绘制当前画面
    void render();

    // 剧本是否已结束
    bool isFinished() const { return mFinished; }

private:
    SDL_Renderer *mRen;
    TTF_Font *mFont;
    json mScenes;
    std::string mScene;
    size_t mIndex = 0;

    SDL_Texture *mBg = nullptr;
    SDL_Texture *mChar = nullptr;

    std::string mSayer;      // 说话人，空串表示旁白
    std::string mText;        // 当前台词
    std::string mEndText;     // 结局文字
    float mReveal = 0.0f;     // 已显示的字符数（浮点用于平滑推进）
    bool mChoiceMode = false;
    int mChoiceIndex = 0;
    std::vector<VNChoice> mChoices;
    bool mFinished = false;

    void enterScene(const std::string &name);
    void advance();                                  // 执行下一条指令
    void startLine(const std::string &name, const std::string &text);
    void startChoice(const json &cmd);
    void handleInput(const PadState *pad);
    void renderBackground();
    void renderCharacter();
    void renderDialog();
    void renderChoices();
    void renderEnding();
    SDL_Texture *loadTexture(const std::string &path);
};
