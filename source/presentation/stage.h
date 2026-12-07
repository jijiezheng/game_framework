// stage.h —— 平台无关的表现层 Stage：承载核心推进结果与视图状态
//
// 只依赖 core 与 presentation/content.h、presentation/cue.h，不依赖 SDL / libnx。
// 文本测宽与音效播放都通过回调注入，宿主可在没有字体/音频后端的情况下驱动 Stage。
// load 把 Session.graph 指向外部 Graph：调用方必须保证 Graph 活得比 Stage 久。
#pragma once
#include "core/graph.h"
#include "core/machine.h"
#include "core/types.h"
#include "presentation/block_lines.h"
#include "presentation/content.h"
#include "presentation/cue.h"

#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <string>
#include <vector>

// 核心类型目前位于全局命名空间；这里提供 core:: 别名，使宿主接线与契约命名一致。
// 不修改 core/ 文件，也不引入任何平台头。
namespace core {
using ::DiagnosticBus;
}

namespace presentation {

enum class StageInput { Advance, SkipToEnd, ChoiceUp, ChoiceDown, Dismiss };

typedef int (*MeasureTextFn)(const std::string &text, void *context); // 返回像素宽度
typedef void (*PlayBgmFn)(const std::string &asset_id, bool play, int fade_ms, bool loop,
                          void *context);
typedef void (*PlayVoiceFn)(const std::string &asset_id,
                            bool interrupt_previous, void *context);

struct StageLayout {
    int text_width;         // 默认 1140
    int body_lines;         // 默认 14
    int choice_body_lines;  // 默认 5

    StageLayout() : text_width(1140), body_lines(14), choice_body_lines(5) {}
    StageLayout(int width, int body, int choice)
        : text_width(width), body_lines(body), choice_body_lines(choice) {}
};

// 跨节点累积的演出快照：持续字段声明即更新、未声明即保持；
// 一次性字段每个节点先清空再按本节点 content 填充。
struct StagePresentation {
    std::string background_asset_id;   // 空 = 无背景
    std::string cg_asset_id;           // 空 = 无 CG
    std::vector<CharacterSpec> characters;
    bool bgm_active;                   // 默认 false
    std::string bgm_asset_id;
    int bgm_fade_ms;                   // 默认 0
    bool bgm_loop;                     // 默认 true
    TitleCardSpec title_card;          // 当前节点一次性
    VideoSpec video;                   // 当前节点一次性
    VoiceSpec voice;                   // 当前节点一次性
    std::vector<ScreenEffectSpec> screen_effects; // 当前节点一次性
    std::string node_id;
    StagePresentation()
        : bgm_active(false), bgm_fade_ms(0), bgm_loop(true) {}
};

namespace detail {

inline const char *StatusName(Status status) {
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

// UTF-8 前导字节决定一个字符的字节数；非法前导按单字节处理
inline std::size_t Utf8CharBytes(unsigned char lead) {
    if (lead < 0x80) {
        return 1;
    }
    if ((lead & 0xE0) == 0xC0) {
        return 2;
    }
    if ((lead & 0xF0) == 0xE0) {
        return 3;
    }
    if ((lead & 0xF8) == 0xF0) {
        return 4;
    }
    return 1;
}

// 把 context 里的 Number 安全转成行下标：NaN/inf/负数/溢出一律拒绝，
// 调用方据此回退到 0；避免直接 static_cast 造成未定义行为。
inline bool NumberToLineIndex(double value, std::size_t &out) {
    if (!(value >= 0.0) || !std::isfinite(value) ||
        !(value < static_cast<double>(std::numeric_limits<std::size_t>::max()))) {
        return false;
    }
    out = static_cast<std::size_t>(value);
    return true;
}

} // namespace detail

// 行游标在 State.context 中的表现层私有键（字面量只允许出现在本头文件）
inline const char *LineCursorNodeKey() {
    return "vn.line_node_id";
}
inline const char *LineCursorIndexKey() {
    return "vn.line_cursor";
}

class Stage {
public:
    Stage(const StageLayout &layout, MeasureTextFn measure, void *measure_context,
          PlaySeFn play, void *play_context,
          PlayBgmFn play_bgm = nullptr, void *bgm_context = nullptr,
          PlayVoiceFn play_voice = nullptr, void *voice_context = nullptr,
          StopSeFn stop_se = nullptr, void *stop_context = nullptr)
        : mLayout(layout),
          mMeasure(measure),
          mMeasureContext(measure_context),
          mPlay(play),
          mPlayContext(play_context),
          mPlayBgm(play_bgm),
          mBgmContext(bgm_context),
          mPlayVoice(play_voice),
          mVoiceContext(voice_context),
          mStopSe(stop_se),
          mStopContext(stop_context),
          mTimedRestoreSuppressed(false),
          mSession(),
          mStep(),
          mContent(),
          mPresentation(),
          mCues(),
          mDisplay(),
          mLineStarts(),
          mPage(0),
          mPageSize(layout.body_lines),
          mChoiceIndex(0),
          mFinished(false),
          mError() {
    }

    // 非推进挂载：只接管会话并重置视图状态，不推进核心、不调用任何播放回调。
    // Graph 必须活得比 Stage 久（Stage 持有指向它的裸指针）。
    void attach(const Graph &graph) {
        mSession = Session();
        mSession.graph = &graph;
        mSession.diag = nullptr;
        mSession.silent_steps = 0;
        mSession.max_silent_steps = 64;
        mSession.suspend_kind = SuspendKind::None;

        mCues = TypewriterCueDispatcher();
        mContent = ContentView();
        mPresentation = StagePresentation();
        mDisplay.clear();
        mLineStarts.clear();
        mPage = 0;
        mPageSize = mLayout.body_lines;
        mChoiceIndex = 0;
        mFinished = false;
        mError.clear();
    }

    // 记住总线供 load() 在 attach() 重置后重绑；立即生效供 restore 路径。
    // attach 的置空语义保持不变。
    void setDiagnosticBus(core::DiagnosticBus *bus) {
        mPendingBus = bus;
        mSession.diag = bus;
    }

    bool load(const Graph &graph) {
        attach(graph);
        // attach() 冻结语义会清空 mSession.diag；用宿主记住的总线重绑，
        // 确保首个节点的 node_entered 也能被 collector 捕获。
        mSession.diag = mPendingBus;
        return applyStep(StepUntilSuspendOrEnd(mSession));
    }

    // 静默推进到下一个 NeedChoice / Ended / Error，返回实际推进节点数。
    // 与 applyStep 更新同一批表现层状态，但不触发 SE / 语音 / BGM / 行 cue；
    // 落点 BGM 由调用方按 presentation() 快照重设。
    int skipToChoice(int max_steps) {
        if (max_steps <= 0) {
            return 0;
        }
        int steps = 0;
        while (mStep.kind == StepResult::Kind::NeedAdvance && steps < max_steps) {
            const StepResult step = SubmitAdvance(mSession);
            if (step.kind == StepResult::Kind::Error) {
                // 与 applyStep 的错误分支一致：保留 StepResult，不 Fatal、不抛异常
                mStep = step;
                mError = std::string("核心返回错误: ") +
                         detail::StatusName(step.status) + " node=" + step.node_id;
                return steps;
            }
            ++steps;
            mStep = step;
            mTimedRestoreSuppressed = false;
            mContent = parseContent(mStep.content_raw);
            accumulateSnapshot(mContent);
            // 行级 CG 不在核心快照中：纯视觉重放 line-0 声明，与手动进入节点的
            // applyLineEvents(0, true) 的 CG 副作用一致；该辅助不触发任何音频回调。
            replayPersistentLineVisualsBefore(0);
            // 换掉跨过节点的 cue，并静默标记落点 cue：后续 reveal / advanceTime
            // 不补播任何极速期间跳过的音效（A1 全静默）。
            mCues.configure(collectCuesForLine(), mPlay, mPlayContext);
            mCues.markAllTriggeredSilently();
            mPage = 0;
            mChoiceIndex = 0;
            mPageSize = (mStep.kind == StepResult::Kind::NeedChoice)
                            ? mLayout.choice_body_lines
                            : mLayout.body_lines;
            buildDisplay();
            writeLineCursor(0);
        }
        return steps;
    }

    void advanceTime(int delta_ms) {
        mCues.advanceTime(delta_ms);
    }

    // 打字机显示到第 n 个字符时触发尚未触发的 at_char cue
    void revealChars(std::size_t n) {
        mCues.onCharRevealed(n);
    }

    // 回溯后接管核心结果：静默重建表现层，不推进核心、不重发音效或 BGM
    bool onAfterRestore(const StepResult &step) {
        if (step.kind == StepResult::Kind::Error) {
            mError = std::string("核心返回错误: ") + detail::StatusName(step.status) +
                     " node=" + step.node_id;
            return false;
        }
        mStep = step;
        mContent = parseContent(step.content_raw);
        mPresentation = replaySnapshot(*mSession.graph, step.final_state.history);
        // 重演已装配持续字段；再用本节点 content 覆盖一次性事件与 node_id
        accumulateSnapshot(mContent);
        mChoiceIndex = 0;
        mPageSize = (mStep.kind == StepResult::Kind::NeedChoice)
                        ? mLayout.choice_body_lines
                        : mLayout.body_lines;
        buildDisplay();

        // 快照里的行游标只在 node_id 绑定匹配时有效；非法数值一律回退到 0
        std::size_t cursor = 0;
        std::map<std::string, Value>::const_iterator node =
            mSession.state.context.find(LineCursorNodeKey());
        if (node != mSession.state.context.end() &&
            node->second.type == Value::Type::String &&
            node->second.str == step.node_id) {
            std::map<std::string, Value>::const_iterator index =
                mSession.state.context.find(LineCursorIndexKey());
            if (index != mSession.state.context.end() &&
                index->second.type == Value::Type::Number) {
                std::size_t parsed = 0;
                if (detail::NumberToLineIndex(index->second.num, parsed)) {
                    cursor = parsed;
                }
            }
        }
        cursor = ClampLineCursor(cursor, mLineStarts.size());
        mPage = LineToPage(mLineStarts, cursor, mPageSize);
        if (mPage >= pageCount()) {
            mPage = pageCount() - 1;
        }

        // 分段静默：节点级 + 已过行（含当前行）静默标记，后续行保持未触发。
        const std::vector<SeCue> cues = collectCuesForLine();
        mCues.configure(cues, mPlay, mPlayContext);
        mCues.setCurrentLine(static_cast<long long>(cursor));
        mCues.markTriggeredSilentlyBeforeLine(static_cast<long long>(cursor));
        writeLineCursor(cursor);
        // 视觉状态必须匹配恢复帧；音频回调在恢复路径始终静默。
        // CG 是持续视觉字段，行级 CG 不在核心快照中：必须重放游标及之前所有行的
        // CG 声明（后声明覆盖先声明），否则在无 CG 声明的游标行读档会丢失更早的 CG。
        replayPersistentLineVisualsBefore(static_cast<long long>(cursor));
        // 恢复的 timed step 仍带 node_kind：必须抑制自动推进，直到玩家
        // 读完整页并推进到下一节点（正常 applyStep 清除）。恢复路径不调 StopSe。
        mTimedRestoreSuppressed = true;
        mFinished = false;
        mError.clear();
        return true;
    }

    // 供回溯 API 就地改写会话；Stage 不复制 Session
    Session &session() {
        return mSession;
    }

    // 处理一次输入：通常返回 false 表示输入被忽略且状态不变。
    // 例外：末页推进核心（SubmitAdvance / SubmitPlayerChoice）返回 Error 时，
    // 返回 false 但状态已进入 Error 态（mStep / mError 已更新）。
    // M3 接入者不能把 false 一律当作「无副作用」，应随后检查 kind() / error()。
    bool handle(StageInput input) {
        if (mFinished) {
            return false;
        }
        if (mStep.kind == StepResult::Kind::Error ||
            mStep.kind == StepResult::Kind::Ended) {
            if (input == StageInput::Dismiss) {
                mFinished = true;
                return true;
            }
            return false;
        }
        if (mStep.kind == StepResult::Kind::NeedAdvance) {
            if (input == StageInput::Advance) {
                if (!onLastPage()) {
                    ++mPage;
                    syncLineCursorFromPageAndNotify();
                    return true;
                }
                mCues.onInstantReveal(false);
                return applyStep(SubmitAdvance(mSession));
            }
            if (input == StageInput::SkipToEnd) {
                mCues.onInstantReveal(true);
                mPage = pageCount() - 1;
                setLineCursorAndNotify(lineCount() ? lineCount() - 1 : 0);
                return true;
            }
            return false;
        }
        if (mStep.kind == StepResult::Kind::NeedChoice) {
            if (input == StageInput::ChoiceUp || input == StageInput::ChoiceDown) {
                if (mStep.choices.empty()) {
                    return false;
                }
                const int n = static_cast<int>(mStep.choices.size());
                const int dir = (input == StageInput::ChoiceUp) ? n - 1 : 1;
                const int before = mChoiceIndex;
                mChoiceIndex = (mChoiceIndex + dir) % n;
                // 焦点音只在索引真的变化时直接走注入的 PlaySeFn；不经过 cue 调度器，
                // 避免 triggered 标记吞掉后续移动音或被快进补播。锁定项仍可成为焦点。
                if (mChoiceIndex != before && mPlay != nullptr &&
                    mContent.interaction.cursor_se.present &&
                    !mContent.interaction.cursor_se.asset_id.empty()) {
                    mPlay(mContent.interaction.cursor_se.asset_id,
                          mContent.interaction.cursor_se.volume, mPlayContext);
                }
                return true;
            }
            if (input == StageInput::SkipToEnd) {
                mCues.onInstantReveal(true);
                mPage = pageCount() - 1;
                setLineCursorAndNotify(lineCount() ? lineCount() - 1 : 0);
                return true;
            }
            if (input == StageInput::Advance) {
                if (!onLastPage()) {
                    ++mPage;
                    syncLineCursorFromPageAndNotify();
                    return true;
                }
                if (mChoiceIndex < 0 ||
                    mChoiceIndex >= static_cast<int>(mStep.choices.size())) {
                    return false;
                }
                const ChoiceView &view = mStep.choices[mChoiceIndex];
                if (!view.selectable) {
                    return true;
                }
                mCues.onInstantReveal(false);
                return applyStep(SubmitPlayerChoice(mSession, view.edge_id));
            }
        }
        return false;
    }

    bool finished() const {
        return mFinished;
    }

    const std::string &error() const {
        return mError;
    }

    StepResult::Kind kind() const {
        return mStep.kind;
    }

    // timed 节点的自动推进延时（毫秒）；非 timed、非 NeedAdvance、延时非正
    // 或恢复抑制态一律返回 -1（表现层据此保持手动推进语义）。
    int autoAdvanceDelayMs() const {
        if (mStep.node_kind != "timed" ||
            mStep.kind != StepResult::Kind::NeedAdvance ||
            mTimedRestoreSuppressed || mContent.dialogue.auto_delay_ms <= 0) {
            return -1;
        }
        if (mContent.dialogue.auto_delay_ms >
            static_cast<long long>(std::numeric_limits<int>::max())) {
            return std::numeric_limits<int>::max();
        }
        return static_cast<int>(mContent.dialogue.auto_delay_ms);
    }

    // timed + NeedAdvance 且未抑制，但 delay 非正/非有限（解析为 -1）：
    // 供表现层按节点节流诊断，不参与自动推进决策。
    bool timedAutoDelayInvalid() const {
        return mStep.node_kind == "timed" &&
               mStep.kind == StepResult::Kind::NeedAdvance &&
               !mTimedRestoreSuppressed &&
               mContent.dialogue.auto_delay_ms <= 0;
    }

    bool timedRestoreSuppressed() const {
        return mTimedRestoreSuppressed;
    }

    const std::string &nodeId() const {
        return mStep.node_id;
    }

    const std::string &endingId() const {
        return mStep.ending_id;
    }

    const std::vector<std::string> &displayLines() const {
        return mDisplay;
    }

    // 本节点逻辑行数（按 \n 断段，保留空段）
    std::size_t lineCount() const {
        return mLineStarts.size();
    }

    // 每段首行在 mDisplay 中的下标；由 buildDisplay() 顺带构建
    const std::vector<std::size_t> &lineStarts() const {
        return mLineStarts;
    }

    // 直接读表现层私有 context 键；node_id 不匹配或数值非法时视为 0，再钳制
    std::size_t lineCursor() const {
        std::map<std::string, Value>::const_iterator node =
            mSession.state.context.find(LineCursorNodeKey());
        if (node == mSession.state.context.end() ||
            node->second.type != Value::Type::String ||
            node->second.str != mStep.node_id) {
            return 0;
        }
        std::size_t cursor = 0;
        std::map<std::string, Value>::const_iterator index =
            mSession.state.context.find(LineCursorIndexKey());
        if (index != mSession.state.context.end() &&
            index->second.type == Value::Type::Number) {
            std::size_t parsed = 0;
            if (detail::NumberToLineIndex(index->second.num, parsed)) {
                cursor = parsed;
            }
        }
        return ClampLineCursor(cursor, lineCount());
    }

    size_t page() const {
        return mPage;
    }

    // 当前节点一屏显示行数，绘制起点必须以此为准（Stage 是视图状态唯一真源）
    size_t pageSize() const {
        return mPageSize;
    }

    size_t pageCount() const {
        if (mDisplay.empty() || mPageSize <= 0) {
            return 1;
        }
        return (mDisplay.size() + static_cast<size_t>(mPageSize) - 1) /
               static_cast<size_t>(mPageSize);
    }

    int choiceIndex() const {
        return mChoiceIndex;
    }

    const std::vector<ChoiceView> &choices() const {
        return mStep.choices;
    }

    const ContentView &content() const {
        return mContent;
    }

    const StagePresentation &presentation() const {
        return mPresentation;
    }

private:
    // 句级事件：进入声明行时播放 voice/bgm 并更新 CG；恢复路径只更新 CG。
    // 与节点级一致，BGM 只有 play/stop 会发出回调。
    void applyLineEvents(long long line, bool with_audio) {
        const std::vector<LineEventView> &events = mContent.dialogue.line_events;
        for (size_t i = 0; i < events.size(); ++i) {
            const LineEventView &event = events[i];
            if (event.line != line) {
                continue;
            }
            if (with_audio && event.bgm_present && mPlayBgm != nullptr) {
                const BgmSpec &bgm = event.bgm;
                if (bgm.policy == "play" || bgm.policy == "stop") {
                    mPlayBgm(bgm.asset_id, bgm.policy == "play", bgm.fade_ms,
                             bgm.loop, mBgmContext);
                }
            }
            if (with_audio && event.voice_present && mPlayVoice != nullptr) {
                mPlayVoice(event.voice.asset_id, event.voice.interrupt_previous,
                           mVoiceContext);
            }
            if (event.cg_present) {
                mPresentation.cg_asset_id = event.cg_asset_id;
            }
        }
    }

    // 恢复路径专用：重建 line <= cursor 的行级持续视觉字段（当前仅 CG）。
    // 正常推进按「行号升序、同行按声明序」逐行调用 applyLineEvents，CG 一旦设置
    // 会持续保留到后续未声明行；核心快照只覆盖节点级持续字段，行级 CG 不在其中。
    // 因此恢复时等价于取 line <= cursor 中「最后被应用」的那条 CG 声明：
    // 行号最大者优先，同行取声明序号最大者（若 assetId 为空则清空 CG，与正常路径一致）。
    // 结果不依赖 lineEvents 在 JSON 中的书写顺序，且与玩家存档前画面一致。
    // 音频/语音/BGM 一律不触发（恢复静默契约）。
    void replayPersistentLineVisualsBefore(long long cursor) {
        const std::vector<LineEventView> &events = mContent.dialogue.line_events;
        long long best_line = -1;
        size_t best_index = 0;
        bool found = false;
        for (size_t i = 0; i < events.size(); ++i) {
            const LineEventView &event = events[i];
            if (event.line < 0 || event.line > cursor || !event.cg_present) {
                continue;
            }
            if (!found || event.line > best_line ||
                (event.line == best_line && i > best_index)) {
                best_line = event.line;
                best_index = i;
                found = true;
            }
        }
        if (found) {
            mPresentation.cg_asset_id = events[best_index].cg_asset_id;
        }
    }

    // 把本节点 content 汇入快照：持续字段声明即更新、未声明即保持；
    // 一次性字段每节点先清空再按本节点声明填充。
    void accumulateSnapshot(const ContentView &content) {
        if (content.scene.background.present) {
            mPresentation.background_asset_id = content.scene.background.asset_id;
        }
        if (content.scene.cg_present) {
            mPresentation.cg_asset_id = content.scene.cg_asset_id;
        }
        for (size_t i = 0; i < content.scene.characters.size(); ++i) {
            const CharacterSpec &in = content.scene.characters[i];
            CharacterSpec *target = nullptr;
            for (size_t j = 0; j < mPresentation.characters.size(); ++j) {
                if (mPresentation.characters[j].slot == in.slot) {
                    target = &mPresentation.characters[j];
                    break;
                }
            }
            if (target == nullptr) {
                mPresentation.characters.push_back(in);
            } else {
                *target = in;
            }
        }
        if (content.audio.bgm.present) {
            const BgmSpec &bgm = content.audio.bgm;
            if (bgm.policy == "play") {
                mPresentation.bgm_active = true;
                mPresentation.bgm_asset_id = bgm.asset_id;
                mPresentation.bgm_fade_ms = bgm.fade_ms;
                mPresentation.bgm_loop = bgm.loop;
            } else if (bgm.policy == "stop") {
                mPresentation.bgm_active = false;
            }
            // continue / 未知 policy 保持现状
        }

        mPresentation.title_card = TitleCardSpec();
        mPresentation.video = VideoSpec();
        mPresentation.voice = VoiceSpec();
        mPresentation.screen_effects.clear();
        if (content.media.title_card.present) {
            mPresentation.title_card = content.media.title_card;
        }
        if (content.media.video.present) {
            mPresentation.video = content.media.video;
        }
        if (content.audio.voice.present) {
            mPresentation.voice = content.audio.voice;
        }
        if (!content.scene.screen_effects.empty()) {
            mPresentation.screen_effects = content.scene.screen_effects;
        }

        mPresentation.node_id = mStep.node_id;
    }

    // 沿入口节点与历史目标节点重演 content，重建累积快照；
    // 纯数据操作：不调播放回调、不应用 effect、不推进 Session。
    StagePresentation replaySnapshot(const Graph &graph,
                                     const std::vector<HistoryEntry> &history) {
        mPresentation = StagePresentation();
        std::map<std::string, Node>::const_iterator it =
            graph.nodes.find(graph.entry_node_id);
        if (it != graph.nodes.end()) {
            accumulateSnapshot(parseContent(it->second.content_raw));
        }
        for (size_t i = 0; i < history.size(); ++i) {
            it = graph.nodes.find(history[i].to_node_id);
            if (it != graph.nodes.end()) {
                accumulateSnapshot(parseContent(it->second.content_raw));
            }
        }
        return mPresentation;
    }

    // 接管一次核心返回；Error 时记录错误串，但保留 StepResult 供视图检查
    bool applyStep(StepResult step) {
        mStep = step;
        if (mStep.kind == StepResult::Kind::Error) {
            mError = std::string("核心返回错误: ") + detail::StatusName(mStep.status) +
                     " node=" + mStep.node_id;
            return false;
        }
        // 正常节点进入：解除恢复抑制；停音先于本节点 SE/BGM 触发，避免误停新音效
        mTimedRestoreSuppressed = false;
        // 核心不解析 content；这里才取出演出指令并装载本节点的音效 cue
        mContent = parseContent(mStep.content_raw);
        accumulateSnapshot(mContent);
        if (mContent.scene.stop_se_on_enter && mStopSe != nullptr) {
            mStopSe(mStopContext);
        }
        // BGM 播放请求只在正常推进时发出；continue / 未知 / 未声明一律不重发
        const BgmSpec &bgm = mContent.audio.bgm;
        if (mContent.audio.bgm.present && mPlayBgm != nullptr &&
            (bgm.policy == "play" || bgm.policy == "stop")) {
            mPlayBgm(bgm.asset_id, bgm.policy == "play", bgm.fade_ms, bgm.loop,
                     mBgmContext);
        }
        // 语音只在正常推进时播放；恢复快照保持静默（M4 契约）
        const VoiceSpec &voice = mContent.audio.voice;
        if (voice.present && mPlayVoice != nullptr) {
            mPlayVoice(voice.asset_id, voice.interrupt_previous, mVoiceContext);
        }
        mCues.configure(collectCuesForLine(), mPlay, mPlayContext);
        mCues.onEnter();
        mPage = 0;
        mChoiceIndex = 0;
        // 选项模式正文只占上半屏，页大小必须在换行前定好
        mPageSize = (mStep.kind == StepResult::Kind::NeedChoice)
                        ? mLayout.choice_body_lines
                        : mLayout.body_lines;
        buildDisplay();
        writeLineCursor(0);
        mCues.onLineEntered(0);
        applyLineEvents(0, true);
        return true;
    }

    // 节点级 cue 在前，句级 cue 按 lineEvents 解析顺序追加；行号已在解析时写入。
    std::vector<SeCue> collectCuesForLine() const {
        std::vector<SeCue> out = mContent.audio.se_list;
        for (size_t i = 0; i < out.size(); ++i) {
            out[i].line = -1;
        }
        for (size_t i = 0; i < mContent.dialogue.line_events.size(); ++i) {
            const std::vector<SeCue> &line_cues =
                mContent.dialogue.line_events[i].se_list;
            out.insert(out.end(), line_cues.begin(), line_cues.end());
        }
        return out;
    }

    // 按 \n 断段，再按测宽回调把每段切成不超过 text_width 的行；
    // 每段开始时记录其在 mDisplay 中的起始下标，供行↔页映射使用。
    void buildDisplay() {
        mDisplay.clear();
        mLineStarts.clear();
        const std::vector<std::string> segments = SplitLines(mContent.dialogue.text);
        for (size_t s = 0; s < segments.size(); ++s) {
            mLineStarts.push_back(mDisplay.size());
            const std::string &text = segments[s];
            std::string line;
            size_t i = 0;
            while (i < text.size()) {
                const std::size_t step = detail::Utf8CharBytes(
                    static_cast<unsigned char>(text[i]));
                const std::string ch = text.substr(i, step);
                const std::string candidate = line + ch;
                const int width = (mMeasure != nullptr)
                                      ? mMeasure(candidate, mMeasureContext)
                                      : static_cast<int>(candidate.size());
                if (!line.empty() && width > mLayout.text_width) {
                    mDisplay.push_back(line);
                    line = ch;
                } else {
                    line = candidate;
                }
                i += step;
                if (width == 0) {
                    // 测宽失效时逐字符成行，保证循环必然终止
                    if (!line.empty()) {
                        mDisplay.push_back(line);
                        line.clear();
                    }
                }
            }
            if (!line.empty()) {
                mDisplay.push_back(line);
            }
        }
    }

    bool onLastPage() const {
        return mPage + 1 >= pageCount();
    }

    // 写入表现层私有 context 键：先钳到本节点逻辑行范围，再绑定当前 node_id
    void writeLineCursor(std::size_t cursor) {
        const std::size_t clamped = ClampLineCursor(cursor, lineCount());
        mSession.state.context[LineCursorNodeKey()] =
            Value(Value::Type::String, false, 0.0, mStep.node_id);
        mSession.state.context[LineCursorIndexKey()] =
            Value(Value::Type::Number, false, static_cast<double>(clamped), "");
    }

    // 写游标并在逻辑行真的变化时通知 cue 调度；同页内重复调用不会重播句级事件
    void setLineCursorAndNotify(std::size_t cursor) {
        const std::size_t before = lineCursor();
        writeLineCursor(cursor);
        const std::size_t after = lineCursor();
        if (after != before) {
            mCues.onLineEntered(static_cast<long long>(after));
            applyLineEvents(static_cast<long long>(after), true);
        }
    }

    // 由当前显示页首行反推逻辑行号；空文本节点写 0
    void syncLineCursorFromPageAndNotify() {
        if (mLineStarts.empty()) {
            setLineCursorAndNotify(0);
            return;
        }
        setLineCursorAndNotify(PageToLine(mLineStarts, mPage * mPageSize));
    }

    StageLayout mLayout;
    MeasureTextFn mMeasure;
    void *mMeasureContext;
    PlaySeFn mPlay;
    void *mPlayContext;
    PlayBgmFn mPlayBgm;
    void *mBgmContext;
    PlayVoiceFn mPlayVoice;
    void *mVoiceContext;
    StopSeFn mStopSe;
    void *mStopContext;
    bool mTimedRestoreSuppressed;
    core::DiagnosticBus *mPendingBus = nullptr;
    Session mSession;
    StepResult mStep;
    ContentView mContent;
    StagePresentation mPresentation;
    TypewriterCueDispatcher mCues;
    std::vector<std::string> mDisplay;
    std::vector<std::size_t> mLineStarts;
    size_t mPage;
    size_t mPageSize;
    int mChoiceIndex;
    bool mFinished;
    std::string mError;
};

} // namespace presentation
