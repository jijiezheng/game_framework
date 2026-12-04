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
    int after_ms = 0;             // after_ms：进入节点后多少毫秒触发
    double volume = 1.0;
    SkipPolicy skip_policy = SkipPolicy::Skip;
    bool triggered = false;
};

// 回调签名：asset_id、音量、调用方上下文。禁止抛异常，返回 void。
typedef void (*PlaySeFn)(const std::string &, double, void *);

class TypewriterCueDispatcher {
public:
    TypewriterCueDispatcher() : play_(nullptr), context_(nullptr), elapsed_ms_(0) {}

    // 换节点时重新装载 cue 列表；所有触发标记清零
    void configure(const std::vector<SeCue> &cues, PlaySeFn play, void *context) {
        cues_ = cues;
        play_ = play;
        context_ = context;
        elapsed_ms_ = 0;
    }

    // 进入节点：立即型 cue 触发，并重置定时基准
    void onEnter() {
        elapsed_ms_ = 0;
        for (size_t i = 0; i < cues_.size(); ++i) {
            if (cues_[i].mode == SeTriggerMode::Immediate) {
                fire(cues_[i]);
            }
        }
    }

    // 每帧推进时间；只触发到期的定时 cue，且每条只触发一次
    void advanceTime(int delta_ms) {
        if (delta_ms > 0) {
            elapsed_ms_ += delta_ms;
        }
        for (size_t i = 0; i < cues_.size(); ++i) {
            SeCue &cue = cues_[i];
            if (cue.mode == SeTriggerMode::AfterMs && cue.after_ms >= 0 &&
                static_cast<int>(elapsed_ms_) >= cue.after_ms) {
                fire(cue);
            }
        }
    }

    // 打字机显示到第 char_index 个字符；下标小于等于阈值即触发
    void onCharRevealed(std::size_t char_index) {
        for (size_t i = 0; i < cues_.size(); ++i) {
            SeCue &cue = cues_[i];
            if (cue.mode == SeTriggerMode::AtChar && cue.char_index <= char_index) {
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
    long long elapsed_ms_;
};

} // namespace presentation
