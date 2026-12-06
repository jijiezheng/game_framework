// content.h —— v3.1 content 载荷解析（表现层专用）
//
// 核心层把 content 当不透明字符串透传；这里才把它解析为演出指令。
// 约定：未声明的字段表示"保持现状 / 不触发"，因此每个可选块都带 present 标记。
//
// 本框架是全新设计，解析器只接受 v3.1 契约；未知字段一律忽略，
// 不做任何旧结构的探测或回退映射。把旧脚本转换成契约形状是迁移器的职责。
#pragma once
#include <json.hpp>

#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <string>
#include <vector>

#include "cue.h"

namespace presentation {

struct TransitionSpec {
    std::string type;
    int duration_ms = 0;
    std::string color;  // 空串表示沿用固定清屏底色
    bool present = false;
};

struct BackgroundSpec {
    std::string asset_id;
    TransitionSpec transition;
    bool present = false;
};

// anchor 字面严格小写：纹理上的哪个点对齐到 (x,y) 指定的屏幕位置。
enum class Anchor {
    TopLeft, Top, TopRight,
    Left, Center, Right,
    BottomLeft, Bottom, BottomRight,
};

// 未知 / 大小写不符一律返回 false，调用方自行决定回退值。
inline bool parseAnchor(const std::string &text, Anchor &out) {
    if (text == "topleft")     { out = Anchor::TopLeft; return true; }
    if (text == "top")         { out = Anchor::Top; return true; }
    if (text == "topright")    { out = Anchor::TopRight; return true; }
    if (text == "left")        { out = Anchor::Left; return true; }
    if (text == "center")      { out = Anchor::Center; return true; }
    if (text == "right")       { out = Anchor::Right; return true; }
    if (text == "bottomleft")  { out = Anchor::BottomLeft; return true; }
    if (text == "bottom")      { out = Anchor::Bottom; return true; }
    if (text == "bottomright") { out = Anchor::BottomRight; return true; }
    return false;
}

// 一层立绘：assetId 必填；变换四项要么整组声明、要么整组继承角色级。
struct CharacterLayerSpec {
    std::string asset_id;
    bool transform_present = false;
    double x = 0.0;
    double y = 0.0;
    double scale = 1.0;
    Anchor anchor = Anchor::Center;
};

struct CharacterSpec {
    std::string slot;
    std::string actor_id;
    std::string appearance_id;
    std::string motion;
    bool dimmed = false;
    // 角色级归一化变换；transform_present=false 时走旧路径（居中底对齐 720 高）
    bool transform_present = false;
    double x = 0.5;
    double y = 1.0;
    double scale = 1.0;
    Anchor anchor = Anchor::Bottom;
    int z = 0;
    std::vector<CharacterLayerSpec> layers;
};

struct ScreenEffectSpec {
    std::string type;
    std::string color;
    int duration_ms = 0;
    std::string timing;
};

struct SceneView {
    BackgroundSpec background;
    std::string cg_asset_id;
    bool cg_present = false;
    std::vector<CharacterSpec> characters;
    std::vector<ScreenEffectSpec> screen_effects;
    bool stop_se_on_enter = false;  // 缺省兼容：进入节点不停 SE
};

struct BgmSpec {
    std::string policy;
    std::string asset_id;
    int fade_ms = 0;
    bool loop = true;
    bool present = false;
};

struct VoiceSpec {
    std::string asset_id;
    std::string actor_id;
    bool interrupt_previous = true;
    bool present = false;
};

struct AudioView {
    BgmSpec bgm;
    VoiceSpec voice;
    std::vector<SeCue> se_list;
};

struct VideoSpec {
    std::string asset_id;
    std::string mode;
    bool skippable = false;
    bool mute_bgm_while_playing = false;
    bool present = false;
};

struct TitleCardSpec {
    std::string text;
    int duration_ms = 0;
    bool skippable = false;
    bool present = false;
};

struct MediaView {
    VideoSpec video;
    TitleCardSpec title_card;
};

// 句级事件：line 是 dialogue.lineEvents 声明的 0 基逻辑行号。
// 三种载荷都是可选的；缺省的 present 标记为 false，调用方按需消费。
struct LineEventView {
    long long line = -1;
    std::vector<SeCue> se_list;
    bool voice_present = false;
    VoiceSpec voice;
    bool bgm_present = false;
    BgmSpec bgm;
    bool cg_present = false;
    std::string cg_asset_id;
};

struct DialogueView {
    std::string speaker;
    std::string speaker_id;
    std::string text;
    std::string pacing_type;
    long long auto_delay_ms = -1;
    bool present = false;
    std::vector<LineEventView> line_events;
};

// 选项焦点移动音（光标音）：interaction.cursorSe = { "assetId": ..., "volume": ... }。
// 未声明 / 非对象时 present=false；volume 缺省 1.0，解析期钳到 [0,1]。
struct CursorSeSpec {
    std::string asset_id;
    double volume = 1.0;
    bool present = false;
};

struct InteractionView {
    std::string choice_style = "list";
    std::string map_asset_id;
    std::vector<std::string> choice_actions;
    // 占位符文本（必须形如 "{...}"）→ 平台数据源键；由宿主在渲染前注入实际值
    std::map<std::string, std::string> platform_bindings;
    bool allow_skip = true;
    bool allow_auto = true;
    bool allow_history = true;
    bool present = false;
    CursorSeSpec cursor_se;
};

struct MenuMapItemView {
    std::string label;
    std::string node;
    std::string target;
    std::vector<int> rect;
};

struct MenuMapView {
    std::string map_asset_id;
    std::string focus_asset_id;
    std::vector<MenuMapItemView> items;
    // 贴图模式下是否叠加绘制 core 的 choice label。底图自带按钮文字时设 false。
    bool show_choice_labels = true;
    int fade_ms = 0;  // 贴图淡入时长；0 表示立即显示
    bool present = false;
};

struct SystemFlagsView {
    bool save_enabled = true;
    bool load_enabled = true;
    bool save_present = false;
    bool load_present = false;
    std::vector<std::string> unlock_cg_ids;
    std::vector<std::string> unlock_memory_ids;
};

struct ContentView {
    bool valid = false;
    SceneView scene;
    AudioView audio;
    MediaView media;
    DialogueView dialogue;
    InteractionView interaction;
    SystemFlagsView system_flags;
    MenuMapView menu_map;
};

namespace detail {

using json = nlohmann::json;

inline const json *member(const json &obj, const char *key) {
    if (!obj.is_object()) {
        return nullptr;
    }
    auto it = obj.find(key);
    return it == obj.end() ? nullptr : &(*it);
}

inline std::string str(const json &obj, const char *key) {
    const json *p = member(obj, key);
    return (p != nullptr && p->is_string()) ? p->get<std::string>() : std::string();
}

inline int integer(const json &obj, const char *key, int fallback = 0) {
    const json *p = member(obj, key);
    if (p == nullptr) {
        return fallback;
    }
    if (p->is_number_integer()) {
        return static_cast<int>(p->get<long long>());
    }
    if (p->is_number_unsigned()) {
        return static_cast<int>(p->get<unsigned long long>());
    }
    return fallback;
}

inline bool boolean(const json &obj, const char *key, bool fallback = false) {
    const json *p = member(obj, key);
    return (p != nullptr && p->is_boolean()) ? p->get<bool>() : fallback;
}

inline double number(const json &obj, const char *key, double fallback = 0.0) {
    const json *p = member(obj, key);
    return (p != nullptr && p->is_number()) ? p->get<double>() : fallback;
}

// 归一化坐标：先判有限再钳到 [0,1]；非法返回 false 且不改写 out。
inline bool normalized(const json &obj, const char *key, double &out) {
    const json *p = member(obj, key);
    if (p == nullptr || !p->is_number()) {
        return false;
    }
    const double value = p->get<double>();
    if (!std::isfinite(value)) {
        return false;
    }
    if (value < 0.0) {
        out = 0.0;
    } else if (value > 1.0) {
        out = 1.0;
    } else {
        out = value;
    }
    return true;
}

// 缩放倍率：有限且 >0 才生效，钳到 [0.01,100]；非法返回 false。
inline bool positiveScale(const json &obj, const char *key, double &out) {
    const json *p = member(obj, key);
    if (p == nullptr || !p->is_number()) {
        return false;
    }
    const double value = p->get<double>();
    if (!std::isfinite(value) || value <= 0.0) {
        return false;
    }
    if (value < 0.01) {
        out = 0.01;
    } else if (value > 100.0) {
        out = 100.0;
    } else {
        out = value;
    }
    return true;
}

// z 先按 64 位读取再窄化，避免 int 回绕（与 fadeMs 同构）。
inline bool boundedInt(const json &obj, const char *key, int &out) {
    const json *p = member(obj, key);
    if (p == nullptr) {
        return false;
    }
    if (p->is_number_unsigned()) {
        const unsigned long long raw = p->get<unsigned long long>();
        if (raw > static_cast<unsigned long long>(std::numeric_limits<int>::max())) {
            return false;
        }
        out = static_cast<int>(raw);
        return true;
    }
    if (p->is_number_integer()) {
        const long long raw = p->get<long long>();
        if (raw < static_cast<long long>(std::numeric_limits<int>::min()) ||
            raw > static_cast<long long>(std::numeric_limits<int>::max())) {
            return false;
        }
        out = static_cast<int>(raw);
        return true;
    }
    return false;
}

inline std::vector<std::string> stringArray(const json &root, const char *key) {
    std::vector<std::string> out;
    const json *p = member(root, key);
    if (p == nullptr || !p->is_array()) {
        return out;
    }
    for (size_t i = 0; i < p->size(); ++i) {
        if ((*p)[i].is_string()) {
            out.push_back((*p)[i].get<std::string>());
        }
    }
    return out;
}

inline TransitionSpec parseTransition(const json &obj) {
    TransitionSpec out;
    const json *p = member(obj, "transition");
    if (p == nullptr || !p->is_object()) {
        return out;
    }
    out.present = true;
    out.type = detail::str(*p, "type");
    out.duration_ms = detail::integer(*p, "durationMs");
    out.color = detail::str(*p, "color");
    return out;
}

inline SceneView parseScene(const json &root) {
    SceneView out;
    const json *scene = member(root, "scene");
    if (scene == nullptr || !scene->is_object()) {
        return out;
    }
    out.stop_se_on_enter = detail::boolean(*scene, "stopSeOnEnter", false);
    const json *bg = member(*scene, "background");
    if (bg != nullptr && bg->is_object()) {
        out.background.present = true;
        out.background.asset_id = detail::str(*bg, "assetId");
        out.background.transition = parseTransition(*bg);
    }
    const json *cg = member(*scene, "cg");
    if (cg != nullptr && cg->is_object()) {
        out.cg_present = true;
        out.cg_asset_id = detail::str(*cg, "assetId");
    }
    const json *chars = member(*scene, "characters");
    if (chars != nullptr && chars->is_array()) {
        for (size_t i = 0; i < chars->size(); ++i) {
            const json &item = (*chars)[i];
            if (!item.is_object()) {
                continue;
            }
            CharacterSpec c;
            c.slot = detail::str(item, "slot");
            c.actor_id = detail::str(item, "actorId");
            c.appearance_id = detail::str(item, "appearanceId");
            c.motion = detail::str(item, "motion");
            c.dimmed = detail::boolean(item, "dimmed");

            // 角色级变换：任一项声明有效即整组启用；缺省维持默认。
            double value = 0.0;
            if (detail::normalized(item, "x", value)) {
                c.x = value;
                c.transform_present = true;
            }
            if (detail::normalized(item, "y", value)) {
                c.y = value;
                c.transform_present = true;
            }
            if (detail::positiveScale(item, "scale", value)) {
                c.scale = value;
                c.transform_present = true;
            }
            Anchor parsed = Anchor::Bottom;
            if (parseAnchor(detail::str(item, "anchor"), parsed)) {
                c.anchor = parsed;
                c.transform_present = true;
            }
            int z = 0;
            if (detail::boundedInt(item, "z", z)) {
                c.z = z;
            }

            // layers：非数组忽略；非对象元素跳过；层级变换 all-or-nothing。
            const json *layers = detail::member(item, "layers");
            if (layers != nullptr && layers->is_array()) {
                for (size_t li = 0; li < layers->size(); ++li) {
                    const json &layer_item = (*layers)[li];
                    if (!layer_item.is_object()) {
                        continue;
                    }
                    CharacterLayerSpec layer;
                    layer.asset_id = detail::str(layer_item, "assetId");
                    double lx = 0.0, ly = 0.0, ls = 0.0;
                    Anchor la = Anchor::Center;
                    const bool has_x = detail::normalized(layer_item, "x", lx);
                    const bool has_y = detail::normalized(layer_item, "y", ly);
                    const bool has_s = detail::positiveScale(layer_item, "scale", ls);
                    const bool has_a =
                        parseAnchor(detail::str(layer_item, "anchor"), la);
                    // 四项全部声明才构成有效层级变换，否则整组继承角色级。
                    if (has_x && has_y && has_s && has_a) {
                        layer.transform_present = true;
                        layer.x = lx;
                        layer.y = ly;
                        layer.scale = ls;
                        layer.anchor = la;
                    }
                    c.layers.push_back(layer);
                }
            }
            out.characters.push_back(c);
        }
    }
    const json *effects = member(*scene, "screenEffects");
    if (effects != nullptr && effects->is_array()) {
        for (size_t i = 0; i < effects->size(); ++i) {
            const json &item = (*effects)[i];
            if (!item.is_object()) {
                continue;
            }
            ScreenEffectSpec e;
            e.type = detail::str(item, "type");
            e.color = detail::str(item, "color");
            e.duration_ms = detail::integer(item, "durationMs");
            e.timing = detail::str(item, "timing");
            out.screen_effects.push_back(e);
        }
    }
    return out;
}

inline SeTriggerMode parseSeMode(const std::string &text) {
    if (text == "immediate") {
        return SeTriggerMode::Immediate;
    }
    if (text == "after_ms") {
        return SeTriggerMode::AfterMs;
    }
    if (text == "at_char") {
        return SeTriggerMode::AtChar;
    }
    return SeTriggerMode::Unknown;
}

inline SkipPolicy parseSkipPolicy(const std::string &text) {
    if (text == "play_all") {
        return SkipPolicy::PlayAll;
    }
    if (text == "play_last") {
        return SkipPolicy::PlayLast;
    }
    return SkipPolicy::Skip;
}

inline SeCue parseSeCue(const json &item) {
    SeCue cue;
    cue.asset_id = detail::str(item, "assetId");
    if (cue.asset_id.empty()) {
        cue.asset_id = detail::str(item, "asset_id");
    }
    cue.volume = detail::number(item, "volume", 1.0);
    cue.skip_policy = parseSkipPolicy(detail::str(item, "onSkipPolicy"));
    const json *trigger = member(item, "trigger");
    if (trigger != nullptr && trigger->is_object()) {
        cue.mode = parseSeMode(detail::str(*trigger, "mode"));
        const int index = detail::integer(*trigger, "charIndex");
        cue.char_index = index > 0 ? static_cast<size_t>(index) : 0;
        cue.after_ms = detail::integer(*trigger, "afterMs");
    }
    return cue;
}

// 节点级与句级共用同一组子解析器；line 只影响 SeCue 的归属行。
inline BgmSpec parseBgmSpec(const json &audio) {
    BgmSpec out;
    const json *bgm = member(audio, "bgm");
    if (bgm != nullptr && bgm->is_object()) {
        out.present = true;
        out.policy = detail::str(*bgm, "policy");
        out.asset_id = detail::str(*bgm, "assetId");
        out.fade_ms = detail::integer(*bgm, "fadeMs");
        out.loop = detail::boolean(*bgm, "loop", true);
    }
    return out;
}

inline VoiceSpec parseVoiceSpec(const json &audio) {
    VoiceSpec out;
    const json *voice = member(audio, "voice");
    if (voice != nullptr && voice->is_object()) {
        out.present = true;
        out.asset_id = detail::str(*voice, "assetId");
        out.actor_id = detail::str(*voice, "actorId");
        out.interrupt_previous = detail::boolean(*voice, "interruptPrevious", true);
    }
    return out;
}

inline std::vector<SeCue> parseSeList(const json &audio, long long line = -1) {
    std::vector<SeCue> out;
    const json *list = member(audio, "seList");
    if (list == nullptr || !list->is_array()) {
        return out;
    }
    for (size_t i = 0; i < list->size(); ++i) {
        if (!(*list)[i].is_object()) {
            continue;
        }
        SeCue cue = parseSeCue((*list)[i]);
        cue.line = line;
        out.push_back(cue);
    }
    return out;
}

inline AudioView parseAudio(const json &root) {
    AudioView out;
    const json *audio = member(root, "audio");
    if (audio == nullptr || !audio->is_object()) {
        return out;
    }
    out.bgm = parseBgmSpec(*audio);
    out.voice = parseVoiceSpec(*audio);
    out.se_list = parseSeList(*audio);
    return out;
}

// lineEvents 元素：line 非法/缺失则整条静默跳过；未知键忽略。
inline bool parseLineEventLine(const json &item, long long &out) {
    const json *value = member(item, "line");
    if (value == nullptr || !value->is_number()) {
        return false;
    }
    const double n = value->get<double>();
    if (!std::isfinite(n) || n < 0.0 ||
        n >= static_cast<double>(std::numeric_limits<long long>::max())) {
        return false;
    }
    out = static_cast<long long>(n);
    return true;
}

inline LineEventView parseLineEvent(const json &item, long long line) {
    LineEventView out;
    out.line = line;
    const json *audio = member(item, "audio");
    if (audio != nullptr && audio->is_object()) {
        out.se_list = parseSeList(*audio, line);
        out.bgm = parseBgmSpec(*audio);
        out.bgm_present = out.bgm.present;
        out.voice = parseVoiceSpec(*audio);
        out.voice_present = out.voice.present;
    }
    const json *scene = member(item, "scene");
    if (scene != nullptr && scene->is_object()) {
        const json *cg = member(*scene, "cg");
        if (cg != nullptr && cg->is_object()) {
            out.cg_present = true;
            out.cg_asset_id = detail::str(*cg, "assetId");
        }
    }
    return out;
}

inline MediaView parseMedia(const json &root) {
    MediaView out;
    const json *media = member(root, "media");
    if (media == nullptr || !media->is_object()) {
        return out;
    }
    const json *video = member(*media, "video");
    if (video != nullptr && video->is_object()) {
        out.video.present = true;
        out.video.asset_id = detail::str(*video, "assetId");
        out.video.mode = detail::str(*video, "mode");
        out.video.skippable = detail::boolean(*video, "skippable");
        out.video.mute_bgm_while_playing = detail::boolean(*video, "muteBgmWhilePlaying");
    }
    const json *card = member(*media, "titleCard");
    if (card != nullptr && card->is_object()) {
        out.title_card.present = true;
        out.title_card.text = detail::str(*card, "text");
        out.title_card.duration_ms = detail::integer(*card, "durationMs");
        out.title_card.skippable = detail::boolean(*card, "skippable");
    }
    return out;
}

inline DialogueView parseDialogue(const json &root) {
    DialogueView out;
    const json *dialogue = member(root, "dialogue");
    if (dialogue != nullptr && dialogue->is_object()) {
        out.present = true;
        out.speaker = detail::str(*dialogue, "speaker");
        out.speaker_id = detail::str(*dialogue, "speakerId");
        out.text = detail::str(*dialogue, "text");
        const json *pacing = member(*dialogue, "pacing");
        if (pacing != nullptr && pacing->is_object()) {
            out.pacing_type = detail::str(*pacing, "type");
            const json *delay = member(*pacing, "autoDelayMs");
            if (delay != nullptr && delay->is_number()) {
                const double v = delay->get<double>();
                // 先判有限，再判是否落在 long long 可表示范围：
                // 直接转换 1e300 等有限超范围值是未定义行为。
                if (std::isfinite(v) &&
                    v >= static_cast<double>(std::numeric_limits<long long>::min()) &&
                    v < static_cast<double>(std::numeric_limits<long long>::max())) {
                    out.auto_delay_ms = static_cast<long long>(v);
                }
            }
        }
        const json *events = member(*dialogue, "lineEvents");
        if (events != nullptr && events->is_array()) {
            for (size_t i = 0; i < events->size(); ++i) {
                const json &item = (*events)[i];
                if (!item.is_object()) {
                    continue;
                }
                long long line = -1;
                if (!parseLineEventLine(item, line)) {
                    continue;
                }
                out.line_events.push_back(parseLineEvent(item, line));
            }
        }
        return out;
    }
    // 没有 dialogue 对象就是没有对白指令，不从其它字段推断
    return out;
}

inline InteractionView parseInteraction(const json &root) {
    InteractionView out;
    const json *interaction = member(root, "interaction");
    if (interaction == nullptr || !interaction->is_object()) {
        return out;
    }
    out.present = true;
    out.choice_style = detail::str(*interaction, "choiceStyle");
    if (out.choice_style.empty()) {
        out.choice_style = "list";
    }
    out.map_asset_id = detail::str(*interaction, "mapAssetId");
    out.choice_actions = detail::stringArray(*interaction, "choiceActions");
    // platformBindings：占位符 → 数据源键。只接受形如 "{...}" 的键（内部不得再含花括号）
    // 与字符串值；其余条目静默忽略，与"未知字段一律忽略"的契约一致。
    const json *bindings = member(*interaction, "platformBindings");
    if (bindings != nullptr && bindings->is_object()) {
        for (json::const_iterator it = bindings->begin(); it != bindings->end(); ++it) {
            const std::string &key = it.key();
            if (key.size() < 3 || key[0] != '{' || key[key.size() - 1] != '}' ||
                key.find('{', 1) != std::string::npos ||
                key.find('}', 1) != key.size() - 1) {
                continue;
            }
            if (it.value().is_string()) {
                out.platform_bindings[key] = it.value().get<std::string>();
            }
        }
    }
    out.allow_skip = detail::boolean(*interaction, "allowSkip", true);
    out.allow_auto = detail::boolean(*interaction, "allowAuto", true);
    out.allow_history = detail::boolean(*interaction, "allowHistory", true);
    const json *cursor_se = member(*interaction, "cursorSe");
    if (cursor_se != nullptr && cursor_se->is_object()) {
        out.cursor_se.present = true;
        out.cursor_se.asset_id = detail::str(*cursor_se, "assetId");
        out.cursor_se.volume = detail::number(*cursor_se, "volume", 1.0);
        if (!std::isfinite(out.cursor_se.volume)) {
            out.cursor_se.volume = 1.0;
        } else if (out.cursor_se.volume < 0.0) {
            out.cursor_se.volume = 0.0;
        } else if (out.cursor_se.volume > 1.0) {
            out.cursor_se.volume = 1.0;
        }
    }
    return out;
}

// rect 分量必须落在 int 范围内且为整数：先取到 long long 再收窄，
// 先把 double 夹到 int 边界再转换，避免直接 static_cast<int>(double) 的 UB。
inline bool parseIntComponent(const json &element, int &out) {
    long long value = 0;
    // is_number_integer() 同时匹配有符号和无符号；必须先处理无符号再取 long long。
    if (element.is_number_unsigned()) {
        const unsigned long long unsigned_value = element.get<unsigned long long>();
        if (unsigned_value > static_cast<unsigned long long>(std::numeric_limits<int>::max())) {
            return false;
        }
        value = static_cast<long long>(unsigned_value);
    } else if (element.is_number_integer()) {
        value = element.get<long long>();
    } else {
        const double n = element.get<double>();
        if (!std::isfinite(n) || n != std::floor(n) ||
            n < static_cast<double>(std::numeric_limits<int>::min()) ||
            n > static_cast<double>(std::numeric_limits<int>::max())) {
            return false;
        }
        value = static_cast<long long>(n);
    }
    if (value < static_cast<long long>(std::numeric_limits<int>::min()) ||
        value > static_cast<long long>(std::numeric_limits<int>::max())) {
        return false;
    }
    out = static_cast<int>(value);
    return true;
}

inline bool parseMenuMapRect(const json &item, std::vector<int> &rect) {
    const json *value = member(item, "rect");
    if (value == nullptr) {
        return true;
    }
    if (!value->is_array() || (value->size() != 4 && value->size() != 5)) {
        return false;
    }
    std::vector<int> parsed;
    parsed.reserve(value->size());
    for (size_t i = 0; i < value->size(); ++i) {
        const json &element = (*value)[i];
        if (!element.is_number()) {
            return false;
        }
        int component = 0;
        if (!parseIntComponent(element, component)) {
            return false;
        }
        parsed.push_back(component);
    }
    rect = parsed;
    return true;
}

inline MenuMapView parseMenuMap(const json &root) {
    MenuMapView out;
    const json *menu = member(root, "menuMap");
    if (menu == nullptr || !menu->is_object()) {
        return out;
    }
    out.present = true;
    out.map_asset_id = detail::str(*menu, "mapAssetId");
    out.focus_asset_id = detail::str(*menu, "focusAssetId");
    out.show_choice_labels = detail::boolean(*menu, "showChoiceLabels", true);
    // fadeMs 不能直接走 detail::integer：其 int 静态转换会让 4294967296
    // 这类值回绕为 0/正数，事后按 int 判范围已无法识破。这里先按 64 位读取，
    // 判定合法后再窄化；unsigned 先与 1000000ULL 比较，避免转成 long long
    // 时触发实现定义行为（例如超过 LONG_MAX 的值）。
    const json *fade = member(*menu, "fadeMs");
    if (fade != nullptr) {
        if (fade->is_number_unsigned()) {
            const unsigned long long raw = fade->get<unsigned long long>();
            if (raw <= 1000000ULL) {
                out.fade_ms = static_cast<int>(raw);
            }
        } else if (fade->is_number_integer()) {
            const long long raw = fade->get<long long>();
            if (raw >= 0 && raw <= 1000000LL) {
                out.fade_ms = static_cast<int>(raw);
            }
        }
    }
    const json *items = member(*menu, "items");
    if (items == nullptr || !items->is_array()) {
        return out;
    }
    for (size_t i = 0; i < items->size(); ++i) {
        const json &item = (*items)[i];
        if (!item.is_object()) {
            continue;
        }
        MenuMapItemView parsed;
        if (!parseMenuMapRect(item, parsed.rect)) {
            continue;
        }
        parsed.label = detail::str(item, "label");
        parsed.node = detail::str(item, "node");
        parsed.target = detail::str(item, "target");
        out.items.push_back(parsed);
    }
    return out;
}

inline SystemFlagsView parseSystemFlags(const json &root) {
    SystemFlagsView out;
    const json *flags = member(root, "systemFlags");
    if (flags == nullptr || !flags->is_object()) {
        return out;
    }
    out.save_present = detail::member(*flags, "saveEnabled") != nullptr;
    out.load_present = detail::member(*flags, "loadEnabled") != nullptr;
    out.save_enabled = detail::boolean(*flags, "saveEnabled", true);
    out.load_enabled = detail::boolean(*flags, "loadEnabled", true);
    out.unlock_cg_ids = detail::stringArray(*flags, "unlockCgIds");
    out.unlock_memory_ids = detail::stringArray(*flags, "unlockMemoryIds");
    return out;
}

} // namespace detail

// 解析失败返回 valid=false 的空视图；不抛异常，坏数据不会打断状态机。
inline ContentView parseContent(const std::string &raw) {
    ContentView view;
    if (raw.empty()) {
        return view;
    }
    const nlohmann::json doc = nlohmann::json::parse(raw, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        return view;
    }
    view.valid = true;
    view.scene = detail::parseScene(doc);
    view.audio = detail::parseAudio(doc);
    view.media = detail::parseMedia(doc);
    view.dialogue = detail::parseDialogue(doc);
    view.interaction = detail::parseInteraction(doc);
    view.system_flags = detail::parseSystemFlags(doc);
    view.menu_map = detail::parseMenuMap(doc);
    return view;
}

} // namespace presentation
