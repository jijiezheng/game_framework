// screen_flash.h —— 平台无关的启动链演出纯函数（header-only）
//
// 不依赖 SDL / libnx / switch.h，负责颜色解析、闪光队列推进、alpha 决策与
// timed 节点原始 ms 累计。贴图淡入的 alpha 由 background_fade.h 提供，不在此重复实现。
#pragma once

#include <cctype>
#include <cstddef>
#include <string>
#include <vector>

#include "presentation/background_fade.h"
#include "presentation/content.h"

namespace presentation {

struct RgbColor {
    int r, g, b;
};

inline bool operator==(const RgbColor &a, const RgbColor &b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

namespace screen_flash_detail {

inline int hexDigit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

inline bool skipSpaces(const std::string &s, std::size_t &pos) {
    while (pos < s.size() &&
           std::isspace(static_cast<unsigned char>(s[pos])) != 0) {
        ++pos;
    }
    return pos < s.size();
}

inline int clampComponent(long long value) {
    if (value < 0) {
        return 0;
    }
    if (value > 255) {
        return 255;
    }
    return static_cast<int>(value);
}

// 解析 rgb(...) 的一个十进制分量；正负号均接受，最终钳到 [0,255]。
// 累加量封顶，避免超长数字溢出。
inline bool parseComponent(const std::string &s, std::size_t &pos, int &out) {
    skipSpaces(s, pos);
    bool negative = false;
    if (pos < s.size() && (s[pos] == '+' || s[pos] == '-')) {
        negative = (s[pos] == '-');
        ++pos;
    }
    const std::size_t first_digit = pos;
    long long magnitude = 0;
    while (pos < s.size() &&
           std::isdigit(static_cast<unsigned char>(s[pos])) != 0) {
        if (magnitude <= 256) {
            magnitude = magnitude * 10 + (s[pos] - '0');
        }
        ++pos;
    }
    if (pos == first_digit) {
        return false;
    }
    out = clampComponent(negative ? -magnitude : magnitude);
    return true;
}

} // namespace screen_flash_detail

// 支持 "#RRGGBB" 与 "rgb(r,g,b)"（分量允许空白与正负号）。
// 非法输入返回 false 且不改写 out，调用方自行决定回退色。
inline bool ParseColor(const std::string &s, RgbColor &out) {
    if (s.size() == 7 && s[0] == '#') {
        int components[3] = {0, 0, 0};
        for (int i = 0; i < 3; ++i) {
            const int hi = screen_flash_detail::hexDigit(s[1 + i * 2]);
            const int lo = screen_flash_detail::hexDigit(s[2 + i * 2]);
            if (hi < 0 || lo < 0) {
                return false;
            }
            components[i] = hi * 16 + lo;
        }
        RgbColor parsed = {components[0], components[1], components[2]};
        out = parsed;
        return true;
    }

    if (s.size() < 5 || s[0] != 'r' || s[1] != 'g' || s[2] != 'b' ||
        s[3] != '(') {
        return false;
    }
    std::size_t pos = 4;
    int components[3] = {0, 0, 0};
    for (int i = 0; i < 3; ++i) {
        if (!screen_flash_detail::parseComponent(s, pos, components[i])) {
            return false;
        }
        screen_flash_detail::skipSpaces(s, pos);
        if (i < 2) {
            if (pos >= s.size() || s[pos] != ',') {
                return false;
            }
            ++pos;
        }
    }
    screen_flash_detail::skipSpaces(s, pos);
    if (pos + 1 != s.size() || s[pos] != ')') {
        return false;
    }
    RgbColor parsed = {components[0], components[1], components[2]};
    out = parsed;
    return true;
}

// 线性 0..255；时长非正直接全亮，已过时长钳到全亮。
inline int FlashAlpha(int elapsed_ms, int duration_ms) {
    if (duration_ms <= 0) {
        return 255;
    }
    if (elapsed_ms <= 0) {
        return 0;
    }
    if (elapsed_ms >= duration_ms) {
        return 255;
    }
    const long long raw = static_cast<long long>(elapsed_ms) * 255 / duration_ms;
    return raw > 255 ? 255 : static_cast<int>(raw);
}

// 本轮只渲染严格匹配 "flash" 的效果；未知类型静默忽略，不 Fatal。
inline bool ShouldRenderFlash(const std::string &type) {
    return type == "flash";
}

// 队列项：颜色 + 原始 ms 进度。duration_ms<=0 表示"渲染一帧即清"；
// shown 表示队首已完成首帧推进，保证所有正时长闪光也至少被 render 看到一次。
struct FlashCue {
    RgbColor color;
    int elapsed_ms;
    int duration_ms;
    bool shown;
};

inline FlashCue MakeFlashCue(const std::string &color_text, int duration_ms) {
    RgbColor color = {255, 255, 255}; // 非法/空色值回退原作全强度白
    ParseColor(color_text, color);
    FlashCue cue = {color, 0, duration_ms > 0 ? duration_ms : 0, false};
    return cue;
}

// 仅 type=="flash" 入队；返回是否真的入队，供调用方决定是否需要日志。
inline bool EnqueueFlashCue(std::vector<FlashCue> &queue, const std::string &type,
                            const std::string &color_text, int duration_ms) {
    if (!ShouldRenderFlash(type)) {
        return false;
    }
    queue.push_back(MakeFlashCue(color_text, duration_ms));
    return true;
}

// 从节点的 screen_effects 装配本帧应入队的 cue 列表；与背景节点是否存在无关。
// 只保留 ShouldRenderFlash 为真的项，供 host 直接断言"装配决策"而非源码形状。
inline std::vector<FlashCue> AssembleFlashCues(
    const std::vector<ScreenEffectSpec> &effects) {
    std::vector<FlashCue> cues;
    for (std::size_t i = 0; i < effects.size(); ++i) {
        if (ShouldRenderFlash(effects[i].type)) {
            cues.push_back(MakeFlashCue(effects[i].color, effects[i].duration_ms));
        }
    }
    return cues;
}

// 绘制决策：一帧闪光始终全亮；有时长时线性递增（渐亮）到全亮。
inline int FlashCueAlpha(const FlashCue &cue) {
    if (cue.duration_ms <= 0) {
        return 255;
    }
    return FlashAlpha(cue.elapsed_ms, cue.duration_ms);
}

// 用原始 ms 推进队首；一次调用最多消费一项，后续项不共享剩余时间（串行非叠加）。
// 首帧只标记 shown 并推进可见 alpha，不出队；render 后下一次推进才允许出队。
// 返回 true 表示队首本次出队。
inline bool AdvanceFlashQueue(std::vector<FlashCue> &queue, int delta_ms) {
    if (queue.empty()) {
        return false;
    }
    FlashCue &front = queue.front();
    if (front.duration_ms <= 0) {
        if (front.shown) {
            queue.erase(queue.begin());
            return true;
        }
        front.shown = true;
        return false;
    }
    // 首帧推进到 alpha>0 的最小 ms（长时长时 1ms 会被整数除法取整为 0）；
    // 即使 delta 已覆盖完整时长也留到下一帧出队。
    const int min_first_step =
        front.duration_ms / 255 + (front.duration_ms % 255 != 0 ? 1 : 0);
    const int step = front.shown
                         ? (delta_ms > 0 ? delta_ms : 0)
                         : (delta_ms > min_first_step ? delta_ms : min_first_step);
    const long long next = static_cast<long long>(front.elapsed_ms) + step;
    front.elapsed_ms = next >= front.duration_ms ? front.duration_ms
                                                 : static_cast<int>(next);
    if (front.shown && front.elapsed_ms >= front.duration_ms) {
        queue.erase(queue.begin());
        return true;
    }
    front.shown = true;
    return false;
}

// 闪光队列的纯状态容器：VnView 的 mFlashQueue 只是它的薄封装，
// host 可直接装配 / 推进 / clear 并断言恢复静默，不需要 SDL renderer。
class FlashQueueState {
public:
    std::size_t size() const { return cues_.size(); }
    bool empty() const { return cues_.empty(); }

    void clear() { cues_.clear(); }

    void assemble(const std::vector<ScreenEffectSpec> &effects) {
        cues_ = AssembleFlashCues(effects);
    }

    bool advance(int delta_ms) { return AdvanceFlashQueue(cues_, delta_ms); }

    // 调用方须先检查 empty()；这里同时给 host 一个不触碰 frontier 的安全查询。
    int frontAlpha() const {
        return cues_.empty() ? 0 : FlashCueAlpha(cues_.front());
    }

    const FlashCue &front() const { return cues_.front(); }

private:
    std::vector<FlashCue> cues_;
};

// F1 清屏底色：空串/非法值沿用框架固定底色。
inline RgbColor FadeBackgroundColor(const std::string &color_text) {
    const RgbColor fallback = {14, 16, 26};
    RgbColor parsed = fallback;
    if (ParseColor(color_text, parsed)) {
        return parsed;
    }
    return fallback;
}

// render() 的清屏色：CrossFade 不消费 transition.color，固定用框架底色；
// FadeIn / 静态背景才使用配置的底色（含非法回退）。
inline RgbColor FadeClearColor(const std::string &transition_type,
                               const std::string &color_text) {
    if (parseFadeKind(transition_type) == FadeKind::CrossFade) {
        return FadeBackgroundColor("");
    }
    return FadeBackgroundColor(color_text);
}

// timed 节点级累计：与阅读设置的 mPace 互斥，使用未经 text_speed 缩放的 ms。
// 只累计并钳到阈值，不做提交决策；阈值非正时原样返回。
inline int AccumulateTimedElapsed(int elapsed_ms, int delta_ms, int threshold_ms) {
    if (threshold_ms <= 0) {
        return elapsed_ms;
    }
    if (elapsed_ms < 0) {
        elapsed_ms = 0;
    }
    if (delta_ms > 0) {
        const long long next = static_cast<long long>(elapsed_ms) + delta_ms;
        elapsed_ms = next >= threshold_ms ? threshold_ms : static_cast<int>(next);
    }
    return elapsed_ms;
}

// 提交决策所需的 Stage 挂起形状；不依赖 core 头，便于 host 单测。
enum class TimedAdvanceKind { NeedAdvance, Other };

struct TimedAdvanceDecision {
    bool commit_advance;
};

// 给定 (is_timed, delay_ms, elapsed_ms, kind, suppressed) 判断本帧是否提交
// 一次 Advance。抑制态 / 非 NeedAdvance / 非 timed / 未到阈值一律不提交。
inline TimedAdvanceDecision DecideTimedAdvance(bool is_timed, int delay_ms,
                                               int elapsed_ms,
                                               TimedAdvanceKind kind,
                                               bool suppressed) {
    TimedAdvanceDecision decision = {false};
    if (!is_timed || suppressed || kind != TimedAdvanceKind::NeedAdvance ||
        delay_ms <= 0 || elapsed_ms < delay_ms) {
        return decision;
    }
    decision.commit_advance = true;
    return decision;
}

// 累计 + 决策的便捷封装：命中时清零，调用方每帧最多提交一次。
// VnView 使用上面的拆分版本，以便把 suppressed / kind 显式喂给决策函数。
inline bool AdvanceTimedElapsed(int &elapsed_ms, int delta_ms, int threshold_ms) {
    if (threshold_ms <= 0) {
        return false;
    }
    elapsed_ms = AccumulateTimedElapsed(elapsed_ms, delta_ms, threshold_ms);
    const TimedAdvanceDecision decision =
        DecideTimedAdvance(true, threshold_ms, elapsed_ms,
                           TimedAdvanceKind::NeedAdvance, false);
    if (decision.commit_advance) {
        elapsed_ms = 0;
        return true;
    }
    return false;
}

// timed 节点非法 autoDelayMs 的日志节流：同一节点只记一次，换节点自动重置。
// 宿主可直接断言状态标志/节点 id，无需捕获 stdout。
class TimedDelayDiagnosticState {
public:
    bool shouldLog(const std::string &node_id) {
        if (node_id != last_node_id_) {
            last_node_id_ = node_id;
            logged_ = false;
        }
        if (logged_) {
            return false;
        }
        logged_ = true;
        return true;
    }

    void reset() {
        last_node_id_.clear();
        logged_ = false;
    }

    bool logged() const { return logged_; }
    const std::string &lastNodeId() const { return last_node_id_; }

private:
    std::string last_node_id_;
    bool logged_ = false;
};

} // namespace presentation
