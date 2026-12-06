// reading_pace.h —— 平台无关的文本速度与自动翻页节奏规则（header-only）
//
// 不依赖任何平台头（SDL / libnx / switch.h / assets.h），也不依赖资源加载。
// VnView 在进入游戏时用注入的 ReadingSettings 构造 ReadingPace；游戏内设置变更会调用
// configure() 即时重配（累计刻度归零），无需等到下次进入。
#pragma once

namespace presentation {

struct ReadingSettings {
    int text_speed;    // 0..3，默认 1
    bool auto_advance; // 默认 false

    ReadingSettings() : text_speed(1), auto_advance(false) {}
    ReadingSettings(int speed, bool auto_)
        : text_speed(speed), auto_advance(auto_) {}
};

class ReadingPace {
public:
    explicit ReadingPace(const ReadingSettings &settings) : elapsed_(0) {
        configure(settings);
    }

    // 重新配置时刻度重新开始，避免沿用旧速度下累计的时间
    void configure(const ReadingSettings &settings) {
        int speed = settings.text_speed;
        if (speed < 0) {
            speed = 0;
        } else if (speed > 3) {
            speed = 3;
        }
        settings_.text_speed = speed;
        settings_.auto_advance = settings.auto_advance;
        elapsed_ = 0;
    }

    // 倍率 0.5/1.0/1.5/2.0，用整数乘法与除法实现，避免浮点状态
    int scaledDeltaMs(int delta_ms) const {
        switch (settings_.text_speed) {
            case 0: return delta_ms / 2;
            case 2: return delta_ms * 3 / 2;
            case 3: return delta_ms * 2;
            case 1:
            default: return delta_ms;
        }
    }

    // 有输入即清零累计停留时间
    void observeInput(bool had_input) {
        if (had_input) {
            elapsed_ = 0;
        }
    }

    // 累加原始 ms（不使用缩放后的时长）；命中阈值后返回 true 并归零
    bool shouldAutoAdvance(int raw_delta_ms) {
        if (!settings_.auto_advance) {
            return false;
        }
        elapsed_ += raw_delta_ms;
        const int thresholds[] = {3000, 1500, 1000, 750};
        if (elapsed_ >= thresholds[settings_.text_speed]) {
            elapsed_ = 0;
            return true;
        }
        return false;
    }

private:
    ReadingSettings settings_; // text_speed 始终为 clamp 后的 0..3
    int elapsed_;
};

} // namespace presentation
