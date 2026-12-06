// test_shell.cpp —— 平台无关 Shell 状态机与包索引单测（由 test_main.cpp 直接 include）
#include "test_harness.h"

#include "core/manager.h"
#include "shell/pack_index.h"
#include "shell/shell.h"

#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace {

// 测试专用内存后端：缺键返回 NodeNotFound，不使用 Task 2 的文件后端
class MemorySaveBackend : public SaveBackend {
  public:
    // 调用记录用于验证 Shell 确实读取了 "settings" 且读取失败不回写
    int load_count = 0;
    int save_count = 0;
    std::string last_load_key;
    std::string last_save_key;
    std::string last_saved_data;

    Status Load(const std::string &key, std::string &out) {
        ++load_count;
        last_load_key = key;
        std::map<std::string, std::string>::const_iterator it = store_.find(key);
        if (it == store_.end()) {
            return Status::NodeNotFound;
        }
        out = it->second;
        return Status::Ok;
    }

    Status Save(const std::string &key, const std::string &data) {
        ++save_count;
        last_save_key = key;
        last_saved_data = data;
        store_[key] = data;
        return Status::Ok;
    }

    Status Exists(const std::string &key, bool &out) {
        out = store_.find(key) != store_.end();
        return Status::Ok;
    }

  private:
    std::map<std::string, std::string> store_;
};

std::string readShellHeaderSource(const char *path) {
    std::ifstream file(path);
    return std::string((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());
}

shell::PackDescriptor MakePack(const std::string &root, const std::string &title) {
    shell::PackDescriptor pack;
    pack.root = root;
    pack.title = title;
    return pack;
}

shell::PackDescriptor MakeBootPack(const std::string &root,
                                   const std::string &title,
                                   const std::string &boot) {
    shell::PackDescriptor pack = MakePack(root, title);
    pack.boot = boot;
    return pack;
}

shell::PackDescriptor MakeUnplayablePack(const std::string &root,
                                         const std::string &title,
                                         const std::string &reason) {
    shell::PackDescriptor pack = MakePack(root, title);
    pack.playable = false;
    pack.block_reason = reason;
    return pack;
}

bool BootOnePack(shell::Shell &shell, std::string &error) {
    std::vector<shell::PackDescriptor> packs;
    packs.push_back(MakePack("packs/alpha", "Alpha"));
    return shell.boot(packs, error);
}

void MoveDown(shell::Shell &shell, int times) {
    for (int i = 0; i < times; ++i) {
        shell.handle(shell::ShellInput::Down);
    }
}

void EnterSettings(shell::Shell &shell) {
    MoveDown(shell, 1); // 新游戏 / 设置 / 退出
    CHECK(shell.handle(shell::ShellInput::Confirm).kind == shell::ShellActionKind::None);
    CHECK(shell.view().mode == shell::ShellMode::Settings);
}

void CheckDefaultSettings(const shell::ShellSettings &settings) {
    CHECK(settings.text_speed == 1);
    CHECK(settings.bgm_volume == 80);
    CHECK(settings.se_volume == 80);
    CHECK(!settings.auto_advance);
}

} // namespace

TEST(shell_boot_branches) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);

    std::string error = "sentinel";
    CHECK(!ui.boot(std::vector<shell::PackDescriptor>(), error));
    CHECK(ui.view().mode == shell::ShellMode::Fatal);
    CHECK(!ui.view().error.empty());

    error.clear();
    CHECK(BootOnePack(ui, error));
    CHECK(error.empty());
    CHECK(ui.view().mode == shell::ShellMode::Title);
    CHECK(ui.view().pack_title == "Alpha");
    CHECK(ui.view().cursor == 0);
    CHECK(ui.view().items.size() == 3);
    CHECK(ui.view().items[0] == "新游戏");
    CHECK(ui.view().items[1] == "设置");
    CHECK(ui.view().items[2] == "退出");
    CHECK(ui.view().settings.text_speed == 1);
    CHECK(ui.view().settings.bgm_volume == 80);
    CHECK(ui.view().settings.se_volume == 80);
    CHECK(!ui.view().settings.auto_advance);

    std::vector<shell::PackDescriptor> two;
    two.push_back(MakePack("packs/alpha", "Alpha"));
    two.push_back(MakePack("packs/beta", "Beta"));
    CHECK(ui.boot(two, error));
    CHECK(ui.view().mode == shell::ShellMode::PackSelect);
    CHECK(ui.view().items.size() == 2);
    CHECK(ui.view().items[0] == "Alpha");
    CHECK(ui.view().items[1] == "Beta");
}

TEST(shell_title_navigation_and_actions) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));

    const shell::ShellMode title_mode = ui.view().mode;
    CHECK(ui.handle(shell::ShellInput::Cancel).kind == shell::ShellActionKind::None);
    CHECK(ui.view().mode == title_mode);

    // 三个菜单项：Down 三次回到第一项，Up 一次回到最后一项
    MoveDown(ui, 3);
    CHECK(ui.view().cursor == 0);
    ui.handle(shell::ShellInput::Up);
    CHECK(ui.view().cursor == 2);
    ui.handle(shell::ShellInput::Down);
    CHECK(ui.view().cursor == 0);

    const shell::ShellAction start = ui.handle(shell::ShellInput::Confirm);
    CHECK(start.kind == shell::ShellActionKind::StartGame);
    CHECK(start.pack_root == "packs/alpha");
    CHECK(start.slot == -1);
    CHECK(ui.view().mode == shell::ShellMode::Game);
    CHECK(ui.handle(shell::ShellInput::Confirm).kind == shell::ShellActionKind::None);

    ui.notifyGameReturned();
    CHECK(ui.view().mode == shell::ShellMode::Title);
    CHECK(ui.view().cursor == 0);
    MoveDown(ui, 2);
    CHECK(ui.view().cursor == 2);
    const shell::ShellAction quit = ui.handle(shell::ShellInput::Confirm);
    CHECK(quit.kind == shell::ShellActionKind::Quit);
    CHECK(ui.view().mode == shell::ShellMode::Title);
}

TEST(shell_settings_cancel_returns_title) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));

    EnterSettings(ui);
    CHECK(ui.view().cursor == 0);
    ui.handle(shell::ShellInput::Cancel);
    CHECK(ui.view().mode == shell::ShellMode::Title);
    CHECK(ui.view().cursor == 0);
}

TEST(shell_pack_index_bad_version_fails) {
    shell::PackIndex index;
    std::string error;
    CHECK(!shell::LoadPackIndex("{\"index_version\":2,\"packs\":[]}", index, error));
    CHECK(!error.empty());
}

TEST(shell_pack_index_missing_packs_fails) {
    shell::PackIndex index;
    std::string error;
    CHECK(!shell::LoadPackIndex("{\"index_version\":1,\"packs\":\"nope\"}", index, error));
    CHECK(!error.empty());
    CHECK(!shell::LoadPackIndex("{\"index_version\":1}", index, error));
    CHECK(!error.empty());
}

TEST(shell_font_fallback_order) {
    std::vector<std::string> pack_fonts;
    pack_fonts.push_back("");
    pack_fonts.push_back("PackFont");
    pack_fonts.push_back("OtherFont");

    shell::PackIndex index;
    std::string error;
    CHECK(shell::LoadPackIndex(
        "{\"index_version\":1,\"packs\":[\"packs/alpha\",\"packs/beta\"],\"font\":\"IndexFont\"}",
        index, error));
    CHECK(error.empty());
    CHECK(index.roots.size() == 2);
    CHECK(index.roots[0] == "packs/alpha");
    CHECK(index.font == "IndexFont");
    CHECK(shell::ChooseShellFont(index, pack_fonts, "Fallback") == "IndexFont");

    index.font.clear();
    CHECK(shell::ChooseShellFont(index, pack_fonts, "Fallback") == "PackFont");

    pack_fonts[1].clear();
    CHECK(shell::ChooseShellFont(index, pack_fonts, "Fallback") == "OtherFont");

    pack_fonts[2].clear();
    CHECK(shell::ChooseShellFont(index, pack_fonts, "Fallback") == "Fallback");
}

TEST(choose_shell_font_source_tracks_font_provider) {
    shell::PackIndex index;
    std::vector<std::string> pack_fonts;
    pack_fonts.push_back("");
    pack_fonts.push_back("PackFont");
    pack_fonts.push_back("OtherFont");

    // 索引字体优先，但索引没有 font_size，字号回默认 30。
    index.font = "IndexFont";
    CHECK(shell::ChooseShellFontSource(index, pack_fonts) == -1);

    // 包字体场景：字号取提供字体的那个包。
    index.font.clear();
    CHECK(shell::ChooseShellFontSource(index, pack_fonts) == 1);

    pack_fonts[1].clear();
    CHECK(shell::ChooseShellFontSource(index, pack_fonts) == 2);

    pack_fonts[2].clear();
    CHECK(shell::ChooseShellFontSource(index, pack_fonts) == -1);
}

TEST(pack_index_pack_font_resolves_relative_to_pack_root) {
    CHECK(shell::ResolvePackFont("romfs:/packs/alpha", "font/alpha.otf") ==
          "romfs:/packs/alpha/font/alpha.otf");
    CHECK(shell::ResolvePackFont("romfs:/packs/beta/", "/font/beta.otf") ==
          "romfs:/packs/beta/font/beta.otf");
    CHECK(shell::ResolvePackFont("romfs:/packs/alpha", "").empty());
    CHECK(shell::ResolvePackFont("romfs:/packs/alpha", "romfs:/shared/font.otf") ==
          "romfs:/shared/font.otf");

    // 索引字体为空时，回退链选中的包字体必须是已按包根解析的路径
    shell::PackIndex index;
    std::vector<std::string> pack_fonts;
    pack_fonts.push_back(shell::ResolvePackFont("romfs:/packs/alpha", "font/alpha.otf"));
    CHECK(shell::ChooseShellFont(index, pack_fonts, "Fallback") ==
          "romfs:/packs/alpha/font/alpha.otf");
}

TEST(container_path_resolves_sd_absolute_without_romfs_prefix) {
    // 解耦部署：容器根可以在 SD 卡，索引/包路径可能是 sdmc: 或 romfs: 绝对 URI。
    // 绝对 URI 必须原样使用，不能被拼成 romfs:/sdmc:/...。
    CHECK(shell::ResolveContainerPath("sdmc:/game_dev/", "packs/index.json") ==
          "sdmc:/game_dev/packs/index.json");
    CHECK(shell::ResolveContainerPath("sdmc:/game_dev/", "sdmc:/other/manifest.json") ==
          "sdmc:/other/manifest.json");
    CHECK(shell::ResolveContainerPath("sdmc:/game_dev/", "romfs:/shared/font.ttf") ==
          "romfs:/shared/font.ttf");
    CHECK(shell::ResolveContainerPath("romfs:/", "packs/index.json") ==
          "romfs:/packs/index.json");
    CHECK(shell::ResolveContainerPath("sdmc:/game_dev/", "").empty());
}

TEST(pack_index_pack_font_accepts_sd_absolute_uri) {
    // ResolvePackFont 只认 romfs: 是解耦回归：sdmc: 绝对字体路径被错误拼到包根下。
    CHECK(shell::ResolvePackFont("sdmc:/game_dev/packs/a", "sdmc:/shared/font.ttf") ==
          "sdmc:/shared/font.ttf");
    CHECK(shell::ResolvePackFont("sdmc:/game_dev/packs/a", "font/a.ttf") ==
          "sdmc:/game_dev/packs/a/font/a.ttf");
    CHECK(shell::ResolvePackFont("sdmc:/game_dev/packs/a", "romfs:/shared/font.ttf") ==
          "romfs:/shared/font.ttf");
}

TEST(shell_pack_id_from_root_is_stable) {
    const std::string id = shell::PackIdFromRoot("packs/game-a");
    CHECK(id == "packs_game_a");
    CHECK(shell::PackIdFromRoot("packs/game-a") == id);
}

TEST(shell_settings_defaults_and_clamp) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));
    CheckDefaultSettings(ui.view().settings);

    EnterSettings(ui);
    CHECK(ui.view().items.size() == 4);

    // 文字速度 1 -> 2 -> 3 -> 钳制在 3
    for (int i = 0; i < 5; ++i) {
        ui.handle(shell::ShellInput::Right);
    }
    CHECK(ui.view().settings.text_speed == 3);

    // BGM 音量 80 -> 100 -> 钳制在 100
    ui.handle(shell::ShellInput::Down);
    for (int i = 0; i < 20; ++i) {
        ui.handle(shell::ShellInput::Right);
    }
    CHECK(ui.view().settings.bgm_volume == 100);

    // SE 音量 80 -> 0 -> 钳制在 0
    ui.handle(shell::ShellInput::Down);
    for (int i = 0; i < 20; ++i) {
        ui.handle(shell::ShellInput::Left);
    }
    CHECK(ui.view().settings.se_volume == 0);

    // 自动推进：Confirm 翻转开关
    ui.handle(shell::ShellInput::Down);
    CHECK(!ui.view().settings.auto_advance);
    ui.handle(shell::ShellInput::Confirm);
    CHECK(ui.view().settings.auto_advance);
}

TEST(shell_settings_confirm_increments_numeric) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));
    EnterSettings(ui);

    // A 键在数值项按 +1 步进并钳制，光标不移动
    ui.handle(shell::ShellInput::Confirm);
    CHECK(ui.view().settings.text_speed == 2);
    CHECK(ui.view().cursor == 0);
    ui.handle(shell::ShellInput::Confirm);
    CHECK(ui.view().settings.text_speed == 3);
    ui.handle(shell::ShellInput::Confirm);
    CHECK(ui.view().settings.text_speed == 3);

    ui.handle(shell::ShellInput::Down);
    ui.handle(shell::ShellInput::Confirm);
    CHECK(ui.view().settings.bgm_volume == 90);

    ui.handle(shell::ShellInput::Down);
    ui.handle(shell::ShellInput::Confirm);
    CHECK(ui.view().settings.se_volume == 90);

    CHECK(ui.view().hint.find("A:") != std::string::npos);
    CHECK(ui.view().hint.find("B:") != std::string::npos);
}

TEST(shell_settings_persist_roundtrip) {
    MemorySaveBackend backend;
    shell::Shell first(backend);
    std::string error;
    CHECK(BootOnePack(first, error));
    EnterSettings(first);
    first.handle(shell::ShellInput::Right);
    CHECK(first.view().settings.text_speed == 2);
    first.handle(shell::ShellInput::Cancel);
    CHECK(first.view().mode == shell::ShellMode::Title);

    CHECK(backend.save_count == 1);
    CHECK(backend.last_save_key == "settings");
    CHECK(backend.last_saved_data.find("\"text_speed\":2") != std::string::npos);
    CHECK(backend.last_saved_data.find("\"bgm_volume\":80") != std::string::npos);
    CHECK(backend.last_saved_data.find("\"se_volume\":80") != std::string::npos);
    CHECK(backend.last_saved_data.find("\"auto_advance\":false") != std::string::npos);

    shell::Shell second(backend);
    CHECK(BootOnePack(second, error));
    CHECK(second.view().settings.text_speed == 2);
    CHECK(second.view().settings.bgm_volume == 80);
    CHECK(second.view().settings.se_volume == 80);
    CHECK(!second.view().settings.auto_advance);
}

TEST(shell_settings_corrupt_falls_back) {
    MemorySaveBackend backend;
    CHECK(backend.Save("settings", "{") == Status::Ok);
    const int saves_before_construct = backend.save_count;

    shell::Shell ui(backend);
    CHECK(backend.load_count == 1);
    CHECK(backend.last_load_key == "settings");
    // 读取失败一律用默认值，且不把错误写回后端
    CHECK(backend.save_count == saves_before_construct);
    CheckDefaultSettings(ui.view().settings);

    std::string error;
    CHECK(BootOnePack(ui, error));
    CheckDefaultSettings(ui.view().settings);
}

TEST(shell_set_hint_is_visible) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));
    CHECK(ui.view().mode == shell::ShellMode::Title);
    CHECK(ui.view().hint.empty());

    ui.setHint("存档目录不可写，本次以临时存档运行");
    CHECK(ui.view().hint == "存档目录不可写，本次以临时存档运行");

    ui.setHint(std::string());
    CHECK(ui.view().hint.empty());
}

TEST(shell_boot_game_single_pack_skips_title) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    std::vector<shell::PackDescriptor> packs;
    packs.push_back(MakeBootPack("packs/alpha", "Alpha", "game"));
    CHECK(ui.boot(packs, error));
    CHECK(error.empty());
    CHECK(ui.view().mode == shell::ShellMode::Game);

    const shell::ShellAction start = ui.consumePendingStart();
    CHECK(start.kind == shell::ShellActionKind::StartGame);
    CHECK(start.pack_root == "packs/alpha");
    CHECK(start.slot == -1);
    CHECK(ui.consumePendingStart().kind == shell::ShellActionKind::None);
}

TEST(shell_boot_menu_single_pack_enters_title) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));
    CHECK(ui.view().mode == shell::ShellMode::Title);
    CHECK(ui.consumePendingStart().kind == shell::ShellActionKind::None);
}

TEST(shell_boot_game_multi_pack_skips_title) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    std::vector<shell::PackDescriptor> packs;
    packs.push_back(MakePack("packs/alpha", "Alpha"));
    packs.push_back(MakeBootPack("packs/beta", "Beta", "game"));
    CHECK(ui.boot(packs, error));
    CHECK(ui.view().mode == shell::ShellMode::PackSelect);

    ui.handle(shell::ShellInput::Down);
    const shell::ShellAction start = ui.handle(shell::ShellInput::Confirm);
    CHECK(start.kind == shell::ShellActionKind::StartGame);
    CHECK(start.pack_root == "packs/beta");
    CHECK(start.slot == -1);
    CHECK(ui.view().mode == shell::ShellMode::Game);
}

TEST(shell_boot_game_multi_pack_menu_fallback) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    std::vector<shell::PackDescriptor> packs;
    packs.push_back(MakeBootPack("packs/alpha", "Alpha", "game"));
    packs.push_back(MakePack("packs/beta", "Beta"));
    CHECK(ui.boot(packs, error));
    CHECK(ui.view().mode == shell::ShellMode::PackSelect);

    ui.handle(shell::ShellInput::Down); // 选中第二包（boot=="menu"）
    const shell::ShellAction action = ui.handle(shell::ShellInput::Confirm);
    CHECK(action.kind == shell::ShellActionKind::None);
    CHECK(ui.view().mode == shell::ShellMode::Title);
}

TEST(shell_boot_single_unplayable_enters_fatal) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error = "sentinel";
    const std::string reason = "[E] PACK_ENTRY_UNREADABLE script/x.json";
    std::vector<shell::PackDescriptor> packs;
    packs.push_back(MakeUnplayablePack("packs/broken", "Broken", reason));

    CHECK(!ui.boot(packs, error));
    CHECK(ui.view().mode == shell::ShellMode::Fatal);
    CHECK(ui.view().error == reason);
    CHECK(error == reason);
}

TEST(shell_boot_all_unplayable_enters_fatal) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error = "sentinel";
    const std::string first_reason = "[E] PACK_ENTRY_UNREADABLE script/a.json";
    std::vector<shell::PackDescriptor> packs;
    packs.push_back(MakeUnplayablePack("packs/a", "A", first_reason));
    packs.push_back(MakeUnplayablePack("packs/b", "B", "[E] PACK_MANIFEST_UNREADABLE manifest.json"));

    CHECK(!ui.boot(packs, error));
    CHECK(ui.view().mode == shell::ShellMode::Fatal);
    CHECK(ui.view().error == first_reason);
    CHECK(error == first_reason);
}

TEST(shell_packselect_marks_unplayable) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    std::vector<shell::PackDescriptor> packs;
    packs.push_back(MakeUnplayablePack("packs/broken", "Broken",
                                       "[E] PACK_ENTRY_UNREADABLE script/x.json"));
    packs.push_back(MakePack("packs/alpha", "Alpha"));

    CHECK(ui.boot(packs, error));
    CHECK(error.empty());
    CHECK(ui.view().mode == shell::ShellMode::PackSelect);
    CHECK(ui.view().items.size() == 2);
    CHECK(ui.view().items[0].find("[!] ") == 0);
    CHECK(ui.view().items[0].find("Broken") != std::string::npos);
    CHECK(ui.view().items[1].find("[!] ") == std::string::npos);
    CHECK(ui.view().items[1] == "Alpha");
}

TEST(shell_confirm_on_unplayable_pack_is_blocked) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    const std::string reason = "[E] PACK_ENTRY_UNREADABLE script/x.json";
    std::vector<shell::PackDescriptor> packs;
    packs.push_back(MakeUnplayablePack("packs/broken", "Broken", reason));
    packs.push_back(MakePack("packs/alpha", "Alpha"));

    CHECK(ui.boot(packs, error));
    CHECK(ui.view().cursor == 0);
    const shell::ShellAction action = ui.handle(shell::ShellInput::Confirm);
    CHECK(action.kind == shell::ShellActionKind::None);
    CHECK(ui.view().mode == shell::ShellMode::PackSelect);
    CHECK(ui.view().error == reason);
}

TEST(shell_confirm_on_unplayable_pack_without_reason_shows_fallback) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    std::vector<shell::PackDescriptor> packs;
    packs.push_back(MakeUnplayablePack("packs/broken", "Broken", ""));
    packs.push_back(MakePack("packs/alpha", "Alpha"));

    CHECK(ui.boot(packs, error));
    const shell::ShellAction action = ui.handle(shell::ShellInput::Confirm);
    CHECK(action.kind == shell::ShellActionKind::None);
    CHECK(ui.view().mode == shell::ShellMode::PackSelect);
    CHECK(ui.view().error == "no playable packs found");
}

TEST(shell_confirm_on_playable_pack_still_works) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    std::vector<shell::PackDescriptor> packs;
    packs.push_back(MakeUnplayablePack("packs/broken", "Broken",
                                       "[E] PACK_ENTRY_UNREADABLE script/x.json"));
    packs.push_back(MakePack("packs/alpha", "Alpha"));

    CHECK(ui.boot(packs, error));
    ui.handle(shell::ShellInput::Down);
    CHECK(ui.view().cursor == 1);
    const shell::ShellAction action = ui.handle(shell::ShellInput::Confirm);
    CHECK(action.kind == shell::ShellActionKind::None);
    CHECK(ui.view().mode == shell::ShellMode::Title);
    CHECK(ui.view().pack_title == "Alpha");
    CHECK(ui.consumePendingStart().kind == shell::ShellActionKind::None);

    // boot=="game" 的可玩包仍直接产出 StartGame，不因同列表存在坏包而回归
    std::vector<shell::PackDescriptor> game_packs;
    game_packs.push_back(MakeUnplayablePack("packs/broken", "Broken",
                                            "[E] PACK_ENTRY_UNREADABLE script/x.json"));
    game_packs.push_back(MakeBootPack("packs/beta", "Beta", "game"));
    CHECK(ui.boot(game_packs, error));
    ui.handle(shell::ShellInput::Down);
    const shell::ShellAction start = ui.handle(shell::ShellInput::Confirm);
    CHECK(start.kind == shell::ShellActionKind::StartGame);
    CHECK(start.pack_root == "packs/beta");
    CHECK(ui.view().mode == shell::ShellMode::Game);
}

TEST(shell_set_settings_refreshes_title_rows) {
    const std::string src = readShellHeaderSource("source/shell/shell.h");
    const std::string signature = "void setSettings(const ShellSettings &s)";
    const std::string::size_type begin = src.find(signature);
    const std::string::size_type end = src.find("const ShellView &view() const", begin);
    CHECK(begin != std::string::npos);
    CHECK(end != std::string::npos);
    if (begin == std::string::npos || end == std::string::npos) {
        return;
    }
    const std::string body = src.substr(begin, end - begin);
    CHECK(body.find("view_.settings = s;") != std::string::npos);
    CHECK(body.find("RefreshSettingsItems();") != std::string::npos);
    CHECK(body.find("view_.settings = s;") < body.find("RefreshSettingsItems();"));
}

TEST(shell_platform_slimmed_modes_and_actions) {
    // 平台化收缩：Shell 不再持有游戏内菜单 / 数据模式与动作
    std::ifstream file("source/shell/shell.h");
    const std::string src((std::istreambuf_iterator<char>(file)),
                          std::istreambuf_iterator<char>());
    const char *const removed_modes[] = {"LoadGame", "Gallery", "Credits", "SaveGame"};
    const char *const removed_actions[] = {"LoadGame", "SaveGame"};
    // 枚举声明段：从 "enum class ShellMode" 到 "// 必须先于 ShellAction"
    const std::string::size_type mode_begin = src.find("enum class ShellMode");
    const std::string::size_type mode_end = src.find("enum class ShellInput", mode_begin);
    const std::string mode_decl = src.substr(mode_begin, mode_end - mode_begin);
    for (int i = 0; i < 4; ++i) {
        CHECK(mode_decl.find(removed_modes[i]) == std::string::npos);
    }
    const std::string::size_type action_begin = src.find("enum class ShellActionKind");
    const std::string::size_type action_end = src.find("struct ShellAction", action_begin);
    const std::string action_decl = src.substr(action_begin, action_end - action_begin);
    for (int i = 0; i < 2; ++i) {
        CHECK(action_decl.find(removed_actions[i]) == std::string::npos);
    }
    CHECK(src.find("const char *const kTitleItems[] = {\"新游戏\", \"设置\", \"退出\"};") !=
          std::string::npos);
}
