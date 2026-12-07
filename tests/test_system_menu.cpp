// test_system_menu.cpp —— 系统菜单纯函数的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
#include "test_harness.h"

#include <string>
#include <vector>

#include "manifest/manifest.h"
#include "presentation/system_menu.h"

namespace {

using presentation::ApplySettingsAction;
using presentation::DefaultMenuItems;
using presentation::DefaultMenuTitle;
using presentation::IsMenuAction;
using presentation::IsSettingsAction;
using presentation::MenuPage;
using presentation::MenuSettings;
using presentation::ResolveMenuItems;
using presentation::SettingsMutation;
using presentation::SlotStatusText;
using presentation::WrapMenuCursor;

} // namespace

TEST(system_menu_cursor_wraps_both_ends) {
    // 主菜单默认六项：首项向上回末项、末项向下回首项
    CHECK(WrapMenuCursor(0, -1, 6) == 5);
    CHECK(WrapMenuCursor(5, 1, 6) == 0);
    // 中间项只走一步，不跳格
    CHECK(WrapMenuCursor(2, -1, 6) == 1);
    CHECK(WrapMenuCursor(2, 1, 6) == 3);
    // 存档/读档三槽与设置四项同样环绕
    CHECK(WrapMenuCursor(0, -1, 3) == 2);
    CHECK(WrapMenuCursor(2, 1, 3) == 0);
    CHECK(WrapMenuCursor(0, -1, 4) == 3);
    CHECK(WrapMenuCursor(3, 1, 4) == 0);
}

TEST(system_menu_cursor_empty_single_and_stale) {
    CHECK(WrapMenuCursor(0, -1, 0) == 0);
    CHECK(WrapMenuCursor(0, 1, 0) == 0);
    CHECK(WrapMenuCursor(0, -1, 1) == 0);
    CHECK(WrapMenuCursor(0, 1, 1) == 0);
    // 越界光标先规约到 0，再按方向移动
    CHECK(WrapMenuCursor(9, -1, 6) == 5);
    CHECK(WrapMenuCursor(9, 1, 6) == 1);
    // delta 为 0 时保持（越界时仍规约）
    CHECK(WrapMenuCursor(2, 0, 6) == 2);
    CHECK(WrapMenuCursor(9, 0, 6) == 0);
}

TEST(system_menu_action_whitelist) {
    CHECK(IsMenuAction("menu:save"));
    CHECK(IsMenuAction("menu:load"));
    CHECK(IsMenuAction("menu:auto"));
    CHECK(IsMenuAction("menu:settings"));
    CHECK(IsMenuAction("menu:skip"));

    CHECK(!IsMenuAction(""));
    CHECK(!IsMenuAction("menu:quit"));
    CHECK(!IsMenuAction("menu:save:0"));
    CHECK(!IsMenuAction("save:0"));
    CHECK(!IsMenuAction("MENU:SAVE"));
}

TEST(system_menu_default_items_six) {
    CHECK(DefaultMenuTitle() == "系统菜单");

    const std::vector<SystemMenuItem> items = DefaultMenuItems();
    CHECK(items.size() == 6);
    if (items.size() == 6) {
        CHECK(items[0].label == "存档");
        CHECK(items[0].action == "menu:save");
        CHECK(items[1].label == "读档");
        CHECK(items[1].action == "menu:load");
        CHECK(items[2].label == "自动推进");
        CHECK(items[2].action == "menu:auto");
        CHECK(items[3].label == "设置");
        CHECK(items[3].action == "menu:settings");
        CHECK(items[4].label == "极速");
        CHECK(items[4].action == "menu:skip");
    }

    const MenuSettings settings;
    CHECK(settings.text_speed == 1);
    CHECK(settings.bgm_volume == 80);
    CHECK(settings.se_volume == 80);
    CHECK(!settings.auto_advance);

    int page = static_cast<int>(MenuPage::Closed);
    CHECK(page == 0);
    page = static_cast<int>(MenuPage::Main);
    CHECK(page == 1);
    page = static_cast<int>(MenuPage::Save);
    CHECK(page == 2);
    page = static_cast<int>(MenuPage::Load);
    CHECK(page == 3);
    page = static_cast<int>(MenuPage::Settings);
    CHECK(page == 4);
}

TEST(system_menu_resolve_filters_unknown) {
    SystemMenuManifest absent;
    CHECK(ResolveMenuItems(absent).size() == 6);

    SystemMenuManifest manifest;
    manifest.present = true;
    manifest.items.push_back(SystemMenuItem{"存档2", "menu:save"});
    manifest.items.push_back(SystemMenuItem{"未知", "menu:quit"});
    manifest.items.push_back(SystemMenuItem{"", "menu:load"});
    manifest.items.push_back(SystemMenuItem{"", "menu:auto"});
    manifest.items.push_back(SystemMenuItem{"设置2", "menu:settings"});

    const std::vector<SystemMenuItem> items = ResolveMenuItems(manifest);
    CHECK(items.size() == 4);
    if (items.size() == 4) {
        CHECK(items[0].label == "存档2");
        CHECK(items[0].action == "menu:save");
        CHECK(items[1].label == "读档");
        CHECK(items[1].action == "menu:load");
        CHECK(items[2].label == "自动推进");
        CHECK(items[2].action == "menu:auto");
        CHECK(items[3].label == "设置2");
        CHECK(items[3].action == "menu:settings");
    }

    SystemMenuManifest all_unknown;
    all_unknown.present = true;
    all_unknown.items.push_back(SystemMenuItem{"未知", "quit"});
    CHECK(ResolveMenuItems(all_unknown).size() == 6);
}

TEST(system_menu_resolve_skip_custom_item_preserved) {
    SystemMenuManifest manifest;
    manifest.present = true;
    manifest.items.push_back(SystemMenuItem{"极速2", "menu:skip"});
    manifest.items.push_back(SystemMenuItem{"未知", "menu:quit"});

    const std::vector<SystemMenuItem> items = ResolveMenuItems(manifest);
    CHECK(items.size() == 1);
    if (items.size() == 1) {
        CHECK(items[0].label == "极速2");
        CHECK(items[0].action == "menu:skip");
    }
}

TEST(system_menu_resolve_skip_empty_label_fallback) {
    SystemMenuManifest manifest;
    manifest.present = true;
    manifest.items.push_back(SystemMenuItem{"", "menu:skip"});

    const std::vector<SystemMenuItem> items = ResolveMenuItems(manifest);
    CHECK(items.size() == 1);
    if (items.size() == 1) {
        CHECK(items[0].label == "极速");
        CHECK(items[0].action == "menu:skip");
    }
}

TEST(system_menu_settings_action_clamps) {
    CHECK(IsSettingsAction("set:text_speed:2"));
    CHECK(IsSettingsAction("set:bgm_volume:0"));
    CHECK(IsSettingsAction("set:se_volume:100"));
    CHECK(IsSettingsAction("set:auto:1"));
    CHECK(IsSettingsAction("set:text_speed:9")); // 越界仍是合法动作，由 Apply 夹住
    CHECK(!IsSettingsAction(""));
    CHECK(!IsSettingsAction("set:auto"));
    CHECK(!IsSettingsAction("set:auto:"));
    CHECK(!IsSettingsAction("set:unknown:1"));
    CHECK(!IsSettingsAction("set:auto:abc"));
    CHECK(!IsSettingsAction("set:auto:1:2"));
    CHECK(!IsSettingsAction("text_speed:2"));
    CHECK(!IsSettingsAction("set::1"));

    SettingsMutation mutation;
    CHECK(!mutation.changed);
    CHECK(mutation.text_speed == 1);
    CHECK(mutation.bgm_volume == 80);
    CHECK(mutation.se_volume == 80);
    CHECK(mutation.auto_value == 0);

    CHECK(ApplySettingsAction("set:text_speed:-3", mutation));
    CHECK(mutation.text_speed == 0);
    CHECK(mutation.changed);
    CHECK(ApplySettingsAction("set:text_speed:9", mutation));
    CHECK(mutation.text_speed == 3);

    CHECK(ApplySettingsAction("set:bgm_volume:150", mutation));
    CHECK(mutation.bgm_volume == 100);
    CHECK(ApplySettingsAction("set:bgm_volume:-1", mutation));
    CHECK(mutation.bgm_volume == 0);
    CHECK(ApplySettingsAction("set:se_volume:999999999999999999999", mutation));
    CHECK(mutation.se_volume == 100);
    CHECK(ApplySettingsAction("set:se_volume:-5", mutation));
    CHECK(mutation.se_volume == 0);

    CHECK(ApplySettingsAction("set:auto:7", mutation));
    CHECK(mutation.auto_value == 1);
    CHECK(ApplySettingsAction("set:auto:-1", mutation));
    CHECK(mutation.auto_value == 0);

    // 非法动作返回 false 且不改动 scratch 值
    CHECK(!ApplySettingsAction("set:unknown:1", mutation));
    CHECK(!ApplySettingsAction("set:auto:abc", mutation));
    CHECK(mutation.changed);
    CHECK(mutation.text_speed == 3);
    CHECK(mutation.bgm_volume == 0);
    CHECK(mutation.se_volume == 0);
    CHECK(mutation.auto_value == 0);
}

TEST(system_menu_slot_status_shows_save_time) {
    CHECK(SlotStatusText(false, "2026-12-08 00:13") == "空");
    CHECK(SlotStatusText(true, "") == "已保存");
    CHECK(SlotStatusText(true, "2026-12-08 00:13") == "已保存 2026-12-08 00:13");
}

TEST(system_menu_storyline_action_in_whitelist) {
    CHECK(IsMenuAction("menu:storyline"));
    CHECK(!IsMenuAction("menu:storyline:0"));
    CHECK(!IsMenuAction("MENU:STORYLINE"));
    CHECK(!IsMenuAction("menu:Storyline"));
}

TEST(system_menu_default_items_sixth_is_storyline) {
    const std::vector<SystemMenuItem> items = DefaultMenuItems();
    CHECK(items.size() == 6);
    if (items.size() == 6) {
        CHECK(items[5].label == "故事线");
        CHECK(items[5].action == "menu:storyline");
    }
}

TEST(system_menu_resolve_storyline_defaults_when_absent_or_all_unknown) {
    SystemMenuManifest absent;
    CHECK(ResolveMenuItems(absent).size() == 6);

    SystemMenuManifest all_unknown;
    all_unknown.present = true;
    all_unknown.items.push_back(SystemMenuItem{"未知", "menu:quit"});
    all_unknown.items.push_back(SystemMenuItem{"未知", "storyline"});
    const std::vector<SystemMenuItem> items = ResolveMenuItems(all_unknown);
    CHECK(items.size() == 6);
    if (items.size() == 6) {
        CHECK(items[5].label == "故事线");
        CHECK(items[5].action == "menu:storyline");
    }
}

TEST(system_menu_resolve_storyline_custom_label_preserved) {
    SystemMenuManifest manifest;
    manifest.present = true;
    manifest.items.push_back(SystemMenuItem{"线路甲", "menu:storyline"});
    manifest.items.push_back(SystemMenuItem{"未知", "menu:quit"});

    const std::vector<SystemMenuItem> items = ResolveMenuItems(manifest);
    CHECK(items.size() == 1);
    if (items.size() == 1) {
        CHECK(items[0].label == "线路甲");
        CHECK(items[0].action == "menu:storyline");
    }
}

TEST(system_menu_resolve_storyline_empty_label_fallback) {
    SystemMenuManifest manifest;
    manifest.present = true;
    manifest.items.push_back(SystemMenuItem{"", "menu:storyline"});

    const std::vector<SystemMenuItem> items = ResolveMenuItems(manifest);
    CHECK(items.size() == 1);
    if (items.size() == 1) {
        CHECK(items[0].label == "故事线");
        CHECK(items[0].action == "menu:storyline");
    }
}
