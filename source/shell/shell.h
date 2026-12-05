// shell.h —— 平台无关 Shell 状态机（header-only）
// 不依赖 SDL / libnx / switch.h / assets.h；平台层只负责把输入喂给 handle 并渲染 view。
#pragma once
#include "core/manager.h"
#include "manifest/manifest.h"

#include <json.hpp>

#include <cstddef>
#include <set>
#include <string>
#include <vector>

namespace shell {

struct PackDescriptor {
    std::string root;
    std::string title;
    std::string font;
    std::string boot = "menu";  // "menu" | "game"；"game" 表示启动后直接进游戏
    std::vector<CreditLine> credits;
    bool playable = true;       // false 仅当存在阻断级问题
    std::string block_reason;   // 单行摘要，如 "[E] PACK_ENTRY_UNREADABLE script/x.json"
};

enum class ShellMode {
    Boot, PackSelect, Title, LoadGame, Gallery, Settings, Credits, Game, Fatal, SaveGame
};

enum class ShellInput { Up, Down, Left, Right, Confirm, Cancel };

// 必须先于 ShellAction 定义：ShellAction::kind 使用本类型
enum class ShellActionKind { None, StartGame, LoadGame, Quit, SaveGame };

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

// 设置 JSON 的读写辅助。为避免与 pack_index.h 的 detail::FindMember 冲突，使用独立命名。
using SettingsJson = nlohmann::json;

inline const SettingsJson *FindSettingMember(const SettingsJson &obj, const char *key) {
    if (!obj.is_object()) {
        return nullptr;
    }
    SettingsJson::const_iterator it = obj.find(key);
    if (it == obj.end()) {
        return nullptr;
    }
    return &(*it);
}

inline int ClampInt(int value, int lo, int hi) {
    return value < lo ? lo : (value > hi ? hi : value);
}

inline int ReadClampedInt(const SettingsJson *node, int lo, int hi, int fallback) {
    if (node == nullptr || !node->is_number_integer()) {
        return fallback;
    }
    if (*node < SettingsJson(lo)) {
        return lo;
    }
    if (*node > SettingsJson(hi)) {
        return hi;
    }
    return node->get<int>();
}

// 读取失败（缺键、损坏、字段类型不符）一律返回默认值，不回写后端
inline ShellSettings LoadSettings(SaveBackend &backend) {
    ShellSettings settings;
    std::string raw;
    if (backend.Load("settings", raw) != Status::Ok) {
        return settings;
    }
    const SettingsJson doc = SettingsJson::parse(raw, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        return settings;
    }
    if (const SettingsJson *node = FindSettingMember(doc, "text_speed")) {
        settings.text_speed = ReadClampedInt(node, 0, 3, settings.text_speed);
    }
    if (const SettingsJson *node = FindSettingMember(doc, "bgm_volume")) {
        settings.bgm_volume = ReadClampedInt(node, 0, 100, settings.bgm_volume);
    }
    if (const SettingsJson *node = FindSettingMember(doc, "se_volume")) {
        settings.se_volume = ReadClampedInt(node, 0, 100, settings.se_volume);
    }
    if (const SettingsJson *node = FindSettingMember(doc, "auto_advance")) {
        if (node->is_boolean()) {
            settings.auto_advance = node->get<bool>();
        }
    }
    return settings;
}

inline std::string DumpSettings(const ShellSettings &settings) {
    SettingsJson doc;
    doc["text_speed"] = settings.text_speed;
    doc["bgm_volume"] = settings.bgm_volume;
    doc["se_volume"] = settings.se_volume;
    doc["auto_advance"] = settings.auto_advance;
    return doc.dump();
}

} // namespace detail

class Shell {
  public:
    explicit Shell(SaveBackend &settings_backend)
        : backend_(settings_backend) {
        view_.settings = detail::LoadSettings(backend_);
        RefreshSettingsItems();
    }

    bool boot(const std::vector<PackDescriptor> &packs, std::string &error) {
        // boot 重置视图，但设置由后端读取而来，必须跨 boot 保留
        const ShellSettings settings = view_.settings;
        view_ = ShellView();
        view_.settings = settings;
        packs_ = packs;
        selected_pack_root_.clear();
        pending_start_ = false;
        slot_occupied_[0] = false;
        slot_occupied_[1] = false;
        slot_occupied_[2] = false;
        // 鉴赏数据按包隔离：重新 boot 不得残留上一个包的全局状态
        global_ = GlobalState();
        RebuildGalleryLines();
        error.clear();

        if (packs.empty()) {
            view_.mode = ShellMode::Fatal;
            view_.error = "no playable packs found";
            error = view_.error;
            return false;
        }
        // 多包全部不可玩时没有可进入的目标，直接 Fatal；单包由下方分支的守卫处理
        if (packs.size() > 1) {
            bool any_playable = false;
            for (size_t i = 0; i < packs.size(); ++i) {
                if (packs[i].playable) {
                    any_playable = true;
                    break;
                }
            }
            if (!any_playable) {
                return FailBoot(error, packs[0].block_reason);
            }
        }
        if (packs.size() == 1) {
            if (!packs[0].playable) {
                return FailBoot(error, packs[0].block_reason);
            }
            SelectPack(0);
            if (packs[0].boot == "game") {
                // 跳过标题：必须先选包并进入 Game，再由平台消费待启动动作
                EnterGame();
                pending_start_ = true;
            } else {
                EnterTitle();
            }
            return true;
        }

        view_.mode = ShellMode::PackSelect;
        for (size_t i = 0; i < packs_.size(); ++i) {
            if (!packs_[i].playable) {
                view_.items.push_back("[!] " + packs_[i].title);
            } else {
                view_.items.push_back(packs_[i].title);
            }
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
                if (view_.mode == ShellMode::Settings) {
                    AdjustSetting(-1);
                }
                break;
            case ShellInput::Right:
                if (view_.mode == ShellMode::Settings) {
                    AdjustSetting(1);
                }
                break;
            case ShellInput::Confirm:
                if (view_.mode == ShellMode::Settings) {
                    ConfirmSetting();
                    break;
                }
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
        RebuildGalleryLines();
    }

    // 平台层展示用提示（存储降级警告等）；不参与状态机决策，EnterTitle 会清空
    void setHint(const std::string &hint) {
        view_.hint = hint;
    }

    void setSlotOccupancy(bool slot0, bool slot1, bool slot2) {
        slot_occupied_[0] = slot0;
        slot_occupied_[1] = slot1;
        slot_occupied_[2] = slot2;
        if (view_.mode == ShellMode::LoadGame || view_.mode == ShellMode::SaveGame) {
            RebuildLoadItems();
        }
    }

    void notifyGameReturned() {
        if (view_.mode == ShellMode::Game) {
            EnterTitle();
        }
    }

    // 启动声明为 game 时由平台取走一次性 StartGame 动作；取走后标志清空
    ShellAction consumePendingStart() {
        ShellAction action;
        if (!pending_start_) {
            return action;
        }
        pending_start_ = false;
        action.kind = ShellActionKind::StartGame;
        action.pack_root = selected_pack_root_;
        return action;
    }

    // 仅游戏内有效：打开槽位选择读取菜单，等待 Confirm 产出 LoadGame 动作
    void enterLoadGame() {
        if (view_.mode != ShellMode::Game) {
            return;
        }
        view_.mode = ShellMode::LoadGame;
        RebuildLoadItems();
        view_.cursor = 0;
        view_.error.clear();
        view_.hint = "A: 读取　B: 返回";
    }

    // 仅游戏内有效：打开槽位选择保存菜单，等待 Confirm 产出 SaveGame 动作
    void enterSaveGame() {
        if (view_.mode != ShellMode::Game) {
            return;
        }
        view_.mode = ShellMode::SaveGame;
        RebuildLoadItems();
        view_.cursor = 0;
        view_.error.clear();
        view_.hint = "A: 保存　B: 返回";
    }

    // 平台层落盘成功后调用：回到游戏并清掉菜单状态
    void notifySaveDone() {
        EnterGame();
    }

    // 平台层落盘失败后调用：保留菜单并显示错误原因
    void notifySaveFailed(const std::string &reason) {
        view_.error = reason;
    }

    const ShellView &view() const {
        return view_;
    }

  private:
    // 不可玩包原因兜底：与空包列表同文案；FailBoot 与 OnConfirm 共用，保证底栏永不空白
    static std::string SafeBlockReason(const std::string &reason) {
        return reason.empty() ? "no playable packs found" : reason;
    }

    bool FailBoot(std::string &error, const std::string &reason) {
        view_.mode = ShellMode::Fatal;
        view_.error = SafeBlockReason(reason);
        error = view_.error;
        return false;
    }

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

    void RefreshSettingsItems() {
        view_.items.clear();
        view_.items.push_back("文字速度: " + std::to_string(view_.settings.text_speed));
        view_.items.push_back("BGM 音量: " + std::to_string(view_.settings.bgm_volume));
        view_.items.push_back("SE 音量: " + std::to_string(view_.settings.se_volume));
        view_.items.push_back(std::string("自动推进: ") +
                              (view_.settings.auto_advance ? "开" : "关"));
    }

    void AdjustSetting(int step) {
        if (view_.cursor >= view_.items.size()) {
            return;
        }
        switch (view_.cursor) {
            case 0:
                view_.settings.text_speed =
                    detail::ClampInt(view_.settings.text_speed + step, 0, 3);
                break;
            case 1:
                view_.settings.bgm_volume =
                    detail::ClampInt(view_.settings.bgm_volume + step * 10, 0, 100);
                break;
            case 2:
                view_.settings.se_volume =
                    detail::ClampInt(view_.settings.se_volume + step * 10, 0, 100);
                break;
            default:
                return;
        }
        RefreshSettingsItems();
    }

    void ToggleAutoAdvance() {
        if (view_.cursor != 3) {
            return;
        }
        view_.settings.auto_advance = !view_.settings.auto_advance;
        RefreshSettingsItems();
    }

    // A 键对数值项按 +1 步进并钳制；仅自动推进项翻转开关
    void ConfirmSetting() {
        if (view_.cursor == 3) {
            ToggleAutoAdvance();
            return;
        }
        AdjustSetting(1);
    }

    void SaveSettings() {
        backend_.Save("settings", detail::DumpSettings(view_.settings));
    }

    void RebuildGalleryLines() {
        view_.gallery_lines.clear();
        for (std::set<std::string>::const_iterator it = global_.unlocked_endings.begin();
             it != global_.unlocked_endings.end(); ++it) {
            view_.gallery_lines.push_back("结局: " + *it);
        }
        for (std::set<std::string>::const_iterator it = global_.seen_cgs.begin();
             it != global_.seen_cgs.end(); ++it) {
            view_.gallery_lines.push_back("CG: " + *it);
        }
        for (std::set<std::string>::const_iterator it = global_.read_nodes.begin();
             it != global_.read_nodes.end(); ++it) {
            view_.gallery_lines.push_back("已读: " + *it);
        }
    }

    const PackDescriptor *SelectedPack() const {
        for (size_t i = 0; i < packs_.size(); ++i) {
            if (packs_[i].root == selected_pack_root_) {
                return &packs_[i];
            }
        }
        return nullptr;
    }

    void RebuildCreditLines() {
        view_.credit_lines.clear();
        const PackDescriptor *pack = SelectedPack();
        if (pack == nullptr) {
            return;
        }
        if (pack->credits.empty()) {
            view_.credit_lines.push_back(pack->title);
            view_.credit_lines.push_back("框架署名: M4 Shell Framework");
            return;
        }
        for (size_t i = 0; i < pack->credits.size(); ++i) {
            view_.credit_lines.push_back(pack->credits[i].role + ": " + pack->credits[i].name);
        }
    }

    void RebuildLoadItems() {
        view_.items.clear();
        for (size_t i = 0; i < detail::kLoadItemCount; ++i) {
            view_.items.push_back("槽位 " + std::to_string(i + 1) + " - " +
                                  (slot_occupied_[i] ? "已保存" : "空"));
        }
    }

    void SelectPack(size_t index) {
        selected_pack_root_ = packs_[index].root;
        view_.pack_title = packs_[index].title;
        RebuildCreditLines();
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

    // 从标题新游戏 / 读取 / 保存返回游戏态的统一入口
    void EnterGame() {
        view_.mode = ShellMode::Game;
        view_.items.clear();
        view_.cursor = 0;
        view_.error.clear();
        view_.hint.clear();
    }

    ShellAction OnConfirm() {
        ShellAction action;
        switch (view_.mode) {
            case ShellMode::PackSelect:
                if (view_.cursor < packs_.size()) {
                    if (!packs_[view_.cursor].playable) {
                        view_.error = SafeBlockReason(packs_[view_.cursor].block_reason);
                        break;
                    }
                    SelectPack(view_.cursor);
                    if (packs_[view_.cursor].boot == "game") {
                        // 与单包跳过路径一致：先 SelectPack + EnterGame，再交付 StartGame
                        EnterGame();
                        action.kind = ShellActionKind::StartGame;
                        action.pack_root = selected_pack_root_;
                    } else {
                        EnterTitle();
                    }
                }
                break;
            case ShellMode::Title:
                switch (view_.cursor) {
                    case 0: // 新游戏
                        action.kind = ShellActionKind::StartGame;
                        action.pack_root = selected_pack_root_;
                        EnterGame();
                        break;
                    case 1: // 读取
                        view_.mode = ShellMode::LoadGame;
                        RebuildLoadItems();
                        view_.cursor = 0;
                        break;
                    case 2: // 鉴赏
                        view_.mode = ShellMode::Gallery;
                        view_.items.clear();
                        view_.cursor = 0;
                        RebuildGalleryLines();
                        break;
                    case 3: // 设置
                        view_.mode = ShellMode::Settings;
                        view_.cursor = 0;
                        RefreshSettingsItems();
                        view_.hint = "A: 数值 +1 / 切换自动推进　B: 保存并返回";
                        break;
                    case 4: // 制作人员
                        view_.mode = ShellMode::Credits;
                        view_.items.clear();
                        view_.cursor = 0;
                        RebuildCreditLines();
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
                    EnterGame();
                }
                break;
            case ShellMode::SaveGame:
                if (view_.cursor < detail::kLoadItemCount) {
                    action.kind = ShellActionKind::SaveGame;
                    action.pack_root = selected_pack_root_;
                    action.slot = static_cast<int>(view_.cursor);
                    // 停留在 SaveGame，由平台层落盘后决定 notifySaveDone/Failed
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
            case ShellMode::Settings:
                SaveSettings();
                EnterTitle();
                break;
            case ShellMode::LoadGame:
            case ShellMode::Gallery:
            case ShellMode::Credits:
                EnterTitle();
                break;
            case ShellMode::SaveGame:
                EnterGame();
                break;
            default:
                break;
        }
    }

    SaveBackend &backend_;
    ShellView view_;
    std::vector<PackDescriptor> packs_;
    std::string selected_pack_root_;
    bool pending_start_ = false;
    bool slot_occupied_[3];
    GlobalState global_;
};

} // namespace shell
