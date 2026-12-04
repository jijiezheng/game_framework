// main.cpp —— M4 Shell 入口：平台初始化 + 壳层循环 + 游戏循环
//
// 分层：core / presentation / shell 零平台头；本文件只做平台组装与输入映射。
// 壳层用 ShellViewRenderer 画菜单，游戏用 VnView / Stage 画剧情；两者共用字体与 renderer。
#include <SDL2/SDL.h>
#include <switch.h>

#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "assets.h"
#include "core/machine.h"
#include "gamepack/game_pack.h"
#include "manifest/manifest.h"
#include "platform/file_save_backend.h"
#include "platform/filesystem_provider.h"
#include "shell/pack_index.h"
#include "shell/shell.h"
#include "shellview.h"
#include "textutil.h"
#include "vnview.h"

namespace {

constexpr int kScreenW = 1280;
constexpr int kScreenH = 720;
constexpr int kFontSize = 30;

const char *const kContainerRoot = "romfs:/";
const char *const kPackIndexRel = "packs/index.json";
// 单文件 JSON 存储：设置无前缀，游戏数据按 packs/<pack_id>/ 前缀隔离
const char *const kSaveFilePath = "sdmc:/game_dev_save.json";

bool initVideo(SDL_Window **win, SDL_Renderer **ren) {
    logStep("V1 SDL_Init video");
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        logStep("V1 SDL_INIT_FAIL");
        return false;
    }
    *win = SDL_CreateWindow("galgame", 0, 0, kScreenW, kScreenH, 0);
    if (*win == nullptr) {
        logStep("V2 WINDOW_FAIL");
        return false;
    }
    *ren = SDL_CreateRenderer(*win, -1, SDL_RENDERER_SOFTWARE);
    if (*ren == nullptr) {
        *ren = SDL_CreateRenderer(*win, -1, SDL_RENDERER_ACCELERATED);
    }
    if (*ren == nullptr) {
        logStep("V3 RENDERER_FAIL");
        return false;
    }
    logStep("V4 VIDEO_OK");
    return true;
}

// 启动失败时把原因画在屏幕上；无字体（回退链全空）时只画纯色并写日志
void renderFatal(SDL_Renderer *ren, TTF_Font *font, const std::string &message) {
    SDL_SetRenderDrawColor(ren, 20, 10, 10, 255);
    SDL_RenderClear(ren);
    if (font != nullptr) {
        const std::vector<std::string> lines = wrapText(font, message, 1140);
        int y = 200;
        for (size_t i = 0; i < lines.size(); ++i) {
            drawText(ren, font, lines[i].c_str(), 70, y, SDL_Color{255, 140, 140, 255});
            y += 44;
        }
        drawText(ren, font, "按 + 退出", 70, y + 44, SDL_Color{180, 180, 200, 255});
    }
    SDL_RenderPresent(ren);
}

void runFatal(SDL_Renderer *ren, TTF_Font *font, PadState *pad,
              const std::string &message) {
    logStep("FATAL");
    logStep(message.c_str());
    while (appletMainLoop()) {
        padUpdate(pad);
        const u64 down = padGetButtonsDown(pad);
        if (down & (HidNpadButton_Plus | HidNpadButton_A | HidNpadButton_B)) {
            break;
        }
        renderFatal(ren, font, message);
    }
}

// 容器内的相对路径；已经是 romfs: 绝对路径时原样使用
std::string resolveContainerPath(const std::string &entry) {
    if (entry.compare(0, 6, "romfs:") == 0) {
        return entry;
    }
    return JoinPath(kContainerRoot, entry);
}

// 存储不可用时顶上来的内存后端：只在本次运行有效，不影响包隔离
class MemorySaveBackend : public SaveBackend {
public:
    Status Load(const std::string &key, std::string &out) override {
        std::map<std::string, std::string>::const_iterator it = data_.find(key);
        if (it == data_.end()) {
            return Status::NodeNotFound;
        }
        out = it->second;
        return Status::Ok;
    }

    Status Save(const std::string &key, const std::string &data) override {
        data_[key] = data;
        return Status::Ok;
    }

    Status Exists(const std::string &key, bool &out) override {
        out = data_.find(key) != data_.end();
        return Status::Ok;
    }

private:
    std::map<std::string, std::string> data_;
};

// FileSaveBackend 构造不做 IO；用临时文件探测可写性，避免留下空存档被当成损坏
bool storageWritable() {
    const char *probe_path = "sdmc:/game_dev_write_probe.tmp";
    FILE *file = std::fopen(probe_path, "wb");
    if (file == nullptr) {
        return false;
    }
    std::fclose(file);
    std::remove(probe_path);
    return true;
}

// 提示是纯展示文案；EnterTitle 会清空 hint，所以壳层每帧重新贴一次
void applyWarning(shell::Shell &shell, const std::string &warning) {
    if (warning.empty() || shell.view().mode != shell::ShellMode::Title) {
        return;
    }
    if (shell.view().hint != warning) {
        shell.setHint(warning);
    }
}

std::unique_ptr<SaveBackend> makeGameBackend(const std::string &root, bool storage_ok,
                                             std::string &warning) {
    if (!storage_ok) {
        return std::unique_ptr<SaveBackend>(new MemorySaveBackend());
    }
    const std::string prefix = "packs/" + shell::PackIdFromRoot(root) + "/";
    std::unique_ptr<SaveBackend> backend(new FileSaveBackend(kSaveFilePath, prefix));
    GlobalState probe;
    const Status status = LoadGlobalState(*backend, probe);
    if (status != Status::Ok && status != Status::NodeNotFound) {
        warning = "存档文件损坏，本次以临时存档运行";
        logStep(warning.c_str());
        return std::unique_ptr<SaveBackend>(new MemorySaveBackend());
    }
    return backend;
}

// 切包/首次进入 Title 时重绑该包的全局状态与槽位占用
void bindPack(shell::Shell &shell, const GamePack &pack, bool storage_ok,
              std::unique_ptr<SaveBackend> &game_backend, GlobalState &global,
              std::string &warning) {
    game_backend = makeGameBackend(pack.root, storage_ok, warning);
    global = GlobalState();
    const Status status = LoadGlobalState(*game_backend, global);
    if (status != Status::Ok && status != Status::NodeNotFound) {
        warning = "鉴赏数据读取失败，本次从空记录开始";
        logStep(warning.c_str());
    }
    shell.setGlobalState(global);

    bool occupied[3] = {false, false, false};
    for (int i = 0; i < 3; ++i) {
        bool value = false;
        if (game_backend->Exists("slot_" + std::to_string(i), value) != Status::Ok) {
            warning = "槽位状态读取失败，读取页显示为空";
            logStep(warning.c_str());
        }
        occupied[i] = value;
    }
    shell.setSlotOccupancy(occupied[0], occupied[1], occupied[2]);
}

const GamePack *findPack(const std::vector<GamePack> &packs, const std::string &root) {
    for (size_t i = 0; i < packs.size(); ++i) {
        if (packs[i].root == root) {
            return &packs[i];
        }
    }
    return nullptr;
}

// resource path: assetId -> manifest 相对路径 -> 包根目录下的完整路径
struct AssetResolveContext {
    const GamePack &pack;
    const std::string &root;

    AssetResolveContext(const GamePack &p, const std::string &r) : pack(p), root(r) {}
};

std::string resolveAssetPath(const std::string &asset_id, void *context) {
    const AssetResolveContext *ctx = static_cast<const AssetResolveContext *>(context);
    std::string relative;
    if (!ResolveAsset(ctx->pack.manifest, asset_id, relative) || relative.empty()) {
        return std::string();
    }
    return JoinPath(ctx->root, relative);
}

// 每步累积：CG 取当前演出与 content 的解锁列表，已读节点取入口 + 历史目标
void collectProgress(const Graph &graph, presentation::Stage &stage,
                     std::set<std::string> &seen_cgs,
                     std::set<std::string> &read_nodes) {
    const std::string &cg = stage.presentation().cg_asset_id;
    if (!cg.empty()) {
        seen_cgs.insert(cg);
    }
    const std::vector<std::string> &unlocked = stage.content().system_flags.unlock_cg_ids;
    for (size_t i = 0; i < unlocked.size(); ++i) {
        if (!unlocked[i].empty()) {
            seen_cgs.insert(unlocked[i]);
        }
    }
    if (!graph.entry_node_id.empty()) {
        read_nodes.insert(graph.entry_node_id);
    }
    const std::vector<HistoryEntry> &history = stage.session().state.history;
    for (size_t i = 0; i < history.size(); ++i) {
        if (!history[i].to_node_id.empty()) {
            read_nodes.insert(history[i].to_node_id);
        }
    }
}

// 返回 true 表示正常回到标题；false 表示失败，fatal_message 由 main 画 Fatal
bool runGame(SDL_Renderer *ren, TTF_Font *font, PadState *pad,
             const IResourceProvider &provider, const GamePack &pack, int slot,
             SaveBackend &game_backend, GlobalState &global, std::string &warning,
             std::string &fatal_message) {
    // 声明顺序保证析构顺序：view -> graph -> resolve_ctx，纹理先于 renderer / font
    AssetResolveContext resolve_ctx(pack, pack.root);
    Graph graph;
    VnView view(ren, font, resolveAssetPath, &resolve_ctx);

    std::string err;
    if (!LoadGraphFromPack(pack, provider, graph, err)) {
        fatal_message = err;
        return false;
    }

    bool ready = false;
    if (slot < 0) {
        ready = view.load(graph);
        err = view.lastError();
    } else {
        view.stage().attach(graph);
        Session &session = view.stage().session();
        const Status status = LoadSlotSave(game_backend, slot, session);
        if (status != Status::Ok) {
            err = "读取存档失败（状态 " + std::to_string(static_cast<int>(status)) + "）";
        } else {
            const StepResult step = StepUntilSuspendOrEnd(session);
            if (step.kind == StepResult::Kind::Error) {
                err = "恢复后推进失败（状态 " +
                      std::to_string(static_cast<int>(step.status)) + "）";
            } else {
                ready = view.stage().onAfterRestore(step);
            }
        }
    }
    if (!ready) {
        fatal_message = err.empty() ? "剧本加载失败" : err;
        return false;
    }

    logStep("G5 RUNNING");
    std::set<std::string> seen_cgs;
    std::set<std::string> read_nodes;
    collectProgress(graph, view.stage(), seen_cgs, read_nodes);

    Uint32 last_ticks = SDL_GetTicks();
    while (appletMainLoop()) {
        padUpdate(pad);
        const Uint32 now_ticks = SDL_GetTicks();
        float dt = static_cast<float>(now_ticks - last_ticks) / 1000.0f;
        last_ticks = now_ticks;
        if (dt > 0.1f) {
            dt = 0.1f;
        }

        const u64 down = padGetButtonsDown(pad);
        if (down & HidNpadButton_Plus) {
            // 游戏中 + 返回标题（提交当前进度，但不记结局）
            break;
        }

        view.update(pad, dt);
        collectProgress(graph, view.stage(), seen_cgs, read_nodes);
        if (view.isFinished()) {
            break;
        }
        view.render();
        SDL_RenderPresent(ren);
    }

    std::string ending_id;
    if (view.stage().kind() == StepResult::Kind::Ended) {
        ending_id = view.stage().endingId();
    }
    const Status status = CommitEndingToGlobal(game_backend, global, ending_id,
                                               seen_cgs, read_nodes);
    if (status != Status::Ok) {
        warning = "进度落盘失败，本次记录仅保留在内存中";
        logStep(warning.c_str());
    }
    return true;
}

} // namespace

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    logStep("G1 start");

    SDL_Window *win = nullptr;
    SDL_Renderer *ren = nullptr;
    if (!initVideo(&win, &ren)) {
        return 1;
    }

    // 固件 20.x 必须先声明支持的手柄类型，否则所有按键都读成 0
    hidInitialize();
    hidSetSupportedNpadStyleSet(0x1FF);
    PadState pad;
    padInitializeDefault(&pad);

    if (!assetsInit()) {
        logStep("G2 ASSETS_FAIL");
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    FilesystemResourceProvider provider;
    bool startup_failed = false;
    std::string fatal_message;

    // 包索引是框架启动配置：缺文件 → 单包回退；存在但解析失败 → Fatal
    shell::PackIndex index;
    const std::string index_path = JoinPath(kContainerRoot, kPackIndexRel);
    bool index_present = false;
    FILE *index_probe = std::fopen(index_path.c_str(), "rb");
    if (index_probe != nullptr) {
        std::fclose(index_probe);
        index_present = true;
        std::string raw;
        std::string index_error;
        if (!provider.read(index_path, raw) ||
            !shell::LoadPackIndex(raw, index, index_error)) {
            startup_failed = true;
            fatal_message = index_error.empty() ? "包索引读取失败" : index_error;
        }
    }

    std::vector<GamePack> packs;
    if (!startup_failed) {
        // 只有索引文件不存在才回退单包；索引存在且解析成功但 packs 为空是配置错误
        if (index_present && index.roots.empty()) {
            startup_failed = true;
            fatal_message = "包索引 packs 为空，没有可加载的游戏包";
        } else {
            std::vector<std::string> roots = index.roots;
            if (!index_present) {
                roots.push_back(kContainerRoot);
            }
            for (size_t i = 0; i < roots.size(); ++i) {
                const std::string root = resolveContainerPath(roots[i]);
                GamePack pack;
                std::string err;
                if (!LoadGamePack(root, provider, pack, err)) {
                    startup_failed = true;
                    fatal_message = err.empty() ? "游戏包加载失败" : err;
                    break;
                }
                packs.push_back(pack);
            }
        }
    }

    // PackDescriptor 只含纯数据；字体按索引 > 包字体 > 单包回退选择
    std::vector<shell::PackDescriptor> descriptors;
    std::vector<std::string> pack_fonts;
    for (size_t i = 0; i < packs.size(); ++i) {
        shell::PackDescriptor descriptor;
        descriptor.root = packs[i].root;
        descriptor.title = packs[i].manifest.title;
        descriptor.font = packs[i].manifest.font;
        descriptor.credits = packs[i].manifest.credits;
        descriptors.push_back(descriptor);
        // 包字体按包根解析；索引字体仍由下方 resolveContainerPath 按容器根解析
        pack_fonts.push_back(shell::ResolvePackFont(packs[i].root, descriptor.font));
    }
    const std::string single_root_font = packs.empty()
                                             ? std::string()
                                             : shell::ResolvePackFont(packs[0].root,
                                                                      packs[0].manifest.font);
    const std::string chosen_font = shell::ChooseShellFont(index, pack_fonts,
                                                           single_root_font);
    TTF_Font *font = nullptr;
    if (!chosen_font.empty()) {
        const std::string font_path = resolveContainerPath(chosen_font);
        font = loadFont(font_path.c_str(), kFontSize);
        if (font == nullptr) {
            logStep("G3 FONT_FAIL: shell textless; game entry blocked");
        }
    } else {
        logStep("G3 NO_FONT: shell draws solid color; game entry blocked");
    }

    const bool storage_ok = storageWritable();
    std::string warning;
    if (!storage_ok) {
        warning = "存档目录不可写，本次以临时存档运行";
        logStep(warning.c_str());
    }
    FileSaveBackend settings_file(kSaveFilePath, "");
    MemorySaveBackend settings_memory;
    SaveBackend *settings_backend = storage_ok
                                        ? static_cast<SaveBackend *>(&settings_file)
                                        : static_cast<SaveBackend *>(&settings_memory);
    shell::Shell shell(*settings_backend);

    std::unique_ptr<SaveBackend> game_backend;
    GlobalState global;
    if (!startup_failed && !shell.boot(descriptors, fatal_message)) {
        startup_failed = true;
    }

    int result = 0;
    if (startup_failed) {
        runFatal(ren, font, &pad,
                 fatal_message.empty() ? "启动失败" : fatal_message);
        result = 1;
    } else {
        // 单包回退时 boot 直接进 Title，需要在这里先绑该包的存档
        if (shell.view().mode == shell::ShellMode::Title && !packs.empty()) {
            bindPack(shell, packs[0], storage_ok, game_backend, global, warning);
        }

        ShellViewRenderer shell_renderer(ren, font);
        while (appletMainLoop()) {
            padUpdate(&pad);
            const u64 down = padGetButtonsDown(&pad);
            if (down & HidNpadButton_Plus) {
                break; // 菜单中 + 退出
            }

            const shell::ShellMode prev_mode = shell.view().mode;
            const size_t prev_cursor = shell.view().cursor;
            shell::ShellInput input = shell::ShellInput::Confirm;
            bool has_input = false;
            if (shell.view().mode == shell::ShellMode::Fatal) {
                if (down & (HidNpadButton_A | HidNpadButton_B)) {
                    break;
                }
            } else if (down & HidNpadButton_A) {
                input = shell::ShellInput::Confirm;
                has_input = true;
            } else if (down & HidNpadButton_B) {
                input = shell::ShellInput::Cancel;
                has_input = true;
            } else if (down & HidNpadButton_Up) {
                input = shell::ShellInput::Up;
                has_input = true;
            } else if (down & HidNpadButton_Down) {
                input = shell::ShellInput::Down;
                has_input = true;
            } else if (down & HidNpadButton_Left) {
                input = shell::ShellInput::Left;
                has_input = true;
            } else if (down & HidNpadButton_Right) {
                input = shell::ShellInput::Right;
                has_input = true;
            }

            bool fatal = false;
            if (has_input) {
                const shell::ShellAction action = shell.handle(input);
                if (prev_mode == shell::ShellMode::PackSelect &&
                    shell.view().mode == shell::ShellMode::Title &&
                    prev_cursor < packs.size()) {
                    bindPack(shell, packs[prev_cursor], storage_ok, game_backend,
                             global, warning);
                }
                if (action.kind == shell::ShellActionKind::Quit) {
                    break;
                }
                if (action.kind == shell::ShellActionKind::StartGame ||
                    action.kind == shell::ShellActionKind::LoadGame) {
                    const GamePack *pack = findPack(packs, action.pack_root);
                    if (font == nullptr) {
                        // VnView 的测宽 / wrapText 依赖有效字体：无字体不得进入游戏循环
                        fatal_message = "字体不可用，无法进入游戏";
                        fatal = true;
                    } else if (pack == nullptr || !game_backend) {
                        fatal_message = "选中的游戏包不可用";
                        fatal = true;
                    } else if (!runGame(ren, font, &pad, provider, *pack, action.slot,
                                        *game_backend, global, warning, fatal_message)) {
                        fatal = true;
                    } else {
                        shell.setGlobalState(global);
                        shell.notifyGameReturned();
                    }
                }
            }
            if (fatal) {
                break;
            }

            applyWarning(shell, warning);
            shell_renderer.render(shell.view());
        }
        if (!fatal_message.empty()) {
            runFatal(ren, font, &pad, fatal_message);
            result = 1;
        }
    }

    // view / graph 已随游戏循环内层作用域析构；这里只回收平台资源
    if (font != nullptr) {
        TTF_CloseFont(font);
    }
    assetsShutdown();
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return result;
}
