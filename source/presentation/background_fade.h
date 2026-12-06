// background_fade.h —— 平台无关的背景切换过渡纯逻辑（header-only）
//
// 不依赖任何平台头（SDL / libnx / switch.h / assets.h），只负责解析类型与推进
// 过渡进度；渲染由调用方（VnView）按 alpha() 自行处理。
#pragma once

#include <string>

namespace presentation {

enum class FadeKind { None, FadeIn, CrossFade, FadeThrough };

inline FadeKind parseFadeKind(const std::string &type) {
    if (type == "crossfade") {
        return FadeKind::CrossFade;
    }
    if (type == "fade" || type == "fadein") {
        return FadeKind::FadeIn;
    }
    if (type == "fadethrough") {
        return FadeKind::FadeThrough;
    }
    return FadeKind::None;
}

// 资源实际发生变化且存在 transition 时才启动过渡
inline bool shouldStartFade(const std::string &prev_asset,
                            const std::string &next_asset,
                            bool transition_present) {
    return transition_present && prev_asset != next_asset;
}

class BackgroundFade {
public:
    BackgroundFade()
        : kind_(FadeKind::None), duration_ms_(0), elapsed_ms_(0) {}

    void begin(FadeKind kind, int duration_ms) {
        kind_ = kind;
        duration_ms_ = duration_ms > 0 ? duration_ms : 0;
        elapsed_ms_ = 0;
    }

    // 只累加原始 ms；负值按 0 处理，累计值钳到时长
    void advance(int delta_ms) {
        if (duration_ms_ <= 0) {
            return;
        }
        const long long step = delta_ms > 0 ? delta_ms : 0;
        const long long next = static_cast<long long>(elapsed_ms_) + step;
        elapsed_ms_ = next >= duration_ms_ ? duration_ms_ : static_cast<int>(next);
    }

    void reset() {
        kind_ = FadeKind::None;
        duration_ms_ = 0;
        elapsed_ms_ = 0;
    }

    // 0 表示完全被前一背景覆盖，255 表示过渡完成（或时长无效）
    int alpha() const {
        if (duration_ms_ <= 0) {
            return 255;
        }
        return clampAlpha(static_cast<long long>(elapsed_ms_) * 255 / duration_ms_);
    }

    // FadeThrough 前半（旧图淡出）判定：duration<=1 时前半为空，恒 false。
    bool isThroughOutPhase() const {
        return kind_ == FadeKind::FadeThrough && duration_ms_ > 1 &&
               elapsed_ms_ < duration_ms_ / 2;
    }

    // FadeThrough 当前段应绘制的 alpha。两段衔接帧由 isThroughOutPhase() 统一
    // 判定，避免中点处 phase 与本函数选用不同公式而画错纹理。
    int throughAlpha() const {
        if (kind_ != FadeKind::FadeThrough || duration_ms_ <= 0) {
            return alpha();
        }
        if (duration_ms_ == 1) {
            // 前半为空：纯淡入，elapsed 只能是 0，clamp 后为 255。
            return clampAlpha(static_cast<long long>(elapsed_ms_) * 255);
        }
        const long long half = duration_ms_ / 2;
        if (isThroughOutPhase()) {
            // 淡出段 [0, half)：255 -> >0；half>=1 无除零。
            return clampAlpha(255 - static_cast<long long>(elapsed_ms_) * 255 / half);
        }
        // 淡入段 [half, duration]：0 -> 255；duration-half>=1 无除零。
        return clampAlpha((static_cast<long long>(elapsed_ms_) - half) * 255 /
                          (static_cast<long long>(duration_ms_) - half));
    }

    int durationMs() const { return duration_ms_; }
    FadeKind kind() const { return kind_; }
    bool active() const {
        return kind_ != FadeKind::None && duration_ms_ > 0 && elapsed_ms_ < duration_ms_;
    }

private:
    static int clampAlpha(long long raw) {
        if (raw < 0) {
            return 0;
        }
        if (raw > 255) {
            return 255;
        }
        return static_cast<int>(raw);
    }

    FadeKind kind_;
    int duration_ms_;
    int elapsed_ms_;
};

} // namespace presentation
