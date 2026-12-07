// vnview.h —— v3.1 表现层：把 Stage 的状态渲染成可玩的画面
//
// 分层约定：本文件属于表现层，可以依赖 SDL2 / libnx，也可以依赖 source/core/；
// 反过来核心绝不依赖这里。核心只输出 content_raw（不透明字符串）与选项列表，
// 所以"怎么把 content 画出来"完全由这里决定，加字段不需要动核心。
//
// M2 起本类只保留平台相关部分：SDL 绘制、语义输入消费与平台回调注入；
// 剧情推进 / 分页 / 选项 / cue 状态全部由平台无关的 presentation::Stage 承载。
// M5 起本文件不再依赖 libnx 平台头：按键映射由平台后端完成，这里只见
// platform::InputMask；renderer / font 也以 void* 不透明句柄注入。
#pragma once
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/graph.h"
#include "platform/platform_backend.h"
#include "presentation/background_fade.h"
#include "presentation/dialogue_box.h"
#include "presentation/platform_bindings.h"
#include "presentation/character_layout.h"
#include "presentation/reading_pace.h"
#include "presentation/screen_flash.h"
#include "presentation/stage.h"
#include "presentation/storyline.h"
#include "presentation/system_menu.h"
#include "presentation/typewriter.h"

// 把 assetId 解析成可直接喂给 loadTexture 的完整路径；未找到时返回空串
typedef std::string (*ResolveAssetPathFn)(const std::string &asset_id, void *context);

// 系统菜单当前页；使用 Task 2 的 presentation 枚举，保持与纯函数同名。
typedef presentation::MenuPage MenuPage;

// 选项声明的系统动作只上报宿主，不回写 core（白名单由 presentation 纯函数判定）
typedef void (*SystemActionFn)(const std::string &action, void *context);

// 存档槽状态文案查询：宿主从实际存档数据生成显示串，context 生命周期覆盖 VnView。
typedef std::string (*SlotStatusFn)(int slot, void *context);

class VnView {
public:
    // 平台后端注入：renderer / font 为不透明句柄，音频播放由回调承担
    VnView(void *ren, void *font,
           ResolveAssetPathFn resolve_asset, void *resolve_context,
           presentation::PlaySeFn play_se, void *se_context,
           presentation::PlayBgmFn play_bgm, void *bgm_context,
           const presentation::ReadingSettings &reading_settings,
           presentation::PlayVoiceFn play_voice = nullptr,
           void *voice_context = nullptr,
           presentation::StopSeFn stop_se = nullptr,
           void *stop_context = nullptr,
           const presentation::DialogueBoxLayout &dialogue_box =
               presentation::DialogueBoxLayout(),
           const presentation::NameplateLayout &nameplate =
               presentation::NameplateLayout());
    // 旧的 4 参构造保留：日志音频回调 + 默认阅读设置，供既有宿主调用方使用
    VnView(SDL_Renderer *ren, TTF_Font *font,
           ResolveAssetPathFn resolve_asset, void *resolve_context);
    ~VnView();

    // 加载 v3.1 剧本图并推进到第一个挂起点；失败返回 false
    // Graph 必须活得比 VnView 久（Stage 持有指向它的裸指针）
    bool load(const Graph &graph);

    // 处理语义输入与推进状态；dt 单位为秒
    void update(platform::InputMask down, float dt);

    // 绘制当前帧
    void render();

    // 玩家按 A 结束（仅 Ended / Error 态有效）
    bool isFinished() const { return mStage.finished(); }

    // 最近一次错误描述，供 main 打印
    const std::string &lastError() const { return mStage.error(); }

    // 供 main 在回溯后驱动 Stage 静默接管会话（attach + onAfterRestore）
    presentation::Stage &stage() { return mStage; }

    // 注入系统动作宿主回调；context 的生命周期必须覆盖整个 VnView 实例
    void setSystemAction(SystemActionFn fn, void *context) {
        mSystemAction = fn;
        mSystemActionContext = context;
    }

    // 只读故事线：注入包配置与已读节点；两者都立即重建预计算布局。
    // 节点仅供展示，不提供点击 / 跳转 / system action。
    void setStoryline(const StorylineManifest &manifest);
    void setReadNodes(const std::set<std::string> &nodes) {
        mReadNodes = nodes;
        rebuildStorylineLayout();
    }

    // 系统菜单：manifest 只提供标题与条目，状态保留在 VnView 内部。
    void setSystemMenu(const SystemMenuManifest &manifest);
    void setMenuSettings(int text_speed, int bgm_volume, int se_volume,
                         bool auto_advance);
    void setSlotStatus(SlotStatusFn fn, void *context);
    MenuPage systemMenuPage() const { return mMenuPage; }

    // 注入占位符 → 平台数据值的映射并立即重建显示行基线。
    // 宿主在 load / onAfterRestore 之后调用；替换后的显示行同时供打字机配置与
    // 正文绘制，避免字数错位。注入时机晚于 load 时用本方法补齐替换。
    void setPlatformBindings(const std::map<std::string, std::string> &values);

    // 选项 label 的占位符替换（与正文同一份注入数据）
    std::string boundLabel(const std::string &label) const {
        return presentation::ApplyBindings(label, mPlatformBindings);
    }

    // 立即全显当前页：只触发本页范围内的 at_char cue，不翻页
    void revealAllText();

    // Stage 恢复 + 全显 + 抑制背景过渡的单入口
    bool onAfterRestore(const StepResult &step);

    // 只读演出状态查询：只是纯状态容器的薄封装（host 直接测容器，
    // VnView 需 SDL renderer 无法 host 实例化，封装行为由 Switch 真机验收）。
    std::size_t flashQueueSize() const { return mFlashQueue.size(); }
    bool mapFadeActive() const { return mMapFade.active(); }

    // 分帧极速进行中；宿主据此抑制中间 BGM 快照重设，只在落点同步一次。
    bool isFastForwarding() const { return mFastForwarding; }

private:
    SDL_Renderer *mRen;
    TTF_Font *mFont;
    // 进入游戏时由注入设置构造，游戏过程中不重新配置
    presentation::ReadingPace mPace;
    presentation::Stage mStage;
    // 全局对话框布局：默认构造即禁用，老包沿用 kTextX / kBodyTop / kLineH
    presentation::DialogueBoxLayout mDialogueBox;
    // 说话人名牌布局：默认构造即禁用，未配置包不产生任何绘制
    presentation::NameplateLayout mNameplate;
    ResolveAssetPathFn mResolveAsset;
    void *mResolveContext;
    SystemActionFn mSystemAction = nullptr;
    void *mSystemActionContext = nullptr;
    // 平台数据注入：占位符 → 实际值；生命周期覆盖一次 runGame
    std::map<std::string, std::string> mPlatformBindings;
    std::vector<std::string> mBoundLines;
    // 无 handler 的缺失日志按一次确认按压节流，避免按住 A 时逐帧刷屏
    bool mSystemActionMissingLogged = false;
    std::map<std::string, SDL_Texture *> mTextures;
    // 解析/加载失败过的 assetId：负缓存，避免每帧重复日志与文件 I/O
    std::set<std::string> mFailedAssets;

    // 打字机是页内进度：revealed/total 只对当前页有效
    presentation::Typewriter mTypewriter;
    std::string mLastNodeId;
    std::size_t mLastPage = 0;
    bool mForceRevealAll = false;
    // 分帧极速：菜单只置位，update 每帧推进一批直到 NeedChoice/Ended/Error。
    bool mFastForwarding = false;

    // 背景过渡：独立于打字机的视觉节点基线与纹理状态
    presentation::BackgroundFade mFade;
    std::string mFadeFromAssetId;
    std::string mLastVisualNodeId;
    std::string mBackgroundAssetId;
    // 地图贴图淡入：节点进入时按 menuMap.fadeMs 启动，恢复时 reset 为完整显示
    presentation::BackgroundFade mMapFade;
    std::string mMapFadeAssetId;
    // 全屏闪光队列：纯状态容器的薄封装，同一节点多条串行，恢复时清空
    presentation::FlashQueueState mFlashQueue;
    // timed 节点自动推进的原始 ms 累计（与 text_speed 无关）；换节点/恢复清零
    int mTimedElapsed = 0;
    // 未知 screen effect 类型的节流日志：按节点 + type 去重，不逐帧刷屏
    std::string mUnknownEffectLogNodeId;
    std::set<std::string> mUnknownEffectTypesLogged;
    // 地图回退日志每节点只打一次；换节点 / 重载会话时清空
    std::string mLastMapFallbackNodeId;
    // timed 非法 delay 日志每节点只打一次；换节点 / 重载会话自动重置
    presentation::TimedDelayDiagnosticState mTimedDelayDiag;

    // 系统菜单覆盖层状态：Closed 时所有游戏输入与绘制路径保持原样。
    presentation::MenuPage mMenuPage;
    std::size_t mMenuCursor;
    std::size_t mMenuSettingsCursor;
    bool mMenuKeyHeld;
    presentation::MenuSettings mMenuSettings;
    std::vector<SystemMenuItem> mMenuItems;
    std::string mMenuTitle;
    SlotStatusFn mSlotStatus;
    void *mSlotStatusContext;
    // 故事线只读覆盖层：声明式配置 + 宿主已读节点 + 预计算像素布局。
    StorylineManifest mStoryline;
    std::set<std::string> mReadNodes;
    std::vector<presentation::StorylineNodeBox> mStorylineNodes;
    std::vector<std::pair<size_t, size_t> > mStorylineLinks;
    void rebuildStorylineLayout();

    // 页内 revealed 换算成 Stage/VisiblePrefix 使用的全局 UTF-8 字符序号
    // 平台数据替换后的显示行；与打字机配置、正文绘制共用同一份基线
    const std::vector<std::string> &boundDisplayLines() const { return mBoundLines; }
    void syncBoundLines();

    std::size_t revealedCharIndex() const;
    // 三处绘制（背景 / CG / 立绘）共用的纹理缓存与负缓存
    SDL_Texture *textureForAsset(const std::string &asset_id, const char *kind);
    // 以显式 blend + alpha 绘制一层纹理，绘制后恢复原状态
    void drawWithAlpha(SDL_Texture *tex, int alpha);
    // 带源/目标矩形的同一状态保存版本（地图焦点图淡入用）
    void drawWithAlpha(SDL_Texture *tex, const SDL_Rect *src, const SDL_Rect *dst,
                       int alpha);
    // 按视觉节点基线同步背景与过渡；本函数不推进过渡时钟
    void syncNodeVisuals(bool force);
    void renderBackground();
    void renderCg();
    void renderCharacters();
    // 按归一化变换绘制单层立绘；变换已由调用方解析（继承或覆盖）。
    void drawCharacterLayer(const std::string &asset_id, double x, double y,
                            double scale, presentation::Anchor anchor, bool dimmed);
    // 立绘之后、正文之前的纯色对话框；无正文节点不绘制
    void renderDialogueBox();
    // 名牌 = 正文首行的统一 gate：名牌绘制与正文顺延必须共用，避免状态漂移。
    // 未配置 / 空说话人 / 空正文 / 终态一律返回 false。
    bool nameplateActive() const;
    // 对话框之后的说话人首行；gate 与正文顺延共用 nameplateActive()。
    // 名牌就是正文首行：同字体 / 同颜色 / 同起点，不绘制独立色块。
    void renderNameplate();
    void renderBody();
    void renderChoices();
    // 闪光盖住画面元素，但必须在 HUD 之前绘制
    void renderFlash();
    void renderHud();
    // 系统菜单覆盖层：Task 3 只留空实现，Task 5 填充绘制。
    void renderSystemMenu();
    // 系统菜单输入：Task 3 只留空实现，Task 4 填充开合/光标/设置动作。
    void handleMenuInput(platform::InputMask down);
    void renderEnding();
    void renderError();
};
