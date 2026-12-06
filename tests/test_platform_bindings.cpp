// test_platform_bindings.cpp —— 平台数据占位符替换与解析单测（由 test_main.cpp 直接 include）
#include "test_harness.h"

#include "presentation/content.h"
#include "presentation/platform_bindings.h"

#include <fstream>
#include <iterator>
#include <map>
#include <string>

namespace {

presentation::ContentView ParseInteraction(const std::string &interaction_raw) {
    const std::string raw = std::string("{\"interaction\":") + interaction_raw + "}";
    return presentation::parseContent(raw);
}

std::string ReadSource(const char *path) {
    std::ifstream file(path);
    return std::string((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());
}

std::string BindingValue(const presentation::ContentView &view, const char *key) {
    const std::map<std::string, std::string>::const_iterator it =
        view.interaction.platform_bindings.find(key);
    return it == view.interaction.platform_bindings.end() ? std::string() : it->second;
}

} // namespace

TEST(platform_bindings_apply_replaces_declared_placeholders) {
    std::map<std::string, std::string> values;
    values["{slot0}"] = "已保存";
    values["{global.endings}"] = "A, B";
    CHECK(presentation::ApplyBindings("槽1 {slot0} / 结局 {global.endings}", values) ==
          "槽1 已保存 / 结局 A, B");
}

TEST(platform_bindings_apply_keeps_undeclared_and_malformed) {
    std::map<std::string, std::string> values;
    values["{slot0}"] = "空";
    CHECK(presentation::ApplyBindings("{slot1} {slot0} {unknown}", values) ==
          "{slot1} 空 {unknown}");
    CHECK(presentation::ApplyBindings("{slot0", values) == "{slot0");
    CHECK(presentation::ApplyBindings("slot0}", values) == "slot0}");
    CHECK(presentation::ApplyBindings("{}", values) == "{}");
}

TEST(platform_bindings_apply_handles_repeats_and_empty) {
    std::map<std::string, std::string> values;
    values["{s}"] = "X";
    CHECK(presentation::ApplyBindings("{s}{s}{s}", values) == "XXX");
    CHECK(presentation::ApplyBindings("plain", values) == "plain");
    values.clear();
    CHECK(presentation::ApplyBindings("{slot0}", values) == "{slot0}");
}

TEST(platform_bindings_apply_unknown_key_inside_braces_kept) {
    std::map<std::string, std::string> values;
    values["{slot0}"] = "空";
    // 命中已知占位符后继续扫描，未知占位符保留原文
    CHECK(presentation::ApplyBindings("{slot0}|{slot2}", values) == "空|{slot2}");
}

TEST(platform_bindings_parse_declares_placeholder_to_source_key) {
    const presentation::ContentView v = ParseInteraction(
        R"({"platformBindings":{"{slot0}":"slot.0.status","{slot1}":"slot.1.status",)"
        R"("{ends}":"global.endings"}})");
    CHECK(v.valid);
    CHECK(v.interaction.present);
    CHECK(v.interaction.platform_bindings.size() == 3);
    CHECK(BindingValue(v, "{slot0}") == "slot.0.status");
    CHECK(BindingValue(v, "{slot1}") == "slot.1.status");
    CHECK(BindingValue(v, "{ends}") == "global.endings");
}

TEST(platform_bindings_parse_rejects_bad_shape) {
    // 非对象、非字符串值、非 {..} 占位符键一律忽略
    const presentation::ContentView v = ParseInteraction(
        R"({"platformBindings":{"{slot0}":"slot.0.status",)"
        R"("{bad}":12,"plain":"slot.1.status",)"
        R"("{nested{x}}":"global.cgs"}})");
    CHECK(v.valid);
    CHECK(v.interaction.platform_bindings.size() == 1);
    CHECK(BindingValue(v, "{slot0}") == "slot.0.status");
}

TEST(platform_bindings_parse_absent_is_empty) {
    const presentation::ContentView v = ParseInteraction(R"({"choiceActions":["quit"]})");
    CHECK(v.valid);
    CHECK(v.interaction.platform_bindings.empty());

    const presentation::ContentView empty;
    CHECK(empty.interaction.platform_bindings.empty());
}

TEST(platform_bindings_parse_unknown_source_key_kept_for_passthrough) {
    // 数据源键白名单由宿主消费时过滤；解析层只做形状校验，未知键原样保留
    const presentation::ContentView v = ParseInteraction(
        R"({"platformBindings":{"{x}":"future.source"}})");
    CHECK(v.valid);
    CHECK(BindingValue(v, "{x}") == "future.source");
}

TEST(platform_bindings_slot_status_key_parsing) {
    CHECK(presentation::SlotFromStatusKey("slot.0.status") == 0);
    CHECK(presentation::SlotFromStatusKey("slot.1.status") == 1);
    CHECK(presentation::SlotFromStatusKey("slot.2.status") == 2);
    CHECK(presentation::SlotFromStatusKey("slot.3.status") == -1);
    CHECK(presentation::SlotFromStatusKey("slot.-1.status") == -1);
    CHECK(presentation::SlotFromStatusKey("slot.01.status") == -1);
    CHECK(presentation::SlotFromStatusKey("slot.0.stat") == -1);
    CHECK(presentation::SlotFromStatusKey("SLOT.0.status") == -1);
    CHECK(presentation::SlotFromStatusKey("global.endings") == -1);
}

TEST(platform_bindings_no_core_field_leak) {
    // 核心类型不出现平台绑定字段：契约在表现层，核心只透传 content
    const std::string manager = ReadSource("source/core/manager.h");
    CHECK(manager.find("platform_bindings") == std::string::npos);
    CHECK(manager.find("platformBindings") == std::string::npos);
}

TEST(main_slimmed_to_platform_launcher) {
    // 平台化收缩：main 不再主动收集游戏数据、不再提供 X 键 / Shell 游戏内菜单
    const std::string main_src = ReadSource("source/main.cpp");
    const char *const removed[] = {
        "collectProgress", "CommitEndingToGlobal", "kInputSave",
        "enterSaveGame", "enterLoadGame", "ShellMode::Gallery",
        "ShellMode::Credits", "setGlobalState", "setSlotOccupancy"};
    for (int i = 0; i < 9; ++i) {
        CHECK(main_src.find(removed[i]) == std::string::npos);
    }
    // 系统动作分派改为带槽形式；平台数据注入在绑定包后
    CHECK(main_src.find("save:") != std::string::npos);
    CHECK(main_src.find("load:") != std::string::npos);
    CHECK(main_src.find("setPlatformBindings(") != std::string::npos);
    // 恢复路径三件套不变
    CHECK(main_src.find("attach(graph)") != std::string::npos);
    CHECK(main_src.find("LoadSlotSave(") != std::string::npos);
    CHECK(main_src.find("onAfterRestore(") != std::string::npos);
}

TEST(shellview_slimmed_to_platform_pages) {
    const std::string src = ReadSource("source/shellview.cpp");
    CHECK(src.find("ShellMode::Gallery") == std::string::npos);
    CHECK(src.find("ShellMode::Credits") == std::string::npos);
    CHECK(src.find("view.gallery_lines") == std::string::npos);
    CHECK(src.find("view.credit_lines") == std::string::npos);
}
