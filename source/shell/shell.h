// shell.h —— 平台无关 Shell 状态机（header-only）
// 不依赖 SDL / libnx / switch.h / assets.h；平台层只负责把输入喂给 handle 并渲染 view。
#pragma once
#include "core/manager.h"
#include "manifest/manifest.h"

#include <cstddef>
#include <string>
#include <vector>

namespace shell {

struct PackDescriptor {
    std::string root;
    std::string title;
    std::string font;
    std::vector<CreditLine> credits;
};

enum class ShellMode {
    Boot, PackSelect, Title, LoadGame, Gallery, Settings, Credits, Game, Fatal
};

enum class ShellInput { Up, Down, Left, Right, Confirm, Cancel };

enum class ShellActionKind { None, StartGame, LoadGame, Quit };

struct ShellAction {
    ShellActionKind kind = ShellActionKind::None;
    std::string pack_root;
    int slot = -1;
};

struct ShellSettings {
    int text_speed = 1;         // 0..3
    int bgm_volume = 80;        // 0..100，步长 10
    int se_volume = 80;         // 同上
    bool auto_advance = false;
};

struct ShellView {
    ShellMode mode = ShellMode::Boot;
    std::string pack_title;
    std::vector<std::string> items;  // 当前菜单/列表行
    size_t cursor = 0;
    ShellSettings settings;
    std::vector<std::string> gallery_lines;
    std::vector<std::string> credit_lines;
    std::string error;
    std::string hint;
};

namespace detail {

// 命名空间作用域的 const 对象具有内部链接，头文件被多个 TU include 不会违反 ODR
const char *const kTitleItems[] = {"新游戏", "读取", "鉴赏", "设置", "制作人员", "退出"};
const size_t kTitleItemCount = 6;
const size_t kLoadItemCount = 3;

inline std::vector<std::string> TitleItems() {
    return std::vector<std::string>(kTitleItems, kTitleItems + kTitleItemCount);
}

inline std::vector<std::string> LoadItems() {
    std::vector<std::string> items;
    items.push_back("槽位 1");
    items.push_back("槽位 2");
    items.push_back("槽位 3");
    return items;
}

} // namespace detail

class Shell {
  public:
    // 设置持久化由后续扩展 Shell 的任务接入；本任务只持有后端引用并给出默认值。
    explicit Shell(SaveBackend &settings_backend)
        : backend_(settings_backend) {}

    bool boot(const std::vector<PackDescriptor> &packs, std::string &error) {
        view_ = ShellView();
        packs_ = packs;
        selected_pack_root_.clear();
        slot_occupied_[0] = false;
        slot_occupied_[1] = false;
        slot_occupied_[2] = false;
        error.clear();

        if (packs.empty()) {
            view_.mode = ShellMode::Fatal;
            view_.error = "no playable packs found";
            error = view_.error;
            return false;
        }
        if (packs.size() == 1) {
            SelectPack(0);
            EnterTitle();
            return true;
        }

        view_.mode = ShellMode::PackSelect;
        for (size_t i = 0; i < packs_.size(); ++i) {
            view_.items.push_back(packs_[i].title);
        }
        view_.cursor = 0;
        return true;
    }

    ShellAction handle(ShellInput input) {
        switch (input) {
            case ShellInput::Up:
                Cycle(-1);
                break;
            case ShellInput::Down:
                Cycle(1);
                break;
            case ShellInput::Left:
            case ShellInput::Right:
                // 设置项调节由后续扩展任务接入
                break;
            case ShellInput::Confirm:
                return OnConfirm();
            case ShellInput::Cancel:
                OnCancel();
                break;
            default:
                break;
        }
        return ShellAction();
    }

    void setGlobalState(const GlobalState &global) {
        global_ = global;
    }

    void setSlotOccupancy(bool slot0, bool slot1, bool slot2) {
        slot_occupied_[0] = slot0;
        slot_occupied_[1] = slot1;
        slot_occupied_[2] = slot2;
    }

    void notifyGameReturned() {
        if (view_.mode == ShellMode::Game) {
            EnterTitle();
        }
    }

    const ShellView &view() const {
        return view_;
    }

  private:
    void Cycle(int delta) {
        if (view_.items.empty()) {
            return;
        }
        const size_t count = view_.items.size();
        if (delta > 0) {
            view_.cursor = (view_.cursor + 1) % count;
        } else {
            view_.cursor = (view_.cursor + count - 1) % count;
        }
    }

    void SelectPack(size_t index) {
        selected_pack_root_ = packs_[index].root;
        view_.pack_title = packs_[index].title;
    }

    void EnterTitle() {
        view_.mode = ShellMode::Title;
        view_.items = detail::TitleItems();
        view_.cursor = 0;
        view_.gallery_lines.clear();
        view_.credit_lines.clear();
        view_.error.clear();
        view_.hint.clear();
    }

    ShellAction OnConfirm() {
        ShellAction action;
        switch (view_.mode) {
            case ShellMode::PackSelect:
                if (view_.cursor < packs_.size()) {
                    SelectPack(view_.cursor);
                    EnterTitle();
                }
                break;
            case ShellMode::Title:
                switch (view_.cursor) {
                    case 0: // 新游戏
                        action.kind = ShellActionKind::StartGame;
                        action.pack_root = selected_pack_root_;
                        view_.mode = ShellMode::Game;
                        view_.items.clear();
                        break;
                    case 1: // 读取
                        view_.mode = ShellMode::LoadGame;
                        view_.items = detail::LoadItems();
                        view_.cursor = 0;
                        break;
                    case 2: // 鉴赏
                        view_.mode = ShellMode::Gallery;
                        view_.items.clear();
                        view_.cursor = 0;
                        break;
                    case 3: // 设置
                        view_.mode = ShellMode::Settings;
                        view_.items.clear();
                        view_.cursor = 0;
                        break;
                    case 4: // 制作人员
                        view_.mode = ShellMode::Credits;
                        view_.items.clear();
                        view_.cursor = 0;
                        break;
                    case 5: // 退出
                        action.kind = ShellActionKind::Quit;
                        break;
                    default:
                        break;
                }
                break;
            case ShellMode::LoadGame:
                if (view_.cursor < detail::kLoadItemCount && slot_occupied_[view_.cursor]) {
                    action.kind = ShellActionKind::LoadGame;
                    action.pack_root = selected_pack_root_;
                    action.slot = static_cast<int>(view_.cursor);
                    view_.mode = ShellMode::Game;
                    view_.items.clear();
                }
                break;
            case ShellMode::Gallery:
            case ShellMode::Settings:
            case ShellMode::Credits:
            case ShellMode::Game:
            case ShellMode::Boot:
            case ShellMode::Fatal:
            default:
                break;
        }
        return action;
    }

    void OnCancel() {
        switch (view_.mode) {
            case ShellMode::LoadGame:
            case ShellMode::Gallery:
            case ShellMode::Settings:
            case ShellMode::Credits:
                EnterTitle();
                break;
            default:
                break;
        }
    }

    SaveBackend &backend_;
    ShellView view_;
    std::vector<PackDescriptor> packs_;
    std::string selected_pack_root_;
    bool slot_occupied_[3];
    GlobalState global_;
};

} // namespace shell
