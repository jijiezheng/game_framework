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

#include "presentation/choice_render.h"

#include <algorithm>
#include <cstdio>

namespace {

constexpr int kScreenW = 1280;
constexpr int kScreenH = 720;
// 菜单底图与焦点图的源坐标（两张图都是 1024×768 全屏图）
constexpr int kMapSourceW = 1024;
constexpr int kMapSourceH = 768;

// 正文排版：顶部留给状态栏，底部留出边距
constexpr int kTextX = 70;
constexpr int kTextW = 1140;
constexpr int kBodyTop = 96;
constexpr int kLineH = 40;

// 普通节点一屏行数：(720 - 96 - 60) / 40 = 14
constexpr int kBodyLines = 14;
// 分帧极速每帧推进的批大小：足够快，又不会在单帧内跑满长链造成卡顿。
constexpr int kFastForwardStepsPerFrame = 16;
// 选项模式要给底部选项面板让位，压到 5 行
constexpr int kChoiceBodyLines = 5;

// 选项面板
constexpr int kChoiceRowH = 44;
constexpr int kChoicePadY = 16;
constexpr int kChoiceBottom = 24;

// 状态栏
constexpr int kHudY = 26;

// 故事线覆盖层标题回退：manifest 未配置 title 时使用。
const char *kDefaultStorylineTitle = "故事线";

// 正文与名牌首行共用的文字颜色：名牌不再是独立色块，而是正文的第一行。
const SDL_Color kBodyColor = {234, 238, 248, 255};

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
               const presentation::ReadingSettings &reading_settings,
               presentation::PlayVoiceFn play_voice, void *voice_context,
               presentation::StopSeFn stop_se, void *stop_context,
               const presentation::DialogueBoxLayout &dialogue_box,
               const presentation::NameplateLayout &nameplate)
    : mRen(static_cast<SDL_Renderer *>(ren)),
      mFont(static_cast<TTF_Font *>(font)),
      mPace(reading_settings),
      // 配置有效时按派生排版分页；禁用时保持旧 StageLayout，逐像素不变。
      mStage(dialogue_box.enabled
                 ? presentation::StageLayout(dialogue_box.text_w,
                                             dialogue_box.body_lines,
                                             dialogue_box.choice_lines)
                 : presentation::StageLayout(kTextW, kBodyLines, kChoiceBodyLines),
             measureText, static_cast<TTF_Font *>(font),
             play_se, se_context, play_bgm, bgm_context,
             play_voice, voice_context, stop_se, stop_context),
      mDialogueBox(dialogue_box),
      mNameplate(nameplate),
      mResolveAsset(resolve_asset),
      mResolveContext(resolve_context),
      mMenuPage(presentation::MenuPage::Closed),
      mMenuCursor(0),
      mMenuSettingsCursor(0),
      mMenuKeyHeld(false),
      mMenuItems(presentation::DefaultMenuItems()),
      mMenuTitle(presentation::DefaultMenuTitle()),
      mSlotStatus(nullptr),
      mSlotStatusContext(nullptr) {
}

VnView::VnView(SDL_Renderer *ren, TTF_Font *font,
               ResolveAssetPathFn resolve_asset, void *resolve_context)
    : VnView(ren, font, resolve_asset, resolve_context,
             playSe, nullptr, playBgm, nullptr,
             presentation::ReadingSettings(), nullptr, nullptr, nullptr, nullptr,
             presentation::DialogueBoxLayout(),
             presentation::NameplateLayout()) {
}

VnView::~VnView() {
    // 只释放本类缓存的纹理；font / renderer 仍由 main 管理
    for (std::map<std::string, SDL_Texture *>::iterator it = mTextures.begin();
         it != mTextures.end(); ++it) {
        SDL_DestroyTexture(it->second);
    }
    mTextures.clear();
}

// manifest 只决定标题与条目；白名单过滤/空标题回退由 presentation 纯函数完成。
void VnView::setSystemMenu(const SystemMenuManifest &manifest) {
    mMenuItems = presentation::ResolveMenuItems(manifest);
    mMenuTitle = manifest.title.empty() ? presentation::DefaultMenuTitle()
                                        : manifest.title;
    mMenuCursor = 0;
    mMenuSettingsCursor = 0;
}

void VnView::setMenuSettings(int text_speed, int bgm_volume, int se_volume,
                             bool auto_advance) {
    mMenuSettings = presentation::MenuSettings(text_speed, bgm_volume, se_volume,
                                               auto_advance);
    // 设置即时生效：文本速度与自动推进共用 ReadingPace 的既有入口。
    mPace.configure(presentation::ReadingSettings(mMenuSettings.text_speed,
                                                  mMenuSettings.auto_advance));
}

void VnView::setSlotStatus(SlotStatusFn fn, void *context) {
    mSlotStatus = fn;
    mSlotStatusContext = context;
}

void VnView::handleMenuInput(platform::InputMask down) {
    // 终态不响应菜单键：覆盖层不能把 Ended / Error 的 Dismiss 路径挡住。
    if (mStage.finished()) return;
    if (mStage.kind() == StepResult::Kind::Ended ||
        mStage.kind() == StepResult::Kind::Error) {
        return;
    }

    const bool menu_down = (down & platform::kInputMenu) != 0;
    const bool menu_pressed = menu_down && !mMenuKeyHeld;
    mMenuKeyHeld = menu_down; // 锁存按压沿：按住 X 不会每帧翻转页面

    // 进入任何新页都把两枚光标复位到 0：页与页的条目语义不同，沿用旧索引会指向意外项。
    auto enterPage = [this](presentation::MenuPage page) {
        mMenuPage = page;
        mMenuCursor = 0;
        mMenuSettingsCursor = 0;
    };
    auto clearPaceAndTimed = [this]() {
        mPace.configure(presentation::ReadingSettings(
            mMenuSettings.text_speed, mMenuSettings.auto_advance));
        mTimedElapsed = 0;
    };
    auto closeMenu = [this, &enterPage, &clearPaceAndTimed]() {
        clearPaceAndTimed();
        enterPage(presentation::MenuPage::Closed);
    };

    // 四项设置共用一条步进路径：A / 左右方向只决定方向与步进量，不复制写入逻辑。
    auto stepSetting = [this](int row, int direction) {
        int value = 0;
        const char *field = nullptr;
        if (row == 0) {
            value = mMenuSettings.text_speed + direction;
            if (value > 3) value = 0;
            else if (value < 0) value = 3;
            field = "text_speed";
        } else if (row == 1 || row == 2) {
            value = (row == 1 ? mMenuSettings.bgm_volume : mMenuSettings.se_volume) +
                    direction * 10;
            if (value > 100) value = 0;
            else if (value < 0) value = 100;
            field = row == 1 ? "bgm_volume" : "se_volume";
        } else {
            value = mMenuSettings.auto_advance ? 0 : 1; // auto 只翻转
            field = "auto";
        }
        const std::string action = std::string("set:") + field + ":" +
                                   std::to_string(value);
        // 先经纯函数校验并落到 scratch mutation，再用其结果更新镜像，避免两处解析漂移。
        presentation::SettingsMutation mutation(
            mMenuSettings.text_speed, mMenuSettings.bgm_volume,
            mMenuSettings.se_volume, mMenuSettings.auto_advance ? 1 : 0);
        if (!presentation::ApplySettingsAction(action, mutation)) {
            return;
        }
        mMenuSettings.text_speed = mutation.text_speed;
        mMenuSettings.bgm_volume = mutation.bgm_volume;
        mMenuSettings.se_volume = mutation.se_volume;
        mMenuSettings.auto_advance = mutation.auto_value != 0;
        if (row == 0 || row == 3) {
            mPace.configure(presentation::ReadingSettings(
                mMenuSettings.text_speed, mMenuSettings.auto_advance));
        }
        if (mSystemAction != nullptr) {
            mSystemAction(action, mSystemActionContext);
        }
    };

    if (menu_pressed) {
        if (mMenuPage == presentation::MenuPage::Closed) {
            clearPaceAndTimed();
            enterPage(presentation::MenuPage::Main);
        } else if (mMenuPage == presentation::MenuPage::Main) {
            closeMenu();
        } else {
            enterPage(presentation::MenuPage::Main);
        }
        return;
    }
    if (mMenuPage == presentation::MenuPage::Closed) {
        return; // Closed 路径不改动任何游戏状态
    }

    // 故事线是只读页：A / B 只回主菜单，不关闭覆盖层、不发系统动作。
    // X 的菜单开合已在上方 menu_pressed 分支处理；方向键在这里无命中语义。
    if (mMenuPage == presentation::MenuPage::Storyline) {
        if ((down & (platform::kInputConfirm | platform::kInputCancel)) != 0) {
            enterPage(presentation::MenuPage::Main);
            return;
        }
        return;
    }

    if ((down & platform::kInputCancel) != 0) {
        if (mMenuPage == presentation::MenuPage::Main) {
            closeMenu();
        } else {
            enterPage(presentation::MenuPage::Main);
        }
        return;
    }

    const bool up = (down & platform::kInputUp) != 0;
    const bool down_key = (down & platform::kInputDown) != 0;
    if (up != down_key) {
        const int delta = up ? -1 : 1;
        if (mMenuPage == presentation::MenuPage::Settings) {
            mMenuSettingsCursor =
                presentation::WrapMenuCursor(mMenuSettingsCursor, delta, 4);
        } else {
            std::size_t count = 3; // Save / Load 固定三槽
            if (mMenuPage == presentation::MenuPage::Main) {
                count = mMenuItems.size();
            }
            // 首项向上回末项、末项向下回首项（含设置页四项），各页一致。
            mMenuCursor = presentation::WrapMenuCursor(mMenuCursor, delta, count);
        }
        return;
    }

    if ((down & platform::kInputConfirm) != 0) {
        if (mMenuPage == presentation::MenuPage::Main) {
            if (mMenuCursor >= mMenuItems.size()) return;
            const std::string &action = mMenuItems[mMenuCursor].action;
            if (!presentation::IsMenuAction(action)) return;
            if (action == "menu:save" || action == "menu:load") {
                enterPage(action == "menu:save" ? presentation::MenuPage::Save
                                                : presentation::MenuPage::Load);
            } else if (action == "menu:auto") {
                stepSetting(3, 1);
            } else if (action == "menu:skip") {
                // 跨帧推进：菜单只置标志并关闭覆盖层；实际推进在 update 每帧
                // 进行一批，避免单帧跑满 64 步造成卡顿，且能跨越任意长度长链。
                mFastForwarding = true;
                // closeMenu 内部已清零节奏与 timed，勿重复调用。
                closeMenu();
            } else if (action == "menu:storyline") {
                // 只读覆盖层：必须早于尾部 Settings 兜底，否则会被误开设置页。
                enterPage(presentation::MenuPage::Storyline);
            } else {
                enterPage(presentation::MenuPage::Settings);
            }
        } else if (mMenuPage == presentation::MenuPage::Save ||
                   mMenuPage == presentation::MenuPage::Load) {
            if (mSystemAction != nullptr) {
                const std::string action =
                    (mMenuPage == presentation::MenuPage::Save ? "save:" : "load:") +
                    std::to_string(mMenuCursor);
                mSystemAction(action, mSystemActionContext);
            }
            closeMenu();
        } else {
            stepSetting(static_cast<int>(mMenuSettingsCursor), 1);
        }
        return;
    }

    const bool left = (down & platform::kInputLeft) != 0;
    const bool right = (down & platform::kInputRight) != 0;
    if (mMenuPage == presentation::MenuPage::Settings && left != right) {
        stepSetting(static_cast<int>(mMenuSettingsCursor), left ? -1 : 1);
    }
}

// 包配置注入：与 setReadNodes 共用同一条预计算路径，渲染时不再解析 manifest。
void VnView::setStoryline(const StorylineManifest &manifest) {
    mStoryline = manifest;
    rebuildStorylineLayout();
}

// 用纯布局函数把归一化坐标换算成像素框与连线索引；非法输入由纯函数静默过滤。
void VnView::rebuildStorylineLayout() {
    presentation::LayoutStoryline(mStoryline, mReadNodes,
                                  mStorylineNodes, mStorylineLinks);
}

// 注入后重建基线：不重置打字机进度，仅让后续绘制 / 换页用替换后的行。
void VnView::setPlatformBindings(const std::map<std::string, std::string> &values) {
    mPlatformBindings = values;
    syncBoundLines();
}

// 按当前 Stage 显示行 + 平台注入值重建替换后的行基线。
// 必须与打字机 configure 同点调用：三处 configure 全部改读 boundDisplayLines()。
void VnView::syncBoundLines() {
    const std::vector<std::string> &lines = mStage.displayLines();
    mBoundLines.clear();
    mBoundLines.reserve(lines.size());
    for (size_t i = 0; i < lines.size(); ++i) {
        mBoundLines.push_back(presentation::ApplyBindings(lines[i], mPlatformBindings));
    }
}

bool VnView::load(const Graph &graph) {
    const bool ok = mStage.load(graph);
    if (!ok) {
        printf("VNView: %s\n", mStage.error().c_str());
        return ok;
    }
    printf("VNView: nodes=%zu edges=%zu entry=%s\n", graph.nodes.size(),
           graph.edges.size(), graph.entry_node_id.c_str());
    // 首帧对齐基线：即使玩家第一帧就按 A，也不会因默认 total=0 直接翻页
    syncBoundLines();
    mTypewriter.configure(presentation::PageCharCount(
        boundDisplayLines(), mStage.page(), mStage.pageSize()));
    mLastNodeId = mStage.nodeId();
    mLastPage = mStage.page();
    // 不变量：update() 对 NeedChoice / Ended / Error 在换页检测之前提前返回，
    // 首节点即这些状态时 changed 永远为 false，得不到 update() 里的整页全显。
    // 这里必须与 update() 的 changed && (...) 分支用同一组状态显式全显；
    // 否则 renderBody 用全局序号 0 截断，玩家只看到选项 / 空白正文。
    if (mStage.kind() == StepResult::Kind::NeedChoice ||
        mStage.kind() == StepResult::Kind::Ended ||
        mStage.kind() == StepResult::Kind::Error) {
        revealAllText();
    }
    // 重复 load 不得沿用旧背景 / 旧过渡状态；先清空视觉基线，再强制同步首节点
    mFade.reset();
    mFadeFromAssetId.clear();
    mBackgroundAssetId.clear();
    mMapFade.reset();
    mMapFadeAssetId.clear();
    mFlashQueue.clear();
    mTimedElapsed = 0;
    mUnknownEffectLogNodeId.clear();
    mUnknownEffectTypesLogged.clear();
    mLastVisualNodeId.clear();
    mLastMapFallbackNodeId.clear();
    mTimedDelayDiag.reset();
    mSystemActionMissingLogged = false;
    syncNodeVisuals(true);
    return ok;
}

void VnView::update(platform::InputMask down, float dt) {
    // 菜单输入先于 finished() 门禁，但 handleMenuInput 对终态早退，
    // 故"终态被菜单键打开/关闭"的表述不成立：此处仅为顺序，不改变终态不响应菜单的事实。
    const bool menu_was_open = (mMenuPage != presentation::MenuPage::Closed);
    handleMenuInput(down);
    if (mMenuPage != presentation::MenuPage::Closed) {
        return;
    }
    if (menu_was_open) {
        down = platform::kInputNone;  // swallow the key that closed the menu
    }
    if (mStage.finished()) {
        return;
    }
    // 分帧极速：推进期间吞掉全部玩家输入，避免手动/定时/自动推进抢同一帧。
    // 起点若已是落点（NeedChoice），无需推进，直接清标志。
    if (mFastForwarding) {
        down = platform::kInputNone;
        if (mStage.kind() != StepResult::Kind::NeedAdvance) {
            mFastForwarding = false;
        }
    }
    mPace.observeInput(down != platform::kInputNone);
    // dt 为秒；负数按 0 处理，避免把时间倒流喂给 cue 调度
    const int ms = std::max(0, static_cast<int>(dt * 1000.0f));
    const int scaled = mPace.scaledDeltaMs(ms);
    // 固定顺序：先推进 cue 时间，再推进逐字，随后用全局序号补触发 at_char
    mStage.advanceTime(scaled);

    // 早退前先同步上一帧遗留的节点变化（选项 / 终态节点也覆盖），
    // 随后用原始 ms 推进过渡；选项 / 终态画面里过渡仍继续。
    syncNodeVisuals(false);
    mFade.advance(ms);
    mMapFade.advance(ms);
    // 闪光队列按原始 ms 串行推进；一次 update 最多出队一项
    mFlashQueue.advance(ms);

    const bool confirm = (down & platform::kInputConfirm) != 0;
    const bool cancel = (down & platform::kInputCancel) != 0;
    const bool up = (down & platform::kInputUp) != 0;
    const bool move_down = (down & platform::kInputDown) != 0;
    // 松开确认键前只记一次缺失 handler；下一次按压算一次新 occurrence。
    if (!confirm) {
        mSystemActionMissingLogged = false;
    }

    // 终态只接受确认 → Dismiss
    if (mStage.kind() == StepResult::Kind::Error ||
        mStage.kind() == StepResult::Kind::Ended) {
        if (confirm) {
            mStage.handle(presentation::StageInput::Dismiss);
        }
        return;
    }

    // 取消直接跳到本节点末页：节点动辄上千行，一页页翻不现实。
    // 下一帧的页变化检测配合 mForceRevealAll 把末页全显。
    if (cancel) {
        mStage.handle(presentation::StageInput::SkipToEnd);
        mForceRevealAll = true;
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
            // 注入 handler 时白名单系统动作不提交 core：上报宿主并立即结束本帧。
            const std::string action =
                presentation::SystemActionFor(mStage.content(), mStage.choiceIndex());
            if (!action.empty() && mSystemAction != nullptr) {
                mSystemAction(action, mSystemActionContext);
                return;
            }
            // 未注入 handler 不得卡住选项：只记一次日志，随后照常提交 core。
            if (!action.empty() && !mSystemActionMissingLogged) {
                printf("VNView: system action %s has no handler; submitting choice\n",
                       action.c_str());
                mSystemActionMissingLogged = true;
            }
            mStage.handle(presentation::StageInput::Advance);
        }
    } else if (mStage.kind() == StepResult::Kind::NeedAdvance) {
        const int timed_delay_ms = mStage.autoAdvanceDelayMs();
        if (!mFastForwarding && mStage.timedAutoDelayInvalid() &&
            mTimedDelayDiag.shouldLog(mStage.nodeId())) {
            printf("VNView: timed node %s has invalid autoDelayMs, falling back to manual\n",
                   mStage.nodeId().c_str());
        }
        if (mFastForwarding) {
            // 每帧推进一批，跨帧累计，不受单次 64 步上限约束。
            // 落点（NeedChoice / Ended / Error）清标志并整页全显；
            // 之后正常走换页检测，落点画面与手动推进一致。
            mStage.skipToChoice(kFastForwardStepsPerFrame);
            if (mStage.kind() != StepResult::Kind::NeedAdvance) {
                mFastForwarding = false;
                mForceRevealAll = true;
            }
        } else if (confirm && !mTypewriter.completed()) {
            // 未全显：A 只全显当前页，不翻页，也不走跳过语义
            revealAllText();
        } else if (confirm) {
            mStage.handle(presentation::StageInput::Advance);
            mTimedElapsed = 0;
        } else if (timed_delay_ms > 0) {
            // timed 节点用原始 ms 累计并逐页推进；生效时完全跳过设置驱动的
            // mPace.shouldAutoAdvance，避免两个计时源叠加。决策为纯函数，
            // 命中后只在这里清一次累计并提交一次 Advance；同节点非末页
            // 下一帧继续累计。
            mTimedElapsed = presentation::AccumulateTimedElapsed(
                mTimedElapsed, ms, timed_delay_ms);
            const bool is_timed = timed_delay_ms > 0;
            const presentation::TimedAdvanceDecision decision =
                presentation::DecideTimedAdvance(
                    is_timed, timed_delay_ms, mTimedElapsed,
                    presentation::TimedAdvanceKind::NeedAdvance,
                    mStage.timedRestoreSuppressed());
            if (decision.commit_advance) {
                mStage.handle(presentation::StageInput::Advance);
                mTimedElapsed = 0;
            }
        } else if (mTypewriter.completed() && mPace.shouldAutoAdvance(ms)) {
            // 非 timed 节点沿用设置驱动自动翻页（只用原始 ms，且全显后生效）
            mStage.handle(presentation::StageInput::Advance);
        }
    }

    // 所有 handle() 分支之后再次同步：捕捉本帧 Advance 造成的同帧换节点，
    // 过渡本帧 alpha 为 0；本帧不再推进时钟，下一帧继续。
    syncNodeVisuals(false);

    // 换页 / 换节点检测；放在输入之后，本帧 Advance 后的新页也能立即 configure
    const std::string node_id = mStage.nodeId();
    const std::size_t page = mStage.page();
    const bool changed = (node_id != mLastNodeId || page != mLastPage);
    if (changed) {
        syncBoundLines();
        mTypewriter.configure(presentation::PageCharCount(
            boundDisplayLines(), page, mStage.pageSize()));
        mLastNodeId = node_id;
        mLastPage = page;
    }
    const StepResult::Kind kind = mStage.kind();
    if (mForceRevealAll ||
        (changed && (kind == StepResult::Kind::NeedChoice ||
                     kind == StepResult::Kind::Ended ||
                     kind == StepResult::Kind::Error))) {
        // SkipToEnd / 读档恢复 / 选项页 / 终态：整页全显（不走逐字推进）
        mTypewriter.revealAll();
        mStage.revealChars(revealedCharIndex());
        mForceRevealAll = false;
    }

    if (mStage.kind() == StepResult::Kind::NeedAdvance && !mTypewriter.completed()) {
        const std::size_t added = mTypewriter.advance(scaled);
        if (added > 0) {
            mStage.revealChars(revealedCharIndex());
        }
    }
}

std::size_t VnView::revealedCharIndex() const {
    return presentation::PageCharOffset(mStage.displayLines(), mStage.page(),
                                        mStage.pageSize()) +
           mTypewriter.revealed;
}

void VnView::revealAllText() {
    mTypewriter.revealAll();
    // 用本页末全局序号触发 at_char：只覆盖本页，不会补播后续页 cue
    mStage.revealChars(revealedCharIndex());
    // 读档恢复在 update 之外换节点/页；同步基线，避免下一帧 configure 清掉全显
    mLastNodeId = mStage.nodeId();
    mLastPage = mStage.page();
}

bool VnView::onAfterRestore(const StepResult &step) {
    // 顺序由本方法保证：Stage 先切到恢复节点，再全显并抑制背景过渡（M6 R6）
    const bool ok = mStage.onAfterRestore(step);
    if (!ok) {
        return false;
    }
    mFade.reset();
    mFadeFromAssetId.clear();
    mBackgroundAssetId = mStage.presentation().background_asset_id;
    // 恢复静默：不重播闪光、不启动贴图淡入、不继承定时累计；
    // 把视觉基线设为当前节点，后续 syncNodeVisuals 不会重新装配队列。
    mFlashQueue.clear();
    mMapFade.reset();
    mMapFadeAssetId.clear();
    mTimedElapsed = 0;
    mLastVisualNodeId = mStage.nodeId();
    mLastMapFallbackNodeId.clear();
    mSystemActionMissingLogged = false;
    // 恢复页由行游标定位，打字机必须先按该页重配，再全显；否则下一帧
    // update() 会用旧页的基线重新 configure，把全显状态清掉。
    syncBoundLines();
    mTypewriter.configure(presentation::PageCharCount(
        boundDisplayLines(), mStage.page(), mStage.pageSize()));
    mLastNodeId = mStage.nodeId();
    mLastPage = mStage.page();
    revealAllText();
    return true;
}

void VnView::syncNodeVisuals(bool force) {
    const std::string node = mStage.nodeId();
    if (!force && node == mLastVisualNodeId) {
        return;
    }
    mLastVisualNodeId = node;
    // 换节点：定时累计重新开始（页内翻页不重置，逐页自动推进）
    mTimedElapsed = 0;
    if (node != mUnknownEffectLogNodeId) {
        mUnknownEffectLogNodeId = node;
        mUnknownEffectTypesLogged.clear();
    }

    // 闪光装配独立于背景过渡：必须早于 background.present 的提前返回，
    // 否则 SGGG 这类"仅闪光、无背景"节点永远不会装配。
    // 装配决策在纯函数里完成；这里仅按节点 + type 记录未知类型日志。
    const std::vector<presentation::ScreenEffectSpec> &effects =
        mStage.presentation().screen_effects;
    mFlashQueue.assemble(effects);
    for (std::size_t i = 0; i < effects.size(); ++i) {
        if (!presentation::ShouldRenderFlash(effects[i].type) &&
            mUnknownEffectTypesLogged.insert(effects[i].type).second) {
            printf("VNView: ignore unknown screen effect type: %s\n",
                   effects[i].type.c_str());
        }
    }
    // 贴图淡入同样在换节点时（而非 renderChoices 每帧）启动。
    mMapFade.reset();
    mMapFadeAssetId.clear();
    const presentation::ContentView &content = mStage.content();
    if (presentation::ShouldStartMapFade(content, mStage.choices().size())) {
        mMapFadeAssetId = content.menu_map.map_asset_id;
        mMapFade.begin(presentation::FadeKind::FadeIn, content.menu_map.fade_ms);
    }

    const presentation::SceneView &scene = content.scene;
    if (!scene.background.present) {
        return;
    }
    const std::string &next = scene.background.asset_id;
    const std::string prev = mBackgroundAssetId;
    mBackgroundAssetId = next;
    const presentation::TransitionSpec &transition = scene.background.transition;
    if (!presentation::shouldStartFade(prev, next, transition.present)) {
        mFade.reset();
        return;
    }
    mFadeFromAssetId = prev;
    const presentation::FadeKind kind = presentation::parseFadeKind(transition.type);
    if (kind == presentation::FadeKind::None) {
        // 未知类型瞬切：保持 reset 状态，alpha 明确为 255
        printf("VNView: unknown background transition type: %s\n", transition.type.c_str());
        mFade.reset();
        return;
    }
    mFade.begin(kind, transition.duration_ms);
}

void VnView::render() {
    // 清屏底色可配：FadeIn / 静态背景用 transition.color（非法/空串回退固定色）；
    // CrossFade 不消费它，固定用框架底色（两图交叉覆盖全屏）。
    const presentation::TransitionSpec &transition =
        mStage.content().scene.background.transition;
    const presentation::RgbColor clear =
        presentation::FadeClearColor(transition.type, transition.color);
    SDL_SetRenderDrawColor(mRen, clear.r, clear.g, clear.b, 255);
    SDL_RenderClear(mRen);

    if (mStage.kind() == StepResult::Kind::Error) {
        renderError();
        return;
    }
    renderBackground();
    renderCg();
    renderCharacters();
    renderDialogueBox();
    renderNameplate();
    renderBody();
    renderChoices();
    // 闪光盖住画面元素，但调试 HUD 始终可见
    renderFlash();
    renderHud();
    renderSystemMenu();
    if (mStage.kind() == StepResult::Kind::Ended) {
        renderEnding();
    }
}

SDL_Texture *VnView::textureForAsset(const std::string &asset_id, const char *kind) {
    if (asset_id.empty()) {
        return nullptr;
    }
    // 负缓存：失败过的 assetId 只尝试一次，后续帧静默跳过绘制（不崩溃、不阻断正文）
    if (mFailedAssets.find(asset_id) != mFailedAssets.end()) {
        return nullptr;
    }
    std::map<std::string, SDL_Texture *>::iterator it = mTextures.find(asset_id);
    if (it != mTextures.end()) {
        return it->second;
    }
    if (mResolveAsset == nullptr) {
        mFailedAssets.insert(asset_id);
        printf("VNView: %s resolver missing asset=%s\n", kind, asset_id.c_str());
        return nullptr;
    }
    const std::string path = mResolveAsset(asset_id, mResolveContext);
    if (path.empty()) {
        mFailedAssets.insert(asset_id);
        printf("VNView: %s asset not found: %s\n", kind, asset_id.c_str());
        return nullptr;
    }
    SDL_Texture *tex = loadTexture(mRen, path.c_str());
    if (tex == nullptr) {
        mFailedAssets.insert(asset_id);
        printf("VNView: %s load failed: %s\n", kind, path.c_str());
        return nullptr;
    }
    return mTextures.insert(std::make_pair(asset_id, tex)).first->second;
}

void VnView::drawWithAlpha(SDL_Texture *tex, int alpha) {
    drawWithAlpha(tex, nullptr, nullptr, alpha);
}

void VnView::drawWithAlpha(SDL_Texture *tex, const SDL_Rect *src, const SDL_Rect *dst,
                           int alpha) {
    SDL_BlendMode old_blend = SDL_BLENDMODE_NONE;
    Uint8 old_alpha = 255;
    SDL_GetTextureBlendMode(tex, &old_blend);
    SDL_GetTextureAlphaMod(tex, &old_alpha);
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    SDL_SetTextureAlphaMod(tex, static_cast<Uint8>(alpha));
    SDL_RenderCopyEx(mRen, tex, src, dst, 0, nullptr, SDL_FLIP_NONE);
    // 恢复原有状态，避免污染后续静态背景 / 立绘 dimmed 绘制
    SDL_SetTextureBlendMode(tex, old_blend);
    SDL_SetTextureAlphaMod(tex, old_alpha);
}

void VnView::renderBackground() {
    const std::string &asset_id = mStage.presentation().background_asset_id;
    if (mFade.active()) {
        // FadeIn 的底色就是 render() 开头按 transition.color 设好的清屏色；
        // CrossFade 只交叉两图，不从底色淡入。
        // FadeThrough 前半只画旧图淡出、后半只画新图淡入，底色同为 FadeClearColor 解析色（含回退）。
        if (mFade.kind() == presentation::FadeKind::FadeThrough) {
            const int a = mFade.throughAlpha();
            if (mFade.isThroughOutPhase()) {
                SDL_Texture *from = textureForAsset(mFadeFromAssetId, "background");
                if (from != nullptr) {
                    drawWithAlpha(from, a);
                }
            } else {
                SDL_Texture *tex = textureForAsset(asset_id, "background");
                if (tex != nullptr) {
                    drawWithAlpha(tex, a);
                }
            }
            return;
        }
        const int a = mFade.alpha();
        if (mFade.kind() == presentation::FadeKind::CrossFade) {
            SDL_Texture *from = textureForAsset(mFadeFromAssetId, "background");
            if (from != nullptr) {
                drawWithAlpha(from, 255 - a);
            }
        }
        SDL_Texture *tex = textureForAsset(asset_id, "background");
        if (tex != nullptr) {
            drawWithAlpha(tex, a);
        }
        return;
    }
    // 静态背景铺满屏幕；缩放/过渡不属于 M3
    SDL_Texture *tex = textureForAsset(asset_id, "background");
    if (tex != nullptr) {
        SDL_RenderCopyEx(mRen, tex, nullptr, nullptr, 0, nullptr, SDL_FLIP_NONE);
    }
}

void VnView::renderCg() {
    SDL_Texture *tex = textureForAsset(mStage.presentation().cg_asset_id, "cg");
    if (tex != nullptr) {
        SDL_RenderCopyEx(mRen, tex, nullptr, nullptr, 0, nullptr, SDL_FLIP_NONE);
    }
}

void VnView::renderCharacters() {
    const std::vector<presentation::CharacterSpec> &specs =
        mStage.presentation().characters;
    if (specs.empty()) {
        return;
    }
    // 按 (z, slot) 排序保证确定性；快照本身已按 slot 去重，无需再做 map 去重。
    std::vector<presentation::CharacterSpec> ordered(specs);
    std::stable_sort(ordered.begin(), ordered.end(), presentation::characterLess);

    for (std::size_t ci = 0; ci < ordered.size(); ++ci) {
        const presentation::CharacterSpec &spec = ordered[ci];
        const bool layered = !spec.layers.empty() || spec.transform_present;
        if (!layered) {
            // 旧路径：appearanceId 优先，等比缩放到 720 高、水平居中、底部对齐。
            const std::string &asset_id = spec.appearance_id.empty()
                                              ? spec.actor_id
                                              : spec.appearance_id;
            SDL_Texture *tex = textureForAsset(asset_id, "character");
            if (tex == nullptr) {
                continue;
            }
            int w = 0;
            int h = 0;
            if (SDL_QueryTexture(tex, nullptr, nullptr, &w, &h) < 0 || h <= 0) {
                continue;
            }
            const int dst_h = kScreenH;
            const int dst_w =
                static_cast<int>((static_cast<long long>(w) * kScreenH) / h);
            SDL_Rect dst = {(kScreenW - dst_w) / 2, kScreenH - dst_h, dst_w, dst_h};
            if (spec.dimmed) {
                SDL_SetTextureAlphaMod(tex, 128);
            }
            SDL_RenderCopyEx(mRen, tex, nullptr, &dst, 0, nullptr, SDL_FLIP_NONE);
            if (spec.dimmed) {
                SDL_SetTextureAlphaMod(tex, 255);
            }
            continue;
        }

        // 新路径：逐层绘制，数组顺序即层序（后者覆盖前者）。
        if (spec.layers.empty()) {
            // 仅角色级变换、无 layers：合成一个虚拟层，assetId 沿用旧优先级。
            const std::string asset_id = spec.appearance_id.empty()
                                             ? spec.actor_id
                                             : spec.appearance_id;
            drawCharacterLayer(asset_id, spec.x, spec.y, spec.scale, spec.anchor,
                               spec.dimmed);
        } else {
            for (std::size_t li = 0; li < spec.layers.size(); ++li) {
                const presentation::CharacterLayerSpec &layer = spec.layers[li];
                if (layer.asset_id.empty()) {
                    continue;
                }
                const double x = layer.transform_present ? layer.x : spec.x;
                const double y = layer.transform_present ? layer.y : spec.y;
                const double scale =
                    layer.transform_present ? layer.scale : spec.scale;
                const presentation::Anchor anchor =
                    layer.transform_present ? layer.anchor : spec.anchor;
                drawCharacterLayer(layer.asset_id, x, y, scale, anchor, spec.dimmed);
            }
        }
    }
}

void VnView::drawCharacterLayer(const std::string &asset_id, double x, double y,
                                double scale, presentation::Anchor anchor,
                                bool dimmed) {
    SDL_Texture *tex = textureForAsset(asset_id, "character");
    if (tex == nullptr) {
        return;
    }
    int w = 0;
    int h = 0;
    if (SDL_QueryTexture(tex, nullptr, nullptr, &w, &h) < 0 || h <= 0) {
        return;
    }
    const presentation::Rect rect =
        presentation::layerRect(w, h, x, y, scale, anchor, kScreenW, kScreenH);
    if (rect.w <= 0 || rect.h <= 0) {
        return;
    }
    const SDL_Rect dst = {rect.x, rect.y, rect.w, rect.h};
    if (dimmed) {
        SDL_SetTextureAlphaMod(tex, 128);
    }
    SDL_RenderCopyEx(mRen, tex, nullptr, &dst, 0, nullptr, SDL_FLIP_NONE);
    if (dimmed) {
        SDL_SetTextureAlphaMod(tex, 255);
    }
}

void VnView::renderDialogueBox() {
    if (!mDialogueBox.enabled) {
        return;
    }
    // LOGO / 菜单等无正文节点不画底框：gate 必须早于任何绘制状态改动。
    const presentation::ContentView &content = mStage.content();
    if (content.dialogue.text.empty()) {
        return;
    }
    // 保存/恢复 blend 与 draw color，避免污染后续正文 / 选项 / HUD 绘制。
    SDL_BlendMode old_blend = SDL_BLENDMODE_NONE;
    Uint8 old_r = 255, old_g = 255, old_b = 255, old_a = 255;
    SDL_GetRenderDrawBlendMode(mRen, &old_blend);
    SDL_GetRenderDrawColor(mRen, &old_r, &old_g, &old_b, &old_a);
    SDL_SetRenderDrawBlendMode(mRen, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(mRen, static_cast<Uint8>(mDialogueBox.color.r),
                           static_cast<Uint8>(mDialogueBox.color.g),
                           static_cast<Uint8>(mDialogueBox.color.b),
                           static_cast<Uint8>(mDialogueBox.alpha));
    const SDL_Rect box = {mDialogueBox.x, mDialogueBox.y, mDialogueBox.w,
                          mDialogueBox.h};
    SDL_RenderFillRect(mRen, &box);
    SDL_SetRenderDrawBlendMode(mRen, old_blend);
    SDL_SetRenderDrawColor(mRen, old_r, old_g, old_b, old_a);
}

bool VnView::nameplateActive() const {
    if (!mNameplate.enabled) {
        return false;
    }
    // 叙述节点 / 终态节点没有说话人，或无正文：不得画悬空名牌，也不顺延正文。
    if (mStage.content().dialogue.speaker.empty()) {
        return false;
    }
    if (mStage.content().dialogue.text.empty()) {
        return false;
    }
    const StepResult::Kind kind = mStage.kind();
    return kind != StepResult::Kind::Error && kind != StepResult::Kind::Ended;
}

void VnView::renderNameplate() {
    if (!nameplateActive()) {
        return;
    }
    // 名牌 = 正文首行：同字体 mFont、同颜色 kBodyColor、同正文起点；
    // 不画独立色块，也不保存/恢复 blend 状态。说话人字符串原样绘制：
    // 不剥 【】、不归一化空格、不折行、不裁剪；整串可见。
    const int text_x = mDialogueBox.enabled ? mDialogueBox.text_x : kTextX;
    const int text_y = mDialogueBox.enabled ? mDialogueBox.text_y : kBodyTop;
    drawText(mRen, mFont, mStage.content().dialogue.speaker.c_str(),
             text_x, text_y, kBodyColor);
}

void VnView::renderBody() {
    // 页大小以 Stage 状态为准，绘制起点不复制 Stage 的分页规则
    const size_t page_size = mStage.pageSize();
    const size_t start = mStage.page() * page_size;
    const SDL_Color body = {234, 238, 248, 255};
    const std::vector<std::string> &lines = boundDisplayLines();
    // 页内 revealed 必须换成全局序号再截断，否则多页时会取错前缀
    const std::vector<std::string> visible =
        presentation::VisiblePrefix(lines, revealedCharIndex());
    // 未配置时保持旧起点与行距；配置后文字区/行高完全由布局决定。
    const int text_x = mDialogueBox.enabled ? mDialogueBox.text_x : kTextX;
    const int line_h = mDialogueBox.enabled ? mDialogueBox.line_height : kLineH;
    int y = mDialogueBox.enabled ? mDialogueBox.text_y : kBodyTop;
    // 名牌即正文首行：有有效名牌时正文从下一行开始；无名牌时起点逐像素不变。
    if (nameplateActive()) {
        y += line_h;
    }
    for (size_t i = 0; i < page_size; ++i) {
        const size_t index = start + i;
        if (index >= lines.size() || index >= visible.size()) {
            break;
        }
        if (!visible[index].empty()) {
            drawText(mRen, mFont, visible[index].c_str(), text_x, y, body);
        }
        y += line_h;
    }
}

void VnView::renderChoices() {
    const std::vector<ChoiceView> &choices = mStage.choices();
    if (mStage.kind() != StepResult::Kind::NeedChoice || choices.empty()) {
        return;
    }

    // 取值只来自 Stage::content()；core 的 ChoiceView 仍提供 label / 可选性。
    const presentation::ContentView &content = mStage.content();
    const std::string node_id = mStage.nodeId();
    const std::string &style = content.interaction.choice_style;
    const bool wants_map = content.menu_map.present &&
                           (style == "map" || style == "hotspot_map");
    SDL_Texture *map_texture = nullptr;
    if (wants_map && !content.menu_map.map_asset_id.empty() &&
        content.menu_map.items.size() == choices.size()) {
        map_texture = textureForAsset(content.menu_map.map_asset_id, "menu map");
    }
    const bool use_map = presentation::UseMapChoiceRendering(mStage.content(), choices.size(),
                                                              map_texture != nullptr);
    if (use_map) {
        // 底图与焦点图共用同一 alpha；label 在其后绘制，不受淡入影响。
        const int map_alpha = (mMapFadeAssetId == content.menu_map.map_asset_id)
                                  ? mMapFade.alpha()
                                  : 255;
        // 底图铺满输出；焦点图是全屏源图，只按当前项 rect 裁切一块到目标位置。
        drawWithAlpha(map_texture, map_alpha);
        SDL_Texture *focus = content.menu_map.focus_asset_id.empty()
                                 ? nullptr
                                 : textureForAsset(content.menu_map.focus_asset_id,
                                                   "menu focus");
        const size_t current = static_cast<size_t>(mStage.choiceIndex());
        for (size_t i = 0; i < choices.size(); ++i) {
            const std::vector<int> &raw = content.menu_map.items[i].rect;
            const presentation::ChoiceRect mapped =
                presentation::MapRectToScreen(raw, kScreenW, kScreenH);
            if (focus != nullptr && i == current && mapped.w > 0 && mapped.h > 0) {
                SDL_Rect src = {0, 0, 0, 0};
                if (raw.size() == 5) {
                    src = SDL_Rect{raw[1], raw[2], raw[3] - raw[1], raw[4] - raw[2]};
                } else if (raw.size() == 4) {
                    src = SDL_Rect{raw[0], raw[1], raw[2], raw[3]};
                }
                src.x = std::max(0, std::min(src.x, kMapSourceW));
                src.y = std::max(0, std::min(src.y, kMapSourceH));
                src.w = std::max(0, std::min(src.w, kMapSourceW - src.x));
                src.h = std::max(0, std::min(src.h, kMapSourceH - src.y));
                if (src.w > 0 && src.h > 0) {
                    SDL_Rect dst = {mapped.x, mapped.y, mapped.w, mapped.h};
                    drawWithAlpha(focus, &src, &dst, map_alpha);
                }
            }
            const ChoiceView &view = choices[i];
            if (mapped.w <= 0 || mapped.h <= 0) {
                continue;
            }
            std::string label = boundLabel(view.label);
            if (!view.selectable && !view.locked_hint.empty()) {
                label += "（" + view.locked_hint + "）";
            }
            // 底图自带按钮文字时作者设 showChoiceLabels=false 关闭叠加；
            // 空 label 也不绘制（纯函数判定，便于 host 单测覆盖）。
            if (!presentation::ShowMapChoiceLabel(content, label)) {
                continue;
            }
            SDL_Color color = view.selectable
                                  ? SDL_Color{236, 240, 252, 255}
                                  : SDL_Color{120, 126, 140, 255};
            int text_w = 0;
            int text_h = 0;
            TTF_SizeUTF8(mFont, label.c_str(), &text_w, &text_h);
            const int x = mapped.x + std::max(0, (mapped.w - text_w) / 2);
            const int y = mapped.y + std::max(0, (mapped.h - text_h) / 2);
            drawText(mRen, mFont, label.c_str(), x, y, color);
        }
        return;
    }
    // renderChoices 每帧调用：回退日志按节点节流，回退绘制本身仍走原 list 路径。
    if (wants_map && mLastMapFallbackNodeId != node_id) {
        printf("VNView: map choices unavailable (style=%s items=%zu choices=%zu) -> list\n",
               style.c_str(), content.menu_map.items.size(), choices.size());
        mLastMapFallbackNodeId = node_id;
    }

    const int n = static_cast<int>(choices.size());
    const int panel_h = n * kChoiceRowH + kChoicePadY * 2;
    // 配置对话框时选项面板移到正文上方，避免覆盖 NeedChoice 的正文；
    // 名牌即正文首行、与正文同起点，故只需避开正文起点，无需额外保留区。
    // 未配置时保持旧的底部布局，老包逐像素不变。
    const int panel_y =
        mDialogueBox.enabled
            ? presentation::ChoicePanelY(mDialogueBox.text_y, panel_h, kScreenH)
            : kScreenH - kChoiceBottom - panel_h;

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
        label += boundLabel(view.label);
        if (!view.selectable && !view.locked_hint.empty()) {
            label += "  （" + view.locked_hint + "）";
        }
        drawText(mRen, mFont, label.c_str(), kTextX, y, color);
        y += kChoiceRowH;
    }
}

void VnView::renderFlash() {
    if (mFlashQueue.empty()) {
        return;
    }
    const presentation::FlashCue &cue = mFlashQueue.front();
    const int alpha = mFlashQueue.frontAlpha();
    if (alpha <= 0) {
        return;
    }
    // 保存/恢复 blend mode 与 draw color，避免污染后续 HUD / 结局层绘制
    SDL_BlendMode old_blend = SDL_BLENDMODE_NONE;
    Uint8 old_r = 255, old_g = 255, old_b = 255, old_a = 255;
    SDL_GetRenderDrawBlendMode(mRen, &old_blend);
    SDL_GetRenderDrawColor(mRen, &old_r, &old_g, &old_b, &old_a);
    SDL_SetRenderDrawBlendMode(mRen, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(mRen, static_cast<Uint8>(cue.color.r),
                           static_cast<Uint8>(cue.color.g),
                           static_cast<Uint8>(cue.color.b),
                           static_cast<Uint8>(alpha));
    SDL_RenderFillRect(mRen, nullptr);
    SDL_SetRenderDrawBlendMode(mRen, old_blend);
    SDL_SetRenderDrawColor(mRen, old_r, old_g, old_b, old_a);
}

void VnView::renderHud() {
    const SDL_Color dim = {120, 132, 160, 255};

    // 左：节点 id 与页码。页数巨大本身就是节点粒度问题的可见证据
    char left[256];
    snprintf(left, sizeof(left), "%s  %zu/%zu", mStage.nodeId().c_str(),
             mStage.page() + 1, mStage.pageCount());
    drawText(mRen, mFont, left, kTextX, kHudY, dim);
}

void VnView::renderSystemMenu() {
    // Closed 必须早退且不得改动任何绘制状态：菜单关闭时逐像素保持原画面。
    if (mMenuPage == presentation::MenuPage::Closed) {
        return;
    }
    // 覆盖层排版按 1280×720 取常数（真机可调）；只在本函数内用，不新增成员状态。
    const int panel_w = 640;
    const int panel_h = 480;
    const SDL_Rect panel = {(kScreenW - panel_w) / 2, (kScreenH - panel_h) / 2,
                            panel_w, panel_h};
    const int text_x = panel.x + 40;
    const int row_h = 48;
    int row_y = panel.y + 88;
    const SDL_Color highlight = {255, 225, 120, 255};

    // 与 renderDialogueBox / renderFlash 同形：保存 blend + draw color，收尾恢复。
    SDL_BlendMode old_blend = SDL_BLENDMODE_NONE;
    Uint8 old_r = 255, old_g = 255, old_b = 255, old_a = 255;
    SDL_GetRenderDrawBlendMode(mRen, &old_blend);
    SDL_GetRenderDrawColor(mRen, &old_r, &old_g, &old_b, &old_a);
    SDL_SetRenderDrawBlendMode(mRen, SDL_BLENDMODE_BLEND);

    // 全屏暗化遮罩（alpha≈160）+ 居中面板与描边
    const SDL_Rect shade = {0, 0, kScreenW, kScreenH};
    SDL_SetRenderDrawColor(mRen, 8, 10, 18, 160);
    SDL_RenderFillRect(mRen, &shade);
    SDL_SetRenderDrawColor(mRen, 24, 28, 46, 236);
    SDL_RenderFillRect(mRen, &panel);
    SDL_SetRenderDrawColor(mRen, 110, 150, 210, 220);
    SDL_RenderDrawRect(mRen, &panel);

    // 行绘制共用一处：光标项加三角标记并换高亮色，其余用正文色 kBodyColor。
    auto drawRow = [this, text_x, row_h, &row_y, highlight](const std::string &label,
                                                            bool selected) {
        const std::string text = selected ? std::string("\xE2\x96\xB6 ") + label
                                          : std::string("   ") + label;
        drawText(mRen, mFont, text.c_str(), text_x, row_y,
                 selected ? highlight : kBodyColor);
        row_y += row_h;
    };

    // 故事线页标题来自包配置（空则用默认）；其余页仍显示系统菜单标题。
    const char *page_title = mMenuTitle.c_str();
    if (mMenuPage == presentation::MenuPage::Storyline) {
        page_title = mStoryline.title.empty() ? kDefaultStorylineTitle
                                              : mStoryline.title.c_str();
    }
    drawText(mRen, mFont, page_title, text_x, panel.y + 28, kBodyColor);

    switch (mMenuPage) {
        case presentation::MenuPage::Main:
            for (std::size_t i = 0; i < mMenuItems.size(); ++i) {
                drawRow(mMenuItems[i].label, i == mMenuCursor);
            }
            break;
        case presentation::MenuPage::Save:
        case presentation::MenuPage::Load:
            for (int slot = 0; slot < 3; ++slot) {
                // 回调可为空（T6 才注入真实实现）：为空时显示破折号，绝不解引用。
                std::string status = "\xE2\x80\x94"; // "—"
                if (mSlotStatus != nullptr) {
                    status = mSlotStatus(slot, mSlotStatusContext);
                }
                drawRow("槽 " + std::to_string(slot) + ": " + status,
                        static_cast<std::size_t>(slot) == mMenuCursor);
            }
            break;
        case presentation::MenuPage::Settings:
            // 值格式：速度 0..3、音量 0..100 原样；auto_advance 用 开/关 显示。
            drawRow("文字速度: " + std::to_string(mMenuSettings.text_speed),
                    mMenuSettingsCursor == 0);
            drawRow("BGM音量: " + std::to_string(mMenuSettings.bgm_volume),
                    mMenuSettingsCursor == 1);
            drawRow("SE音量: " + std::to_string(mMenuSettings.se_volume),
                    mMenuSettingsCursor == 2);
            drawRow(std::string("自动推进: ") +
                        (mMenuSettings.auto_advance ? "开" : "关"),
                    mMenuSettingsCursor == 3);
            break;
        case presentation::MenuPage::Storyline: {
            // 已注入时直接用 set* 预计算的布局；未注入 / 空配置走纯函数兜底。
            std::vector<presentation::StorylineNodeBox> fresh_nodes;
            std::vector<std::pair<size_t, size_t> > fresh_links;
            const bool use_precomputed =
                mStoryline.present && !mStoryline.nodes.empty();
            if (!use_precomputed) {
                presentation::LayoutStoryline(mStoryline, mReadNodes,
                                              fresh_nodes, fresh_links);
            }
            const std::vector<presentation::StorylineNodeBox> &nodes =
                use_precomputed ? mStorylineNodes : fresh_nodes;
            const std::vector<std::pair<size_t, size_t> > &links =
                use_precomputed ? mStorylineLinks : fresh_links;
            if (nodes.empty()) {
                drawText(mRen, mFont, "（未配置故事线）", text_x, row_y, kBodyColor);
                break;
            }

            // 纯函数输出的是 1280×720 像素坐标；等比压进面板绘图区。
            const int graph_x = text_x;
            const int graph_y = panel.y + 88;
            const int graph_w = panel.w - 80;
            const int graph_h = panel.h - 120;
            auto toPanelX = [graph_x, graph_w](int x) {
                return graph_x + static_cast<int>(
                    static_cast<long long>(x) * graph_w / kScreenW);
            };
            auto toPanelY = [graph_y, graph_h](int y) {
                return graph_y + static_cast<int>(
                    static_cast<long long>(y) * graph_h / kScreenH);
            };
            auto toPanelW = [graph_w](int w) {
                const int mapped = static_cast<int>(
                    static_cast<long long>(w) * graph_w / kScreenW);
                return mapped < 1 ? 1 : mapped;
            };
            auto toPanelH = [graph_h](int h) {
                const int mapped = static_cast<int>(
                    static_cast<long long>(h) * graph_h / kScreenH);
                return mapped < 1 ? 1 : mapped;
            };

            // 连线先画：暗色细线，节点框随后覆盖端点。
            SDL_SetRenderDrawColor(mRen, 88, 102, 132, 180);
            auto drawLink = [this, &nodes, &toPanelX, &toPanelY](size_t from,
                                                                 size_t to) {
                if (from >= nodes.size() || to >= nodes.size()) {
                    return;
                }
                int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
                presentation::LinkEndpoints(nodes[from], nodes[to], x1, y1, x2, y2);
                SDL_RenderDrawLine(mRen, toPanelX(x1), toPanelY(y1),
                                   toPanelX(x2), toPanelY(y2));
            };
            for (size_t i = 0; i < links.size(); ++i) {
                drawLink(links[i].first, links[i].second);
            }

            // 已读节点亮边框 + "[已读]"，未读节点暗边框 + "[未读]"：不只靠颜色区分。
            for (size_t i = 0; i < nodes.size(); ++i) {
                const presentation::StorylineNodeBox &box = nodes[i];
                const SDL_Rect rect = {toPanelX(box.x), toPanelY(box.y),
                                       toPanelW(box.w), toPanelH(box.h)};
                const SDL_Color fill = box.read ? SDL_Color{58, 66, 96, 230}
                                                : SDL_Color{28, 32, 48, 220};
                const SDL_Color border = box.read ? SDL_Color{255, 225, 120, 255}
                                                  : SDL_Color{96, 108, 136, 210};
                SDL_SetRenderDrawColor(mRen, fill.r, fill.g, fill.b, fill.a);
                SDL_RenderFillRect(mRen, &rect);
                SDL_SetRenderDrawColor(mRen, border.r, border.g, border.b, border.a);
                SDL_RenderDrawRect(mRen, &rect);
                const std::string label =
                    std::string(box.read ? "[已读] " : "[未读] ") + box.label;
                drawText(mRen, mFont, label.c_str(), rect.x + 6, rect.y + 6,
                         box.read ? highlight : kBodyColor);
            }
            break;
        }
        case presentation::MenuPage::Closed:
            break; // 上方已早退，这里只为覆盖全部枚举值。
    }

    SDL_SetRenderDrawBlendMode(mRen, old_blend);
    SDL_SetRenderDrawColor(mRen, old_r, old_g, old_b, old_a);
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
