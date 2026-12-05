// test_presentation.cpp —— 表现层 content 解析与音效触发规则的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表，
// 避免与既有构建入口冲突（graph_check 也不在该列表里）。
#include "test_harness.h"

#include <limits>
#include <string>
#include <vector>

#include "presentation/content.h"
#include "presentation/cue.h"

namespace {

using presentation::ContentView;
using presentation::SeCue;
using presentation::SeTriggerMode;
using presentation::SkipPolicy;
using presentation::TypewriterCueDispatcher;
using presentation::parseContent;

struct PlayLog {
    std::vector<std::string> ids;
    std::vector<double> volumes;
};

void recordPlay(const std::string &asset_id, double volume, void *context) {
    PlayLog *log = static_cast<PlayLog *>(context);
    log->ids.push_back(asset_id);
    log->volumes.push_back(volume);
}

SeCue makeCue(const std::string &id, SeTriggerMode mode, SkipPolicy policy,
              std::size_t char_index = 0, int after_ms = 0) {
    SeCue cue;
    cue.asset_id = id;
    cue.mode = mode;
    cue.skip_policy = policy;
    cue.char_index = char_index;
    cue.after_ms = after_ms;
    cue.volume = 0.5;
    return cue;
}

} // namespace

TEST(presentation_parse_v31_content) {
    const std::string raw =
        "{\"scene\":{\"background\":{\"assetId\":\"bg_rooftop\","
        "\"transition\":{\"type\":\"crossfade\",\"durationMs\":600}},"
        "\"cg\":{\"assetId\":\"cg_001\"},"
        "\"characters\":[{\"slot\":\"center\",\"actorId\":\"aya\","
        "\"appearanceId\":\"aya_smile\",\"motion\":\"hop\",\"dimmed\":true}],"
        "\"screenEffects\":[{\"type\":\"flash\",\"color\":\"#FFFFFF\","
        "\"durationMs\":180,\"timing\":\"on_enter\"}]},"
        "\"audio\":{\"bgm\":{\"policy\":\"play\",\"assetId\":\"bgm_01\","
        "\"fadeMs\":800,\"loop\":false},"
        "\"voice\":{\"assetId\":\"vo_042\",\"actorId\":\"aya\","
        "\"interruptPrevious\":false},"
        "\"seList\":[{\"assetId\":\"se_door\",\"volume\":0.9,"
        "\"onSkipPolicy\":\"play_last\","
        "\"trigger\":{\"mode\":\"at_char\",\"charIndex\":6}}]},"
        "\"media\":{\"video\":{\"assetId\":\"vid_01\",\"mode\":\"blocking\","
        "\"skippable\":true,\"muteBgmWhilePlaying\":true},"
        "\"titleCard\":{\"text\":\"第二章\",\"durationMs\":2200,\"skippable\":true}},"
        "\"dialogue\":{\"speaker\":\"绫\",\"speakerId\":\"aya\","
        "\"text\":\"你终于来了。\",\"pacing\":{\"type\":\"wait_input\","
        "\"autoDelayMs\":1200}},"
        "\"interaction\":{\"choiceStyle\":\"hotspot_map\","
        "\"mapAssetId\":\"map_01\",\"allowSkip\":false,\"allowAuto\":false,"
        "\"allowHistory\":false},"
        "\"systemFlags\":{\"saveEnabled\":false,\"loadEnabled\":true,"
        "\"unlockCgIds\":[\"cg_001\"],\"unlockMemoryIds\":[\"mem_01\"]}}";

    const ContentView view = parseContent(raw);
    CHECK(view.valid);
    CHECK(view.scene.background.present);
    CHECK(view.scene.background.asset_id == "bg_rooftop");
    CHECK(view.scene.background.transition.duration_ms == 600);
    CHECK(view.scene.cg_present && view.scene.cg_asset_id == "cg_001");
    CHECK(view.scene.characters.size() == 1);
    CHECK(view.scene.characters[0].slot == "center");
    CHECK(view.scene.characters[0].dimmed);
    CHECK(view.scene.screen_effects.size() == 1);
    CHECK(view.scene.screen_effects[0].timing == "on_enter");

    CHECK(view.audio.bgm.present && view.audio.bgm.policy == "play");
    CHECK(view.audio.bgm.fade_ms == 800 && !view.audio.bgm.loop);
    CHECK(view.audio.voice.present && view.audio.voice.asset_id == "vo_042");
    CHECK(!view.audio.voice.interrupt_previous);
    CHECK(view.audio.se_list.size() == 1);
    CHECK(view.audio.se_list[0].mode == SeTriggerMode::AtChar);
    CHECK(view.audio.se_list[0].char_index == 6);
    CHECK(view.audio.se_list[0].skip_policy == SkipPolicy::PlayLast);
    CHECK(view.audio.se_list[0].volume == 0.9);

    CHECK(view.media.video.present && view.media.video.skippable);
    CHECK(view.media.video.mute_bgm_while_playing);
    CHECK(view.media.title_card.present && view.media.title_card.duration_ms == 2200);
    CHECK(view.dialogue.present && view.dialogue.speaker == "绫");
    CHECK(view.dialogue.auto_delay_ms == 1200 && view.dialogue.present);
    CHECK(view.interaction.choice_style == "hotspot_map");
    CHECK(view.interaction.map_asset_id == "map_01");
    CHECK(!view.interaction.allow_skip && !view.interaction.allow_auto);
    CHECK(view.system_flags.save_present && !view.system_flags.save_enabled);
    CHECK(view.system_flags.load_enabled);
    CHECK(view.system_flags.unlock_cg_ids.size() == 1);
    CHECK(view.system_flags.unlock_memory_ids[0] == "mem_01");
}

TEST(presentation_ignores_non_contract_payload) {
    // 框架只认 v3.1 契约：旧式 title/lines 不是对白指令，
    // 解析器必须保持沉默，把转换责任留给迁移器。
    const std::string raw =
        "{\"title\":\"旧剧本节点\",\"source_node_type\":\"纯顺序\","
        "\"lines\":[{\"line\":1,\"zh\":\"第一句\",\"jp\":\"一句目\"},"
        "{\"line\":2,\"jp\":\"二句目\"},{\"line\":3,\"zh\":\"第三句\"}],"
        "\"unknown_module\":{\"anything\":true}}";
    const ContentView view = parseContent(raw);
    CHECK(view.valid);
    CHECK(!view.dialogue.present && view.dialogue.text.empty());
    CHECK(!view.audio.bgm.present && view.audio.se_list.empty());
    CHECK(!view.scene.background.present);
    CHECK(!view.system_flags.save_present && view.system_flags.save_enabled);
}

TEST(presentation_parse_bad_json_is_invalid) {
    CHECK(!parseContent(std::string()).valid);
    CHECK(!parseContent(std::string("{ not json")).valid);
    CHECK(!parseContent(std::string("[]")).valid);
    const ContentView empty = parseContent(std::string("{}"));
    CHECK(empty.valid);
    CHECK(!empty.dialogue.present && empty.interaction.choice_style == "list");
}

TEST(presentation_parse_content_root_menu_map) {
    const std::string raw = R"({"menuMap":{"mapAssetId":"menu_map","focusAssetId":"menu_map_focus","items":[{"label":"A","node":"N","target":"T","rect":[0,715,326,915,366]}]}})";
    const ContentView view = parseContent(raw);
    CHECK(view.valid);
    CHECK(view.menu_map.present);
    CHECK(view.menu_map.map_asset_id == "menu_map");
    CHECK(view.menu_map.focus_asset_id == "menu_map_focus");
    CHECK(view.menu_map.items.size() == 1);
    CHECK(view.menu_map.items[0].label == "A");
    CHECK(view.menu_map.items[0].node == "N");
    CHECK(view.menu_map.items[0].target == "T");
    CHECK(view.menu_map.items[0].rect.size() == 5);
    CHECK(view.menu_map.items[0].rect[0] == 0);
    CHECK(view.menu_map.items[0].rect[1] == 715);
    CHECK(view.menu_map.items[0].rect[2] == 326);
    CHECK(view.menu_map.items[0].rect[3] == 915);
    CHECK(view.menu_map.items[0].rect[4] == 366);
}

TEST(presentation_parse_menu_map_ignores_interaction_scoped) {
    const std::string raw = R"({"interaction":{"menuMap":{"mapAssetId":"menu_map","items":[{"label":"A","node":"N","target":"T","rect":[0,715,326,915,366]}]}}})";
    const ContentView view = parseContent(raw);
    CHECK(view.valid);
    CHECK(view.interaction.present);
    CHECK(!view.menu_map.present);
}

TEST(presentation_parse_menu_map_show_choice_labels_defaults_true) {
    const std::string raw = R"({"menuMap":{"mapAssetId":"m","items":[]}})";
    const ContentView view = parseContent(raw);
    CHECK(view.menu_map.present);
    CHECK(view.menu_map.show_choice_labels);
}

TEST(presentation_parse_menu_map_show_choice_labels_false) {
    const std::string raw = R"({"menuMap":{"showChoiceLabels":false,"items":[]}})";
    const ContentView view = parseContent(raw);
    CHECK(view.menu_map.present);
    CHECK(!view.menu_map.show_choice_labels);
}

TEST(presentation_parse_menu_map_show_choice_labels_non_bool_falls_back_true) {
    const std::string raw = R"({"menuMap":{"showChoiceLabels":"false","items":[]}})";
    const ContentView view = parseContent(raw);
    CHECK(view.menu_map.present);
    CHECK(view.menu_map.show_choice_labels);
}

TEST(presentation_parse_menu_map_invalid_rect_skips_item) {
    const std::string raw = R"({"menuMap":{"mapAssetId":"menu_map","items":[{"label":"A","node":"N","target":"T","rect":[0,715,326]}]}})";
    const ContentView view = parseContent(raw);
    CHECK(view.valid);
    CHECK(view.menu_map.present);
    CHECK(view.menu_map.items.empty());
}

TEST(presentation_parse_menu_map_rect_rejects_out_of_range_numbers) {
    const std::string raw = R"({"menuMap":{"items":[
        {"label":"ok","rect":[0,10,20,30,40]},
        {"label":"too_big_signed","rect":[0,2147483648,0,10,10]},
        {"label":"too_big_unsigned","rect":[0,18446744073709551615,0,10,10]},
        {"label":"too_small","rect":[0,-2147483649,0,10,10]},
        {"label":"fraction","rect":[0,10.5,20,30,40]},
        {"label":"non_number","rect":[0,"10",20,30,40]},
        {"label":"ok2","rect":[1,100,200,300,400]}
    ]}})";
    const ContentView view = parseContent(raw);
    CHECK(view.valid);
    CHECK(view.menu_map.present);
    CHECK(view.menu_map.items.size() == 2);
    CHECK(view.menu_map.items[0].label == "ok");
    CHECK(view.menu_map.items[0].rect[1] == 10);
    CHECK(view.menu_map.items[1].label == "ok2");
    CHECK(view.menu_map.items[1].rect[4] == 400);
}

TEST(presentation_parse_menu_map_rect_accepts_int_boundaries) {
    const std::string raw = R"({"menuMap":{"items":[{"label":"edge","rect":[2147483647,-2147483648,0,10,10]}]}})";
    const ContentView view = parseContent(raw);
    CHECK(view.valid);
    CHECK(view.menu_map.items.size() == 1);
    CHECK(view.menu_map.items[0].rect[0] == std::numeric_limits<int>::max());
    CHECK(view.menu_map.items[0].rect[1] == std::numeric_limits<int>::min());
}

TEST(presentation_parse_choice_actions_whitelist) {
    const std::string raw = R"({"interaction":{"choiceActions":["","load","jump","quit"]}})";
    const ContentView view = parseContent(raw);
    CHECK(view.valid);
    CHECK(view.interaction.present);
    CHECK(view.interaction.choice_actions.size() == 4);
    CHECK(view.interaction.choice_actions[0] == "");
    CHECK(view.interaction.choice_actions[1] == "load");
    CHECK(view.interaction.choice_actions[2] == "jump");
    CHECK(view.interaction.choice_actions[3] == "quit");
}

TEST(presentation_choice_style_map_and_hotspot_map) {
    const ContentView list_view = parseContent(R"({"interaction":{"choiceStyle":"map"}})");
    CHECK(list_view.valid);
    CHECK(list_view.interaction.choice_style == "map");
    const ContentView hotspot_view = parseContent(R"({"interaction":{"choiceStyle":"hotspot_map"}})");
    CHECK(hotspot_view.valid);
    CHECK(hotspot_view.interaction.choice_style == "hotspot_map");
}

TEST(presentation_cue_at_char_triggers_once) {
    PlayLog log;
    TypewriterCueDispatcher dispatcher;
    std::vector<SeCue> cues;
    cues.push_back(makeCue("se2", SeTriggerMode::AtChar, SkipPolicy::Skip, 2));
    cues.push_back(makeCue("se5", SeTriggerMode::AtChar, SkipPolicy::Skip, 5));
    dispatcher.configure(cues, recordPlay, &log);

    dispatcher.onCharRevealed(1);
    CHECK(log.ids.empty());
    dispatcher.onCharRevealed(2);
    CHECK(log.ids.size() == 1 && log.ids[0] == "se2");
    dispatcher.onCharRevealed(7);
    CHECK(log.ids.size() == 2 && log.ids[1] == "se5");
    CHECK(log.volumes[1] == 0.5);
    dispatcher.onCharRevealed(7);
    dispatcher.onCharRevealed(20);
    CHECK(log.ids.size() == 2 && dispatcher.triggeredCount() == 2);
}

TEST(presentation_cue_immediate_and_after_ms) {
    PlayLog log;
    TypewriterCueDispatcher dispatcher;
    std::vector<SeCue> cues;
    cues.push_back(makeCue("se_now", SeTriggerMode::Immediate, SkipPolicy::Skip));
    cues.push_back(makeCue("se_later", SeTriggerMode::AfterMs, SkipPolicy::Skip, 0, 300));
    dispatcher.configure(cues, recordPlay, &log);

    dispatcher.onEnter();
    CHECK(log.ids.size() == 1 && log.ids[0] == "se_now");
    dispatcher.advanceTime(100);
    CHECK(log.ids.size() == 1);
    dispatcher.advanceTime(200);
    CHECK(log.ids.size() == 2 && log.ids[1] == "se_later");
    dispatcher.advanceTime(500);
    CHECK(log.ids.size() == 2 && dispatcher.triggeredCount() == 2);
}

TEST(presentation_cue_instant_reveal_policies) {
    PlayLog log;
    TypewriterCueDispatcher dispatcher;
    std::vector<SeCue> cues;
    cues.push_back(makeCue("a", SeTriggerMode::AtChar, SkipPolicy::PlayAll, 1));
    cues.push_back(makeCue("c", SeTriggerMode::AtChar, SkipPolicy::Skip, 2));
    cues.push_back(makeCue("b", SeTriggerMode::AtChar, SkipPolicy::PlayLast, 3));
    dispatcher.configure(cues, recordPlay, &log);

    dispatcher.onInstantReveal(false);
    CHECK(log.ids.size() == 2 && log.ids[0] == "a" && log.ids[1] == "b");
    CHECK(dispatcher.triggeredCount() == 3);

    PlayLog skip_log;
    TypewriterCueDispatcher skip_dispatcher;
    skip_dispatcher.configure(cues, recordPlay, &skip_log);
    skip_dispatcher.onInstantReveal(true);
    CHECK(skip_log.ids.empty());
    CHECK(skip_dispatcher.triggeredCount() == 3);

    PlayLog plain_log;
    TypewriterCueDispatcher plain_dispatcher;
    std::vector<SeCue> plain;
    plain.push_back(makeCue("x", SeTriggerMode::AtChar, SkipPolicy::Skip, 1));
    plain_dispatcher.configure(plain, recordPlay, &plain_log);
    plain_dispatcher.onInstantReveal(false);
    CHECK(plain_log.ids.empty() && plain_dispatcher.triggeredCount() == 1);
}

TEST(presentation_cue_unknown_mode_never_fires) {
    PlayLog log;
    TypewriterCueDispatcher dispatcher;
    std::vector<SeCue> cues;
    cues.push_back(makeCue("bad", SeTriggerMode::Unknown, SkipPolicy::Skip, 1));
    dispatcher.configure(cues, recordPlay, &log);
    dispatcher.onEnter();
    dispatcher.advanceTime(10000);
    dispatcher.onCharRevealed(100);
    CHECK(log.ids.empty() && dispatcher.triggeredCount() == 0);
}
