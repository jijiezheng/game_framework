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
    Status Load(const std::string &key, std::string &out) {
        std::map<std::string, std::string>::const_iterator it = store_.find(key);
        if (it == store_.end()) {
            return Status::NodeNotFound;
        }
        out = it->second;
        return Status::Ok;
    }

    Status Save(const std::string &key, const std::string &data) {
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

TEST(shell_pack_id_from_root_is_stable) {
    const std::string id = shell::PackIdFromRoot("packs/game-a");
    CHECK(id == "packs_game_a");
    CHECK(shell::PackIdFromRoot("packs/game-a") == id);
}
