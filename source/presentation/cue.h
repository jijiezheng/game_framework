// cue.h —— 表现层音效触发规则（打字机字中 / 定时 / 立即）
//
// 纯表现层：不依赖 core，也不依赖 SDL / libnx。播放动作通过函数指针回调注入，
// 因此 host 单测可以在没有音频后端的情况下验证触发语义。
#pragma once
#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace presentation {

enum class SeTriggerMode { Unknown, Immediate, AfterMs, AtChar };
enum class SkipPolicy { Skip, PlayAll, PlayLast };

struct SeCue {
    std::string asset_id;
    SeTriggerMode mode = SeTriggerMode::Unknown;
    std::size_t char_index = 0;   // at_char：显示到第几个字符时触发
    int after_ms = 0;             // after_ms：进入所属节点/逻辑行后多少毫秒触发
    double volume = 1.0;
    SkipPolicy skip_policy = SkipPolicy::Skip;
    bool triggered = false;
    // -1 = 节点级 cue（整块有效）；>=0 = lineEvents 声明的 0 基逻辑行号
    long long line = -1;
};

// 回调签名：asset_id、音量、调用方上下文。禁止抛异常，返回 void。
typedef void (*PlaySeFn)(const std::string &, double, void *);

// 停播全部 SE 的回调签名：只带调用方上下文（语音保留通道不受影响）。
typedef void (*StopSeFn)(void *);

class TypewriterCueDispatcher {
public:
    TypewriterCueDispatcher()
        : play_(nullptr), context_(nullptr), node_elapsed_ms_(0), elapsed_ms_(0),
          current_line_(-1) {}

    // 换节点时重新装载 cue 列表；所有触发标记清零，当前行待定
    void configure(const std::vector<SeCue> &cues, PlaySeFn play, void *context) {
        cues_ = cues;
        play_ = play;
        context_ = context;
        node_elapsed_ms_ = 0;
        elapsed_ms_ = 0;
        current_line_ = -1;
    }

    // 进入节点：节点级与第 0 行的立即型 cue 触发，并重置两套定时基准
    void onEnter() {
        node_elapsed_ms_ = 0;
        elapsed_ms_ = 0;
        for (size_t i = 0; i < cues_.size(); ++i) {
            if (cues_[i].mode == SeTriggerMode::Immediate &&
                (cues_[i].line < 0 || cues_[i].line == 0)) {
                fire(cues_[i]);
            }
        }
    }

    // 进入新的逻辑行：只重置行级定时基准，节点级 after_ms 继续按全节点计时
    void onLineEntered(long long line) {
        current_line_ = line;
        elapsed_ms_ = 0;
        for (size_t i = 0; i < cues_.size(); ++i) {
            if (cues_[i].line == line &&
                cues_[i].mode == SeTriggerMode::Immediate) {
                fire(cues_[i]);
            }
        }
    }

    // 只切换参与判定的行，不动定时基准（恢复路径用）
    void setCurrentLine(long long line) {
        current_line_ = line;
    }

    // 每帧推进时间；节点级与当前行的到期 cue 只触发一次
    void advanceTime(int delta_ms) {
        if (delta_ms > 0) {
            node_elapsed_ms_ += delta_ms;
            elapsed_ms_ += delta_ms;
        }
        for (size_t i = 0; i < cues_.size(); ++i) {
            SeCue &cue = cues_[i];
            const long long elapsed =
                (cue.line < 0) ? node_elapsed_ms_ : elapsed_ms_;
            if (cue.mode == SeTriggerMode::AfterMs && cue.after_ms >= 0 &&
                elapsed >= cue.after_ms &&
                (cue.line < 0 || cue.line == current_line_)) {
                fire(cue);
            }
        }
    }

    // 打字机显示到第 char_index 个字符；下标小于等于阈值即触发
    void onCharRevealed(std::size_t char_index) {
        for (size_t i = 0; i < cues_.size(); ++i) {
            SeCue &cue = cues_[i];
            if (cue.mode == SeTriggerMode::AtChar && cue.char_index <= char_index &&
                (cue.line < 0 || cue.line == current_line_)) {
                fire(cue);
            }
        }
    }

    // 瞬间全显（快进 / 跳过）：未触发的 cue 全部标记为已触发，
    // 只有 play_all / play_last 且非 skip 模式才补播，避免音效叠加刺耳。
    void onInstantReveal(bool is_skip_mode) {
        std::vector<size_t> remaining;
        for (size_t i = 0; i < cues_.size(); ++i) {
            if (!cues_[i].triggered) {
                remaining.push_back(i);
            }
        }
        if (remaining.empty() || is_skip_mode) {
            markAllTriggered();
            return;
        }
        for (size_t k = 0; k < remaining.size(); ++k) {
            SeCue &cue = cues_[remaining[k]];
            if (cue.skip_policy == SkipPolicy::PlayAll ||
                (cue.skip_policy == SkipPolicy::PlayLast && k + 1 == remaining.size())) {
                fire(cue);
            }
        }
        markAllTriggered();
    }

    // 恢复路径专用：把全部 cue 标记为已触发，但不补播任何音效
    void markAllTriggeredSilently() {
        markAllTriggered();
    }

    // 行游标恢复专用：节点级与已过行（line <= cursor）静默标记；
    // 游标所在行同样算「已看过」（revealAllText 会重放 at_char），
    // 游标之后的行保持未触发，留给正常推进触发。
    void markTriggeredSilentlyBeforeLine(long long cursor) {
        for (size_t i = 0; i < cues_.size(); ++i) {
            const long long line = cues_[i].line;
            if (line < 0 || (line >= 0 && line <= cursor)) {
                cues_[i].triggered = true;
            }
        }
    }

    size_t triggeredCount() const {
        size_t n = 0;
        for (size_t i = 0; i < cues_.size(); ++i) {
            if (cues_[i].triggered) {
                ++n;
            }
        }
        return n;
    }

private:
    void fire(SeCue &cue) {
        if (cue.triggered) {
            return;
        }
        cue.triggered = true;
        if (play_ != nullptr && !cue.asset_id.empty()) {
            play_(cue.asset_id, cue.volume, context_);
        }
    }

    void markAllTriggered() {
        for (size_t i = 0; i < cues_.size(); ++i) {
            cues_[i].triggered = true;
        }
    }

    std::vector<SeCue> cues_;
    PlaySeFn play_;
    void *context_;
    long long node_elapsed_ms_; // 节点级 cue 计时：configure / onEnter 才重置
    long long elapsed_ms_;      // 行级 cue 计时：onLineEntered 重置
    long long current_line_;
};

} // namespace presentation
