// system_menu.h —— 游戏内系统菜单的动作白名单与设置纯函数（header-only）
//
// 只依赖 manifest 契约与标准库；不依赖任何平台头（SDL / libnx / switch.h）。
// 条目文案/顺序由 manifest 声明，未知动作由本层过滤；默认六项见 spec §3。
#pragma once
#include <cstddef>
#include <string>
#include <vector>

#include "manifest/manifest.h"

namespace presentation {

// 菜单页状态；Closed 为未打开，其余为覆盖层内的页面。
enum class MenuPage { Closed, Main, Save, Load, Settings, Storyline };

// VnView 内的就地设置镜像，字段与 ShellSettings 对齐。
struct MenuSettings {
    int text_speed;    // 0..3，默认 1
    int bgm_volume;    // 0..100，默认 80
    int se_volume;     // 0..100，默认 80
    bool auto_advance; // 默认 false

    MenuSettings()
        : text_speed(1), bgm_volume(80), se_volume(80), auto_advance(false) {}
    MenuSettings(int speed, int bgm, int se, bool auto_)
        : text_speed(speed), bgm_volume(bgm), se_volume(se), auto_advance(auto_) {}
};

// 一次 set:* 动作的落点。各 int 是 scratch 值，初值取 MenuSettings 默认（auto_value
// 即 set:auto 的 0/1 值；C++11 中 auto 是关键字，故字段名加 _value 后缀），调用方应
// 先按当前设置填充再调用 ApplySettingsAction；changed 初始为 false，仅在实际写入
// 字段时置 true，非法动作不改任何字段。
struct SettingsMutation {
    int text_speed;
    int bgm_volume;
    int se_volume;
    int auto_value;
    bool changed;

    SettingsMutation()
        : text_speed(1), bgm_volume(80), se_volume(80), auto_value(0), changed(false) {}
    SettingsMutation(int speed, int bgm, int se, int auto_setting)
        : text_speed(speed), bgm_volume(bgm), se_volume(se), auto_value(auto_setting),
          changed(false) {}
};

// 菜单光标环绕移动：只走一步，delta<0 向上、delta>0 向下。
// count==0 时返回 0；current 越界时先规约到 0；向上越界回末项、向下越界回首项。
// 供 Main / Save / Load / Settings 各页共用，保证边界行为一致。
inline std::size_t WrapMenuCursor(std::size_t current, int delta, std::size_t count) {
    if (count == 0) {
        return 0;
    }
    if (current >= count) {
        current = 0;
    }
    if (delta == 0) {
        return current;
    }
    const long long size = static_cast<long long>(count);
    long long next = static_cast<long long>(current) + (delta < 0 ? -1 : 1);
    if (next < 0) {
        next = size - 1;
    } else if (next >= size) {
        next = 0;
    }
    return static_cast<std::size_t>(next);
}

// 槽位状态展示文本：无档显示"空"；有档但无时间元数据保持旧文案"已保存"；
// 有时间戳时追加时间，供存档/读档页区分同一槽的不同保存时刻。
inline std::string SlotStatusText(bool occupied, const std::string &stamp) {
    if (!occupied) {
        return std::string("空");
    }
    if (stamp.empty()) {
        return std::string("已保存");
    }
    return std::string("已保存 ") + stamp;
}

// 精确匹配框架能力动作；未知动作由 ResolveMenuItems 静默过滤。
inline bool IsMenuAction(const std::string &action) {
    return action == "menu:save" || action == "menu:load" ||
           action == "menu:auto" || action == "menu:settings" ||
           action == "menu:skip" || action == "menu:storyline";
}

inline std::string DefaultMenuTitle() {
    return std::string("系统菜单");
}

inline std::vector<SystemMenuItem> DefaultMenuItems() {
    std::vector<SystemMenuItem> items;
    items.push_back(SystemMenuItem{"存档", "menu:save"});
    items.push_back(SystemMenuItem{"读档", "menu:load"});
    items.push_back(SystemMenuItem{"自动推进", "menu:auto"});
    items.push_back(SystemMenuItem{"设置", "menu:settings"});
    items.push_back(SystemMenuItem{"极速", "menu:skip"});
    items.push_back(SystemMenuItem{"故事线", "menu:storyline"});
    return items;
}

namespace detail {

// 把十进制整数夹到 [lo, hi]；超长数字按饱和累加，避免整数溢出。
// 接受可选正负号，其余字符必须是数字。
inline bool ParseClampedInt(const std::string &text, int lo, int hi, int &out) {
    if (text.empty()) {
        return false;
    }
    std::size_t pos = 0;
    bool negative = false;
    if (text[0] == '-' || text[0] == '+') {
        negative = text[0] == '-';
        pos = 1;
    }
    if (pos >= text.size()) {
        return false;
    }
    long long magnitude = 0;
    for (; pos < text.size(); ++pos) {
        const char c = text[pos];
        if (c < '0' || c > '9') {
            return false;
        }
        if (magnitude <= 1000000) {
            magnitude = magnitude * 10 + (c - '0');
        }
    }
    long long value = negative ? -magnitude : magnitude;
    if (value < lo) {
        value = lo;
    } else if (value > hi) {
        value = hi;
    }
    out = static_cast<int>(value);
    return true;
}

// 把 set:<field>:<value> 拆成 field/value，并给出该字段的夹取区间。
inline bool SplitSettingsAction(const std::string &action, std::string &field,
                                std::string &value, int &lo, int &hi) {
    const std::string prefix("set:");
    if (action.compare(0, prefix.size(), prefix) != 0) {
        return false;
    }
    const std::size_t sep = action.find(':', prefix.size());
    if (sep == std::string::npos) {
        return false;
    }
    field = action.substr(prefix.size(), sep - prefix.size());
    value = action.substr(sep + 1);
    if (field == "text_speed") {
        lo = 0;
        hi = 3;
    } else if (field == "bgm_volume" || field == "se_volume") {
        lo = 0;
        hi = 100;
    } else if (field == "auto") {
        lo = 0;
        hi = 1;
    } else {
        return false;
    }
    return true;
}

// IsSettingsAction / ApplySettingsAction 共用的解析入口：拆字段并把数值夹到该字段区间。
inline bool ParseSettingsAction(const std::string &action, std::string &field, int &value) {
    std::string text;
    int lo = 0;
    int hi = 0;
    if (!SplitSettingsAction(action, field, text, lo, hi)) {
        return false;
    }
    return ParseClampedInt(text, lo, hi, value);
}

} // namespace detail

// 按白名单过滤 manifest 条目，空 label 用该 action 的默认文案补齐，保持原有顺序。
// manifest 未声明（present=false）或过滤后为空时回默认六项。
inline std::vector<SystemMenuItem> ResolveMenuItems(const SystemMenuManifest &manifest) {
    const std::vector<SystemMenuItem> defaults = DefaultMenuItems();
    if (!manifest.present) {
        return defaults;
    }
    std::vector<SystemMenuItem> resolved;
    for (std::size_t i = 0; i < manifest.items.size(); ++i) {
        const SystemMenuItem &item = manifest.items[i];
        if (!IsMenuAction(item.action)) {
            continue;
        }
        SystemMenuItem copy = item;
        if (copy.label.empty()) {
            for (std::size_t j = 0; j < defaults.size(); ++j) {
                if (defaults[j].action == copy.action) {
                    copy.label = defaults[j].label;
                    break;
                }
            }
        }
        resolved.push_back(copy);
    }
    if (resolved.empty()) {
        return defaults;
    }
    return resolved;
}

// set:text_speed:N / set:bgm_volume:N / set:se_volume:N / set:auto:N
inline bool IsSettingsAction(const std::string &action) {
    std::string field;
    int value = 0;
    return detail::ParseSettingsAction(action, field, value);
}

// 合法则写入对应字段并置 changed=true；非法返回 false 且 mutation 保持不变。
inline bool ApplySettingsAction(const std::string &action, SettingsMutation &mutation) {
    std::string field;
    int value = 0;
    if (!detail::ParseSettingsAction(action, field, value)) {
        return false;
    }
    if (field == "text_speed") {
        mutation.text_speed = value;
    } else if (field == "bgm_volume") {
        mutation.bgm_volume = value;
    } else if (field == "se_volume") {
        mutation.se_volume = value;
    } else {
        mutation.auto_value = value;
    }
    mutation.changed = true;
    return true;
}

} // namespace presentation
