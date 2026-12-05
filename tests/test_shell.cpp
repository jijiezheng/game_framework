// test_shell.cpp —— 平台无关 Shell 状态机与包索引单测（由 test_main.cpp 直接 include）
#include "test_harness.h"

#include "core/manager.h"
#include "shell/pack_index.h"
#include "shell/shell.h"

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
    MoveDown(shell, 3); // 新游戏 / 读取 / 鉴赏 / 设置
    CHECK(shell.handle(shell::ShellInput::Confirm).kind == shell::ShellActionKind::None);
    CHECK(shell.view().mode == shell::ShellMode::Settings);
}

void CheckDefaultSettings(const shell::ShellSettings &settings) {
    CHECK(settings.text_speed == 1);
    CHECK(settings.bgm_volume == 80);
    CHECK(settings.se_volume == 80);
    CHECK(!settings.auto_advance);
}

void CheckSortedGalleryLines(const shell::ShellView &view) {
    const char *const expected[] = {
        "结局: ending_a", "结局: ending_b",
        "CG: cg_a", "CG: cg_b",
        "已读: node_a", "已读: node_b"};
    const size_t count = sizeof(expected) / sizeof(expected[0]);
    CHECK(view.gallery_lines.size() == count);
    for (size_t i = 0; i < view.gallery_lines.size() && i < count; ++i) {
        CHECK(view.gallery_lines[i] == expected[i]);
    }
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
    CHECK(ui.view().items.size() == 6);
    CHECK(ui.view().items[0] == "新游戏");
    CHECK(ui.view().items[5] == "退出");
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

    // 六个菜单项：Down 六次回到第一项，Up 一次回到最后一项
    MoveDown(ui, 6);
    CHECK(ui.view().cursor == 0);
    ui.handle(shell::ShellInput::Up);
    CHECK(ui.view().cursor == 5);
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
    MoveDown(ui, 5);
    CHECK(ui.view().cursor == 5);
    const shell::ShellAction quit = ui.handle(shell::ShellInput::Confirm);
    CHECK(quit.kind == shell::ShellActionKind::Quit);
    CHECK(ui.view().mode == shell::ShellMode::Title);
}

TEST(shell_submenu_cancel_returns_title) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));

    const int entries[] = {2, 3, 4}; // 鉴赏 / 设置 / 制作人员
    const shell::ShellMode modes[] = {
        shell::ShellMode::Gallery, shell::ShellMode::Settings, shell::ShellMode::Credits};
    for (int i = 0; i < 3; ++i) {
        // 上一轮 Cancel 已回到 Title 且游标归零
        MoveDown(ui, entries[i]);
        const shell::ShellAction opened = ui.handle(shell::ShellInput::Confirm);
        CHECK(opened.kind == shell::ShellActionKind::None);
        CHECK(ui.view().mode == modes[i]);
        CHECK(ui.view().cursor == 0);
        ui.handle(shell::ShellInput::Cancel);
        CHECK(ui.view().mode == shell::ShellMode::Title);
        CHECK(ui.view().cursor == 0);
    }
}

TEST(shell_load_game_action_carries_slot) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));

    ui.setSlotOccupancy(false, true, false);
    MoveDown(ui, 1);
    CHECK(ui.view().cursor == 1);
    const shell::ShellAction opened = ui.handle(shell::ShellInput::Confirm);
    CHECK(opened.kind == shell::ShellActionKind::None);
    CHECK(ui.view().mode == shell::ShellMode::LoadGame);
    CHECK(ui.view().cursor == 0);
    CHECK(ui.view().items.size() == 3);

    // 空槽确认不产生动作，也不离开读取页
    CHECK(ui.handle(shell::ShellInput::Confirm).kind == shell::ShellActionKind::None);
    CHECK(ui.view().mode == shell::ShellMode::LoadGame);
    CHECK(ui.view().cursor == 0);

    ui.handle(shell::ShellInput::Down);
    CHECK(ui.view().cursor == 1);
    const shell::ShellAction loaded = ui.handle(shell::ShellInput::Confirm);
    CHECK(loaded.kind == shell::ShellActionKind::LoadGame);
    CHECK(loaded.slot == 1);
    CHECK(loaded.pack_root == "packs/alpha");
    CHECK(ui.view().mode == shell::ShellMode::Game);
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

TEST(shell_gallery_lists_sorted_global_state) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));

    GlobalState global;
    global.unlocked_endings.insert("ending_b");
    global.unlocked_endings.insert("ending_a");
    global.seen_cgs.insert("cg_b");
    global.seen_cgs.insert("cg_a");
    global.read_nodes.insert("node_b");
    global.read_nodes.insert("node_a");
    ui.setGlobalState(global);
    CheckSortedGalleryLines(ui.view());

    MoveDown(ui, 2); // 鉴赏
    CHECK(ui.handle(shell::ShellInput::Confirm).kind == shell::ShellActionKind::None);
    CHECK(ui.view().mode == shell::ShellMode::Gallery);
    CheckSortedGalleryLines(ui.view());
}

TEST(shell_boot_resets_gallery_between_packs) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;

    std::vector<shell::PackDescriptor> packs;
    packs.push_back(MakePack("packs/alpha", "Alpha"));
    CHECK(ui.boot(packs, error));

    GlobalState global;
    global.unlocked_endings.insert("A_END");
    global.seen_cgs.insert("A_CG");
    global.read_nodes.insert("A_NODE");
    ui.setGlobalState(global);
    MoveDown(ui, 2); // 鉴赏
    CHECK(ui.handle(shell::ShellInput::Confirm).kind == shell::ShellActionKind::None);
    CHECK(ui.view().mode == shell::ShellMode::Gallery);
    CHECK(ui.view().gallery_lines.size() == 3);
    CHECK(ui.view().gallery_lines[0] == "结局: A_END");

    // 同一实例重新 boot 到另一个包：旧包鉴赏数据不得残留
    packs[0] = MakePack("packs/beta", "Beta");
    CHECK(ui.boot(packs, error));
    CHECK(ui.view().mode == shell::ShellMode::Title);
    CHECK(ui.view().gallery_lines.empty());
    MoveDown(ui, 2);
    CHECK(ui.handle(shell::ShellInput::Confirm).kind == shell::ShellActionKind::None);
    CHECK(ui.view().mode == shell::ShellMode::Gallery);
    CHECK(ui.view().gallery_lines.empty());
}

TEST(shell_credits_fallback_and_pack_lines) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));

    MoveDown(ui, 4); // 制作人员
    CHECK(ui.handle(shell::ShellInput::Confirm).kind == shell::ShellActionKind::None);
    CHECK(ui.view().mode == shell::ShellMode::Credits);
    const size_t fallback_count = ui.view().credit_lines.size();
    CHECK(fallback_count == 2);
    if (fallback_count >= 2) {
        CHECK(ui.view().credit_lines[0] == "Alpha");
        CHECK(ui.view().credit_lines[1].find("框架署名") != std::string::npos);
    }

    ui.handle(shell::ShellInput::Cancel);
    CHECK(ui.view().mode == shell::ShellMode::Title);

    shell::PackDescriptor credited = MakePack("packs/credited", "Credited");
    CreditLine c1;
    c1.role = "程序";
    c1.name = "张三";
    CreditLine c2;
    c2.role = "美术";
    c2.name = "李四";
    credited.credits.push_back(c1);
    credited.credits.push_back(c2);
    std::vector<shell::PackDescriptor> packs;
    packs.push_back(credited);
    CHECK(ui.boot(packs, error));
    CHECK(ui.view().mode == shell::ShellMode::Title);

    MoveDown(ui, 4);
    CHECK(ui.handle(shell::ShellInput::Confirm).kind == shell::ShellActionKind::None);
    CHECK(ui.view().mode == shell::ShellMode::Credits);
    const size_t credited_count = ui.view().credit_lines.size();
    CHECK(credited_count == 2);
    if (credited_count >= 2) {
        CHECK(ui.view().credit_lines[0].find("程序") != std::string::npos);
        CHECK(ui.view().credit_lines[0].find("张三") != std::string::npos);
        CHECK(ui.view().credit_lines[1].find("美术") != std::string::npos);
        CHECK(ui.view().credit_lines[1].find("李四") != std::string::npos);
    }
}

TEST(shell_slot_occupancy_display) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));

    // 未调用 setSlotOccupancy 时三项均显示空
    MoveDown(ui, 1); // 读取
    CHECK(ui.handle(shell::ShellInput::Confirm).kind == shell::ShellActionKind::None);
    CHECK(ui.view().mode == shell::ShellMode::LoadGame);
    CHECK(ui.view().items.size() == 3);
    for (size_t i = 0; i < ui.view().items.size(); ++i) {
        CHECK(ui.view().items[i].find("空") != std::string::npos);
    }
    ui.handle(shell::ShellInput::Cancel);
    CHECK(ui.view().mode == shell::ShellMode::Title);

    // 调用后仅对应项为已保存
    ui.setSlotOccupancy(false, true, false);
    MoveDown(ui, 1);
    CHECK(ui.handle(shell::ShellInput::Confirm).kind == shell::ShellActionKind::None);
    CHECK(ui.view().items[0].find("空") != std::string::npos);
    CHECK(ui.view().items[1].find("已保存") != std::string::npos);
    CHECK(ui.view().items[2].find("空") != std::string::npos);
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

TEST(shell_save_game_enters_from_game_only) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));
    CHECK(ui.view().mode == shell::ShellMode::Title);

    ui.enterSaveGame();
    CHECK(ui.view().mode == shell::ShellMode::Title);

    const shell::ShellAction started = ui.handle(shell::ShellInput::Confirm);
    CHECK(started.kind == shell::ShellActionKind::StartGame);
    CHECK(ui.view().mode == shell::ShellMode::Game);

    ui.enterSaveGame();
    CHECK(ui.view().mode == shell::ShellMode::SaveGame);
    CHECK(ui.view().items.size() == 3);
    CHECK(ui.view().cursor == 0);
}

TEST(shell_save_confirm_yields_slot_and_stays) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));

    ui.setSlotOccupancy(true, false, false);
    ui.handle(shell::ShellInput::Confirm); // 新游戏 -> Game
    CHECK(ui.view().mode == shell::ShellMode::Game);
    ui.enterSaveGame();
    CHECK(ui.view().mode == shell::ShellMode::SaveGame);

    MoveDown(ui, 1);
    CHECK(ui.view().cursor == 1);
    const shell::ShellAction action = ui.handle(shell::ShellInput::Confirm);
    CHECK(action.kind == shell::ShellActionKind::SaveGame);
    CHECK(action.slot == 1);
    CHECK(!action.pack_root.empty());
    CHECK(action.pack_root == "packs/alpha");
    // 等 main 落盘结果，不自行离开保存菜单
    CHECK(ui.view().mode == shell::ShellMode::SaveGame);
}

TEST(shell_save_cancel_returns_to_game) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));

    ui.handle(shell::ShellInput::Confirm); // 新游戏 -> Game
    ui.enterSaveGame();
    CHECK(ui.view().mode == shell::ShellMode::SaveGame);
    CHECK(ui.view().items.size() == 3);

    ui.handle(shell::ShellInput::Cancel);
    CHECK(ui.view().mode == shell::ShellMode::Game);
    CHECK(ui.view().items.empty());
}

TEST(shell_save_failed_keeps_menu_with_reason) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));

    ui.handle(shell::ShellInput::Confirm); // 新游戏 -> Game
    ui.enterSaveGame();
    ui.notifySaveFailed("写入失败");
    CHECK(ui.view().mode == shell::ShellMode::SaveGame);
    CHECK(ui.view().error == "写入失败");

    ui.notifySaveDone();
    CHECK(ui.view().mode == shell::ShellMode::Game);
    CHECK(ui.view().error.empty());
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

TEST(shell_enter_load_game_only_in_game_mode) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));
    CHECK(ui.view().mode == shell::ShellMode::Title);

    ui.enterLoadGame();
    CHECK(ui.view().mode == shell::ShellMode::Title);

    CHECK(ui.handle(shell::ShellInput::Confirm).kind == shell::ShellActionKind::StartGame);
    CHECK(ui.view().mode == shell::ShellMode::Game);
    ui.enterLoadGame();
    CHECK(ui.view().mode == shell::ShellMode::LoadGame);
}

TEST(shell_load_game_action_returns_slot) {
    MemorySaveBackend backend;
    shell::Shell ui(backend);
    std::string error;
    CHECK(BootOnePack(ui, error));
    ui.handle(shell::ShellInput::Confirm); // 新游戏 -> Game

    ui.setSlotOccupancy(true, false, false);
    ui.enterLoadGame();
    CHECK(ui.view().mode == shell::ShellMode::LoadGame);
    CHECK(ui.view().items.size() == 3);

    const shell::ShellAction action = ui.handle(shell::ShellInput::Confirm);
    CHECK(action.kind == shell::ShellActionKind::LoadGame);
    CHECK(action.pack_root == "packs/alpha");
    CHECK(action.slot == 0);
    CHECK(ui.view().mode == shell::ShellMode::Game);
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
