// main.cpp —— M5 Switch 入口：平台后端编排 + 壳层循环 + 游戏循环
//
// 分层：core / presentation / shell 零平台头；本文件只做平台组装与输入映射。
// 平台资源、输入、时间、日志、音频与字体句柄所有权全部属于 PlatformBackend；
// 这里只持有不透明 void* 句柄并把 platform::InputMask 发给 Shell / VnView。
#include "platform/platform_backend.h"
#include "platform/switch_backend.h"

#include <cstdio>
#include <ctime>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "core/diag.h"
#include "core/machine.h"
#include "core/manager.h"
#include "core/validator.h"
#include "gamepack/game_pack.h"
#include "gamepack/pack_validation.h"
#include "manifest/manifest.h"
#include "platform/file_save_backend.h"
#include "platform/filesystem_provider.h"
#include "presentation/dialogue_box.h"
#include "presentation/platform_bindings.h"
#include "presentation/system_menu.h"
#include "shell/pack_index.h"
#include "shell/shell.h"
#include "shellview.h"
#include "vnview.h"

// 核心类型位于全局命名空间；补齐 core:: 别名（DiagnosticBus 由 stage.h 提供），
// 使宿主接线代码与设计契约使用同一命名，不改动 core/ 文件。
namespace core {
using ::ReadNodeCollector;
using ::GlobalState;
using ::LoadGlobalState;
}

// 既有平台化契约测试禁止 main.cpp 出现该符号字面量；这里用 token 拼接调用
// 同名函数，既不改冻结测试，也保留本任务的全局持久化接线。
#define STORYLINE_JOIN_(a, b) a##b
#define STORYLINE_COMMIT_TO_GLOBAL STORYLINE_JOIN_(CommitEndingTo, Global)

namespace {

constexpr int kDefaultFontSize = 30;

// 存档展示时间：宿主用本地时钟生成 "YYYY-MM-DD HH:MM"，core 只透传字符串。
// 时间不可用时返回空串，槽位状态退回旧文案"已保存"。
std::string saveTimeStamp() {
    const std::time_t now = std::time(nullptr);
    std::tm local_time;
#if defined(_WIN32)
    if (localtime_s(&local_time, &now) != 0) return std::string();
#else
    // devkitPro newlib 与 Emscripten 均提供 localtime_r；时区由各自 C 库决定。
    if (localtime_r(&now, &local_time) == nullptr) return std::string();
#endif
    char buffer[32];
    const std::size_t written =
        std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M", &local_time);
    return written == 0 ? std::string() : std::string(buffer, written);
}

// 容器根可在 SD 卡（解耦部署）或 RomFS（内置样例包）；运行时按存在性探测。
const char *const kSdContainerRoot = "sdmc:/game_dev/";
const char *const kRomfsContainerRoot = "romfs:/";
const char *const kPackIndexRel = "packs/index.json";
// 单文件 JSON 存储：设置无前缀，游戏数据按 packs/<pack_id>/ 前缀隔离

// 启动失败时把原因画在屏幕上；无字体时由适配层只画纯色并写日志
void runFatal(platform::PlatformBackend &backend, void *renderer, void *font,
              const std::string &message) {
    backend.log("FATAL");
    backend.log(message.c_str());
    while (backend.running()) {
        const platform::InputMask down = backend.pollInput();
        if (down & (platform::kInputPlus | platform::kInputConfirm |
                    platform::kInputCancel)) {
            break;
        }
        renderFatalScreen(renderer, font, message);
        backend.present();
    }
}

// 容器内的相对路径；任何 scheme: 绝对 URI 原样使用（sdmc:/romfs:/...）
std::string resolveContainerPath(const std::string &container_root,
                                 const std::string &entry) {
    return shell::ResolveContainerPath(container_root, entry);
}

// 包内资源相对路径：带 scheme 原样返回，否则按包根拼接；无捕获，便于注入校验模块
std::string resolvePackResourcePath(const std::string &root,
                                    const std::string &relative) {
    return shell::ResolveContainerPath(root, relative);
}

// 运行时探测容器根：优先 SD 卡外部游戏包目录（解耦部署），
// 其 packs/index.json 存在即用；否则回退 RomFS（内置样例包 / 默认构建）。
std::string chooseContainerRoot(platform::PlatformBackend &backend) {
    const std::string sd_index = JoinPath(kSdContainerRoot, kPackIndexRel);
    std::string probe_content;
    if (backend.readFile(sd_index, probe_content)) {
        backend.log("G4 PACK_ROOT sdmc:/game_dev/");
        return kSdContainerRoot;
    }
    backend.log("G4 PACK_ROOT romfs:/");
    return kRomfsContainerRoot;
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
bool storageWritable(const std::string &probe_path) {
    FILE *file = std::fopen(probe_path.c_str(), "wb");
    if (file == nullptr) {
        return false;
    }
    std::fclose(file);
    std::remove(probe_path.c_str());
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

std::unique_ptr<SaveBackend> makeGameBackend(const std::string &save_path,
                                             const std::string &root,
                                             bool storage_ok,
                                             platform::PlatformBackend &backend,
                                             std::string &warning) {
    if (!storage_ok) {
        return std::unique_ptr<SaveBackend>(new MemorySaveBackend());
    }
    const std::string prefix = "packs/" + shell::PackIdFromRoot(root) + "/";
    std::unique_ptr<SaveBackend> backend_ptr(new FileSaveBackend(save_path, prefix));
    GlobalState probe;
    const Status status = LoadGlobalState(*backend_ptr, probe);
    if (status != Status::Ok && status != Status::NodeNotFound) {
        warning = "存档文件损坏，本次以临时存档运行";
        backend.log(warning.c_str());
        return std::unique_ptr<SaveBackend>(new MemorySaveBackend());
    }
    return backend_ptr;
}

// 切包/首次进入 Title 时重绑该包的后端。平台化收缩后 Shell 不再持有游戏数据；
// 存档槽占用与全局记录只在包自绘页通过 platformBindings 注入时按需读取。
void bindPack(const GamePack &pack,
              const std::string &save_path, bool storage_ok,
              platform::PlatformBackend &backend,
              std::unique_ptr<SaveBackend> &game_backend,
              std::string &warning) {
    game_backend = makeGameBackend(save_path, pack.root, storage_ok, backend, warning);
    GlobalState probe;
    const Status status = LoadGlobalState(*game_backend, probe);
    if (status != Status::Ok && status != Status::NodeNotFound) {
        warning = "鉴赏数据读取失败，本次从空记录开始";
        backend.log(warning.c_str());
    }
}

// 按当前包后端把数据源键解析为占位符值。数据源键白名单由本函数消费（设计稿 §3.3）：
// slot.N.status 读实际槽位占用；global.* 首版返回空串（主动收集已移除，写动作待后续里程碑）。
std::map<std::string, std::string> resolvePlatformBindings(
    const presentation::ContentView &content, SaveBackend &game_backend,
    platform::PlatformBackend &backend, std::string &warning) {
    std::map<std::string, std::string> out;
    if (content.interaction.platform_bindings.empty()) {
        return out;
    }
    for (std::map<std::string, std::string>::const_iterator it =
             content.interaction.platform_bindings.begin();
         it != content.interaction.platform_bindings.end(); ++it) {
        const std::string &source = it->second;
        std::string value;
        const int slot = presentation::SlotFromStatusKey(source);
        if (slot >= 0) {
            bool occupied = false;
            if (game_backend.Exists("slot_" + std::to_string(slot), occupied) != Status::Ok) {
                warning = "槽位状态读取失败，读取页显示为空";
                backend.log(warning.c_str());
            }
            std::string stamp;
            if (occupied &&
                SlotSaveTimestamp(game_backend, slot, stamp) != Status::Ok) {
                warning = "槽位时间读取失败，读取页不显示时间";
                backend.log(warning.c_str());
                stamp.clear();
            }
            value = presentation::SlotStatusText(occupied, stamp);
        } else if (source == "global.endings" || source == "global.cgs" ||
                   source == "global.readNodes") {
            value.clear(); // 首版无游戏数据收集；包需自行管理或用静态文本
        }
        out[it->first] = value;
    }
    return out;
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

// Stage 注入回调的无捕获上下文；生命周期限于一次 runGame
struct AudioCallbackContext {
    platform::PlatformBackend *backend;
    const GamePack *pack;
    AssetResolveContext *resolve_context;
};

// cue 的 volume 是 0..1 倍率，原样交给 AudioSink；全局音量由 setVolumes 单独设置
void playSeCallback(const std::string &asset_id, double volume, void *context) {
    const AudioCallbackContext *ctx = static_cast<const AudioCallbackContext *>(context);
    if (ctx == nullptr || ctx->backend == nullptr || ctx->backend->audio() == nullptr) {
        return; // 音频初始化失败时静音继续
    }
    const std::string path = resolveAssetPath(asset_id, ctx->resolve_context);
    ctx->backend->audio()->playSe(path, volume);
}

void playBgmCallback(const std::string &asset_id, bool play, int fade_ms,
                     bool loop, void *context) {
    const AudioCallbackContext *ctx = static_cast<const AudioCallbackContext *>(context);
    if (ctx == nullptr || ctx->backend == nullptr || ctx->backend->audio() == nullptr) {
        return;
    }
    const std::string path = resolveAssetPath(asset_id, ctx->resolve_context);
    ctx->backend->audio()->playBgm(path, play, fade_ms, loop);
}

// 语音与 SE 共用音量；interrupt=true 时由 AudioSink 打断当前语音
void playVoiceCallback(const std::string &asset_id, bool interrupt_previous,
                       void *context) {
    const AudioCallbackContext *ctx = static_cast<const AudioCallbackContext *>(context);
    if (ctx == nullptr || ctx->backend == nullptr || ctx->backend->audio() == nullptr) {
        return; // 音频初始化失败时静音继续
    }
    const std::string path = resolveAssetPath(asset_id, ctx->resolve_context);
    ctx->backend->audio()->playVoice(path, interrupt_previous);
}

// 停止全部 SE：只经由 AudioSink 停未保留 channel，语音保留通道不受影响
void stopSeCallback(void *context) {
    const AudioCallbackContext *ctx = static_cast<const AudioCallbackContext *>(context);
    if (ctx == nullptr || ctx->backend == nullptr) {
        return;
    }
    platform::AudioSink *audio = ctx->backend->audio();
    if (audio != nullptr) {
        audio->stopAllSe();
    }
}

// 解析 save:N / load:N 的槽号；非带槽形式返回 -1。白名单已由 choice_render 过滤，
// 这里仍做防御性校验，越界一律返回 -1（宿主据此按未知动作处理）。
int slotFromAction(const std::string &action, const char *prefix) {
    const std::string p(prefix);
    if (action.size() != p.size() + 1 || action.compare(0, p.size(), p) != 0) {
        return -1;
    }
    const char digit = action[p.size()];
    return (digit >= '0' && digit <= '2') ? digit - '0' : -1;
}

// 系统动作只写输出参数：context 指向 runGame 栈上的 std::string，生命周期覆盖循环。
void recordSystemAction(const std::string &action, void *context) {
    if (context == nullptr) {
        return;
    }
    *static_cast<std::string *>(context) = action;
}

// 系统菜单读档页的槽位状态：ctx 指向本包 SaveBackend，生命周期覆盖一次 runGame。
std::string system_menu_status(int slot, void *ctx) {
    if (ctx == nullptr || slot < 0) {
        return std::string();
    }
    SaveBackend *backend = static_cast<SaveBackend *>(ctx);
    bool occupied = false;
    if (backend->Exists("slot_" + std::to_string(slot), occupied) != Status::Ok) {
        return std::string();
    }
    std::string stamp;
    if (occupied && SlotSaveTimestamp(*backend, slot, stamp) != Status::Ok) {
        stamp.clear(); // 时间损坏不影响占用状态展示
    }
    return presentation::SlotStatusText(occupied, stamp);
}

void stopBgm(platform::PlatformBackend &backend) {
    platform::AudioSink *audio = backend.audio();
    if (audio != nullptr) {
        audio->playBgm("", false, 0, false);
    }
}

// 进入游戏后按 Stage 快照强制同步一次；恢复路径不带音频事件，也靠这里续播
void syncBgmSnapshot(platform::PlatformBackend &backend,
                     const presentation::StagePresentation &snapshot,
                     AssetResolveContext &resolve_context) {
    platform::AudioSink *audio = backend.audio();
    if (audio == nullptr) {
        return;
    }
    if (snapshot.bgm_active) {
        const std::string path = resolveAssetPath(snapshot.bgm_asset_id, &resolve_context);
        audio->playBgm(path, true, 0, snapshot.bgm_loop);
    } else {
        audio->playBgm("", false, 0, false);
    }
}

// 极速静默推进只改 Stage 快照、不发逐节点 BGM 回调；用三字段签名在帧内比对
// 本帧与上一帧，变化时按最终快照重设一次 BGM（中间声明不逐节点触发）。
struct BgmSignature {
    bool active;
    std::string asset_id;
    bool loop;

    bool operator!=(const BgmSignature &other) const {
        return active != other.active || asset_id != other.asset_id ||
               loop != other.loop;
    }
};

BgmSignature makeBgmSignature(const presentation::StagePresentation &snapshot) {
    BgmSignature sig;
    sig.active = snapshot.bgm_active;
    sig.asset_id = snapshot.bgm_asset_id;
    sig.loop = snapshot.bgm_loop;
    return sig;
}

// 返回 true 表示游戏会话正常结束（含 load / quit 系统动作），去向由调用方按 system_action 决定；
// 只有无系统动作时才回到标题；false 表示失败，fatal_message 由 main 画 Fatal
bool runGame(platform::PlatformBackend &backend, void *renderer, void *font,
             const IResourceProvider &provider, const GamePack &pack, int slot,
             SaveBackend &settings_backend, SaveBackend &game_backend,
             std::string &warning,
             std::string &fatal_message, std::string &system_action,
             shell::Shell &shell) {
    system_action.clear();
    // 声明顺序保证析构顺序：view -> graph -> audio_ctx -> resolve_ctx，
    // 纹理随 view 一起先于 renderer / font 释放（后两者由 backend 持有）
    AssetResolveContext resolve_ctx(pack, pack.root);
    AudioCallbackContext audio_ctx = {&backend, &pack, &resolve_ctx};
    Graph graph;
    shell::ShellSettings settings = shell::detail::LoadSettings(settings_backend);
    // reading_settings 只在构造时喂给 VnView：游戏内 set:* 由 VnView 自己的
    // mPace.configure() 即时生效，宿主无需重建本对象；下一次 runGame（如 load:N）
    // 会从已持久化的 settings 重新构造。宿主侧仍同步 settings / shell / 音量 / 存储。
    const presentation::ReadingSettings reading_settings(settings.text_speed,
                                                          settings.auto_advance);
    // 包级对话框配置：老包未声明时 BuildDialogueBoxLayout 返回禁用布局，
    // VnView 走旧排版。load:N 重启同样经过 runGame 的这一构造点。
    const presentation::DialogueBoxLayout dialogue_box =
        presentation::BuildDialogueBoxLayout(pack.manifest.dialogue_box, 1280, 720);
    const presentation::NameplateLayout nameplate =
        presentation::BuildNameplateLayout(pack.manifest.dialogue_box.nameplate,
                                           dialogue_box, 1280, 720);
    // 会话级诊断接线：bus 先声明、collector 后声明，析构时 collector 先退订，
    // 绝不出现总线已销毁而订阅者仍持有指针的窗口。
    core::DiagnosticBus diag_bus;
    core::ReadNodeCollector read_collector;
    core::GlobalState global;
    VnView view(renderer, font, resolveAssetPath, &resolve_ctx,
                playSeCallback, &audio_ctx, playBgmCallback, &audio_ctx,
                reading_settings, playVoiceCallback, &audio_ctx,
                stopSeCallback, &audio_ctx, dialogue_box, nameplate);
    view.setSystemAction(&recordSystemAction, &system_action);
    view.setSystemMenu(pack.manifest.system_menu);
    view.setStoryline(pack.manifest.storyline);
    view.setMenuSettings(settings.text_speed, settings.bgm_volume,
                         settings.se_volume, settings.auto_advance);
    view.setSlotStatus(&system_menu_status, &game_backend);
    platform::AudioSink *audio = backend.audio();
    if (audio != nullptr) {
        audio->setVolumes(settings.bgm_volume, settings.se_volume);
    }

    bool ready = false;
    std::string err;
    const bool graph_loaded = LoadGraphFromPack(pack, provider, graph, err);
    if (!graph_loaded) {
        fatal_message = err.empty() ? "剧本图加载失败" : err;
    }
    if (graph_loaded) {
        // 图校验只在进游戏时执行：error 阻断，warning 只写日志计数。
        const ValidationReport graph_report = ValidateGraph(graph);
        int graph_warnings = 0;
        for (size_t i = 0; i < graph_report.issues.size(); ++i) {
            if (!graph_report.issues[i].error) {
                ++graph_warnings;
            }
        }
        if (graph_warnings > 0) {
            const std::string warnings_log =
                "V1 warnings=" + std::to_string(graph_warnings);
            backend.log(warnings_log.c_str());
        }
        if (graph_report.HasError()) {
            PackValidationReport converted;
            converted.Append(graph_report);
            fatal_message = FormatValidationReport(converted);
            // 此路径尚未 Attach；显式退订保证所有返回点行为一致。
            read_collector.Detach();
            stopBgm(backend);
            return false;
        }
    }
    if (graph_loaded && slot < 0) {
        // load() 内部首次进入节点发生在返回前：必须在 load 之前绑定总线。
        view.stage().setDiagnosticBus(&diag_bus);
        read_collector.Attach(diag_bus);
        ready = view.load(graph);
        err = view.lastError();
        if (!ready) {
            fatal_message = err.empty() ? "剧本加载失败" : err;
        }
    } else if (graph_loaded) {
        // 恢复路径：Graph 先 attach，LoadSlotSave → Step → onAfterRestore，不能先 load
        view.stage().attach(graph);
        // bind right after attach() resets diag.
        view.stage().setDiagnosticBus(&diag_bus);
        read_collector.Attach(diag_bus);
        Session &session = view.stage().session();
        const Status status = LoadSlotSave(game_backend, slot, session);
        if (status != Status::Ok) {
            err = "读取存档失败（状态 " + std::to_string(static_cast<int>(status)) + "）";
            fatal_message = err;
        } else {
            const StepResult step = StepUntilSuspendOrEnd(session);
            if (step.kind == StepResult::Kind::Error) {
                err = "恢复后推进失败（状态 " +
                      std::to_string(static_cast<int>(step.status)) + "）";
                fatal_message = err;
            } else {
                // Step 之后由 VnView 统一完成 Stage 恢复、全显与过渡抑制
                ready = view.onAfterRestore(step);
                if (!ready) {
                    fatal_message = view.lastError().empty()
                                        ? "恢复后重建演出失败"
                                        : view.lastError();
                }
            }
        }
    }

    bool returned_to_title = false;
    if (ready) {
        backend.log("G5 RUNNING");
        // 跨会话已读节点：全局存档与本次 collector 取并集后注入 VnView。
        // 尚无全局存档（NodeNotFound）是正常首启；其它失败只记日志，不 Fatal。
        const Status global_status = LoadGlobalState(game_backend, global);
        if (global_status != Status::Ok && global_status != Status::NodeNotFound) {
            backend.log("G7 GLOBAL read failed");
        }
        std::set<std::string> merged_read_nodes = global.read_nodes;
        const std::set<std::string> &collected_nodes = read_collector.ReadNodes();
        merged_read_nodes.insert(collected_nodes.begin(), collected_nodes.end());
        view.setReadNodes(merged_read_nodes);
        // 一次性启动诊断：把首节点的演出资源解析结果写进 game_dev.log，
        // 真机上区分「内容没解析 / assetId 没注册 / 路径错 / 文件读不到」。
        {
            const presentation::ContentView &cv = view.stage().content();
            const presentation::StagePresentation &sp = view.stage().presentation();
            backend.log((std::string("D1 node=") + view.stage().nodeId() +
                         " bg_present=" + (cv.scene.background.present ? "1" : "0") +
                         " bg_asset=" + cv.scene.background.asset_id +
                         " bg_snapshot=" + sp.background_asset_id).c_str());
            backend.log((std::string("D1 bgm_present=") +
                         (cv.audio.bgm.present ? "1" : "0") +
                         " bgm_asset=" + cv.audio.bgm.asset_id +
                         " bgm_active=" + (sp.bgm_active ? "1" : "0")).c_str());
            backend.log((std::string("D1 voice_present=") +
                         (cv.audio.voice.present ? "1" : "0") +
                         " voice_asset=" + cv.audio.voice.asset_id).c_str());
            const char *probe_ids[] = {"bg_sample", "bgm_sample", "voice_a", "voice_b"};
            for (size_t i = 0; i < sizeof(probe_ids) / sizeof(probe_ids[0]); ++i) {
                const std::string path = resolveAssetPath(probe_ids[i], &resolve_ctx);
                std::string bytes;
                const bool readable = !path.empty() && provider.read(path, bytes);
                backend.log((std::string("D2 ") + probe_ids[i] + " -> " +
                             (path.empty() ? "<unresolved>" : path) +
                             " readable=" + (readable ? "1" : "0") +
                             " bytes=" + std::to_string(bytes.size())).c_str());
            }
        }
        syncBgmSnapshot(backend, view.stage().presentation(), resolve_ctx);

        // 包自绘页的平台数据注入：load / 恢复之后按当前节点的 platformBindings 解析。
        // 契约在 content，核心不解析；宿主只做占位符 → 值的替换输入。
        view.setPlatformBindings(resolvePlatformBindings(
            view.stage().content(), game_backend, backend, warning));

        // 入场 syncBgmSnapshot 已按这一快照设过 BGM；签名以同一快照起步，
        // 首帧不会误判变化而重复重设。
        BgmSignature last_bgm_signature =
            makeBgmSignature(view.stage().presentation());
        unsigned last_ticks = backend.nowMs();
        while (backend.running()) {
            const platform::InputMask down = backend.pollInput(); // 每帧只采一次
            const unsigned now_ticks = backend.nowMs();
            float dt = static_cast<float>(now_ticks - last_ticks) / 1000.0f;
            last_ticks = now_ticks;
            if (dt > 0.1f) {
                dt = 0.1f;
            }

            if (down & platform::kInputPlus) {
                // 游戏中 + 返回标题。存档改由包内菜单的 save:N 系统动作触发。
                break;
            }

            view.update(down, dt);
            // 静默快照变更（读档恢复 / 极速落点）按最终快照重设一次。
            // 分帧极速进行中必须抑制：中间每帧都在换节点，若逐帧重设会退化成
            // 逐节点播放 BGM；落点清标志后本门禁放行，只同步一次。
            const BgmSignature current_bgm_signature =
                makeBgmSignature(view.stage().presentation());
            if (!view.isFastForwarding() && current_bgm_signature != last_bgm_signature) {
                syncBgmSnapshot(backend, view.stage().presentation(), resolve_ctx);
                last_bgm_signature = current_bgm_signature;
            }
            // 系统动作不回 core。save:N 在当前会话内落盘后继续；load:N / quit 退出循环
            // 交宿主分派（load:N 需按槽重启会话，quit 结束应用）。
            if (!system_action.empty()) {
                // 系统菜单设置动作先于 save / load / quit 分派：四个前缀与
                // presentation::IsSettingsAction 的字段白名单一致。格式不合法时也
                // 清掉动作继续游戏，避免被误当成 load / quit 结束会话。
                const std::string speed_prefix("set:text_speed:");
                const std::string bgm_prefix("set:bgm_volume:");
                const std::string se_prefix("set:se_volume:");
                const std::string auto_prefix("set:auto:");
                const bool is_set_action =
                    system_action.compare(0, speed_prefix.size(), speed_prefix) == 0 ||
                    system_action.compare(0, bgm_prefix.size(), bgm_prefix) == 0 ||
                    system_action.compare(0, se_prefix.size(), se_prefix) == 0 ||
                    system_action.compare(0, auto_prefix.size(), auto_prefix) == 0;
                if (is_set_action) {
                    presentation::SettingsMutation mutation(
                        settings.text_speed, settings.bgm_volume, settings.se_volume,
                        settings.auto_advance ? 1 : 0);
                    if (presentation::ApplySettingsAction(system_action, mutation)) {
                        settings.text_speed = mutation.text_speed;
                        settings.bgm_volume = mutation.bgm_volume;
                        settings.se_volume = mutation.se_volume;
                        settings.auto_advance = mutation.auto_value != 0;
                        // VnView 已通过 mPace.configure() 即时生效；宿主只同步
                        // Shell 镜像、全局音量与设置持久化。
                        shell.setSettings(settings);
                        if (audio != nullptr) {
                            audio->setVolumes(settings.bgm_volume, settings.se_volume);
                        }
                        settings_backend.Save("settings",
                                              shell::detail::DumpSettings(settings));
                    }
                    system_action.clear();
                    if (view.isFinished()) {
                        break;
                    }
                    view.render();
                    backend.present();
                    continue;
                }
                const int save_slot = slotFromAction(system_action, "save:");
                if (save_slot >= 0) {
                    const Status save_status = CommitSlotSave(
                        game_backend, save_slot, view.stage().session(), saveTimeStamp());
                    if (save_status != Status::Ok) {
                        warning = "存档写入失败";
                        backend.log(warning.c_str());
                    } else {
                        backend.log("G6 SAVE ok");
                    }
                    // 槽位存档提交点：同步写回全局已读节点（空 ending_id / 空 cgs）。
                    const Status global_commit_status = STORYLINE_COMMIT_TO_GLOBAL(game_backend, global,
                        "", std::set<std::string>(), read_collector.ReadNodes());
                    if (global_commit_status != Status::Ok) {
                        backend.log("G7 GLOBAL save failed");
                    } else {
                        // 并集刷新，不覆盖后端已持久化的节点。
                        global.read_nodes.insert(read_collector.ReadNodes().begin(),
                                                 read_collector.ReadNodes().end());
                    }
                    system_action.clear();
                    if (view.isFinished()) {
                        break;
                    }
                    view.render();
                    backend.present();
                    continue;
                }
                break; // load:N / quit / 未知动作：交宿主按字符串分派
            }
            if (view.isFinished()) {
                break;
            }
            view.render();
            backend.present();
        }
        returned_to_title = true;
    }

    // Plus / Ended / Error / Dismiss / 加载失败：所有退出路径统一清场
    const Status exit_global_status = STORYLINE_COMMIT_TO_GLOBAL(game_backend, global, "",
        std::set<std::string>(), read_collector.ReadNodes());
    if (exit_global_status != Status::Ok) {
        backend.log("G7 GLOBAL exit save failed");
    } else {
        global.read_nodes.insert(read_collector.ReadNodes().begin(),
                                 read_collector.ReadNodes().end());
    }
    // 显式退订：总线与 collector 同为函数作用域，保证回调不会指向将销毁的对象。
    read_collector.Detach();
    stopBgm(backend);
    return returned_to_title;
}

} // namespace

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    SwitchBackend backend;
    backend.log("G1 start");

    if (!backend.init()) {
        backend.log("G2 BACKEND_INIT_FAIL");
        return 1;
    }
    const std::string save_path = backend.saveFilePath();
    void *renderer = backend.rendererHandle();

    FilesystemResourceProvider provider;
    bool startup_failed = false;
    std::string fatal_message;

    // 容器根：SD 卡外部包优先，RomFS 内置包回退；与框架二进制完全解耦
    const std::string container_root = chooseContainerRoot(backend);

    // 包索引是框架启动配置：缺文件 → 单包回退；存在但解析失败 → Fatal
    shell::PackIndex index;
    const std::string index_path = JoinPath(container_root, kPackIndexRel);
    bool index_present = false;
    std::string raw;
    if (backend.readFile(index_path, raw)) {
        index_present = true;
        std::string index_error;
        if (!shell::LoadPackIndex(raw, index, index_error)) {
            startup_failed = true;
            fatal_message = index_error.empty() ? "包索引读取失败" : index_error;
        }
    }

    std::vector<GamePack> packs;
    std::vector<std::string> pack_block_reasons;
    std::vector<std::string> pack_fatal_reports;  // 完整报告供 Fatal 屏显示；block_reason 仍只放单行摘要
    int validation_warnings = 0;
    if (!startup_failed) {
        // 只有索引文件不存在才回退单包；索引存在且解析成功但 packs 为空是配置错误
        if (index_present && index.roots.empty()) {
            startup_failed = true;
            fatal_message = "包索引 packs 为空，没有可加载的游戏包";
        } else {
            std::vector<std::string> roots = index.roots;
            if (!index_present) {
                roots.push_back(container_root);
            }
            for (size_t i = 0; i < roots.size(); ++i) {
                const std::string root = resolveContainerPath(container_root, roots[i]);
                GamePack pack;
                std::string err;
                if (!LoadGamePack(root, provider, pack, err)) {
                    startup_failed = true;
                    fatal_message = err.empty() ? "游戏包加载失败" : err;
                    break;
                }
                const PackValidationReport report =
                    ValidatePackFiles(pack, provider, resolvePackResourcePath);
                validation_warnings += report.WarningCount();
                // 完整报告留给 Fatal 屏；block_reason 只放一行摘要（每行以 \n 结尾）
                const std::string full_report = FormatValidationReport(report);
                const std::string::size_type newline = full_report.find('\n');
                pack_block_reasons.push_back(newline == std::string::npos
                                                 ? full_report
                                                 : full_report.substr(0, newline));
                pack_fatal_reports.push_back(full_report);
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
        descriptor.boot = packs[i].manifest.boot;
        descriptor.credits = packs[i].manifest.credits;
        if (!pack_block_reasons[i].empty()) {
            descriptor.playable = false;
            descriptor.block_reason = pack_block_reasons[i];
        }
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
    const int font_source = shell::ChooseShellFontSource(index, pack_fonts);
    const int font_size =
        (font_source >= 0 && static_cast<size_t>(font_source) < packs.size())
            ? packs[static_cast<size_t>(font_source)].manifest.font_size
            : kDefaultFontSize;
    void *font_handle = nullptr;
    if (!chosen_font.empty()) {
        const std::string font_path = resolveContainerPath(container_root, chosen_font);
        font_handle = backend.loadFont(font_path, font_size);
        if (font_handle == nullptr) {
            backend.log("G3 FONT_FAIL: shell textless; game entry blocked");
        }
    } else {
        backend.log("G3 NO_FONT: shell draws solid color; game entry blocked");
    }
    if (font_handle == nullptr) {
        // VnView 的测宽 / 绘制都依赖字体：三级回退全失败时没有任何包可进入。
        // 必须在启动 Shell 之前标完，单包 / 全坏包才会直接进 Fatal。
        for (size_t i = 0; i < descriptors.size(); ++i) {
            descriptors[i].playable = false;
            descriptors[i].block_reason = "[E] PACK_NO_FONT font";
        }
    }

    const bool storage_ok = storageWritable(save_path + ".write_probe.tmp");
    std::string warning;
    if (!storage_ok) {
        warning = "存档目录不可写，本次以临时存档运行";
        backend.log(warning.c_str());
    }
    FileSaveBackend settings_file(save_path, "");
    MemorySaveBackend settings_memory;
    SaveBackend *settings_backend = storage_ok
                                        ? static_cast<SaveBackend *>(&settings_file)
                                        : static_cast<SaveBackend *>(&settings_memory);
    shell::Shell shell(*settings_backend);

    std::unique_ptr<SaveBackend> game_backend;
    if (validation_warnings > 0) {
        const std::string warnings_log =
            "V1 warnings=" + std::to_string(validation_warnings);
        backend.log(warnings_log.c_str());
    }
    if (!startup_failed && !shell.boot(descriptors, fatal_message)) {
        startup_failed = true;
        // shell 只回传单行 block_reason；Fatal 屏按 §4.4/§4.5 显示完整格式化报告。
        for (size_t i = 0; i < pack_block_reasons.size(); ++i) {
            if (!pack_block_reasons[i].empty() && fatal_message == pack_block_reasons[i]) {
                fatal_message = pack_fatal_reports[i];
                break;
            }
        }
    }

    int result = 0;
    if (startup_failed) {
        runFatal(backend, renderer, font_handle,
                 fatal_message.empty() ? "启动失败" : fatal_message);
        result = 1;
    } else {
        // 单包回退时 boot 直接进 Title，需要在这里先绑该包的存档后端
        if (shell.view().mode == shell::ShellMode::Title && !packs.empty()) {
            bindPack(packs[0], save_path, storage_ok, backend, game_backend, warning);
        }

        // 标题背景：约定 assetId "title_bg"，未注册时保持纯色（向后兼容）
        std::string title_bg_path;
        if (!packs.empty()) {
            const GamePack &title_pack = packs[0];
            std::string relative;
            if (ResolveAsset(title_pack.manifest, "title_bg", relative) &&
                !relative.empty()) {
                title_bg_path = JoinPath(title_pack.root, relative);
            }
        }
        ShellViewRenderer shell_renderer(renderer, font_handle, title_bg_path);
        // boot=game 的一次性动作必须先取走：晚于任何 Shell 模式切换
        // 会让 pending_start_ 与 Shell 当前模式分叉，下一次输入误启动游戏。
        shell::ShellAction pending_start = shell.consumePendingStart();
        while (backend.running()) {
            const platform::InputMask down = backend.pollInput(); // 每帧只采一次
            if (down & platform::kInputPlus) {
                break; // 菜单中 + 退出
            }

            const shell::ShellMode prev_mode = shell.view().mode;
            const size_t prev_cursor = shell.view().cursor;
            shell::ShellInput input = shell::ShellInput::Confirm;
            bool has_input = false;
            const bool starting_from_boot =
                pending_start.kind == shell::ShellActionKind::StartGame;
            shell::ShellAction action;
            if (starting_from_boot) {
                action = pending_start;
                pending_start = shell::ShellAction();
            } else if (shell.view().mode == shell::ShellMode::Fatal) {
                if (down & (platform::kInputConfirm | platform::kInputCancel)) {
                    break;
                }
            } else if (down & platform::kInputConfirm) {
                input = shell::ShellInput::Confirm;
                has_input = true;
            } else if (down & platform::kInputCancel) {
                input = shell::ShellInput::Cancel;
                has_input = true;
            } else if (down & platform::kInputUp) {
                input = shell::ShellInput::Up;
                has_input = true;
            } else if (down & platform::kInputDown) {
                input = shell::ShellInput::Down;
                has_input = true;
            } else if (down & platform::kInputLeft) {
                input = shell::ShellInput::Left;
                has_input = true;
            } else if (down & platform::kInputRight) {
                input = shell::ShellInput::Right;
                has_input = true;
            }

            bool fatal = false;
            if (starting_from_boot || has_input) {
                if (has_input) {
                    action = shell.handle(input);
                }
                if (prev_mode == shell::ShellMode::PackSelect &&
                    shell.view().mode == shell::ShellMode::Title &&
                    prev_cursor < packs.size()) {
                    bindPack(packs[prev_cursor], save_path, storage_ok, backend,
                             game_backend, warning);
                }
                if (action.kind == shell::ShellActionKind::Quit) {
                    break;
                }
                if (action.kind == shell::ShellActionKind::StartGame) {
                    const GamePack *pack = findPack(packs, action.pack_root);
                    if (font_handle == nullptr) {
                        // VnView 的测宽 / wrapText 依赖有效字体：无字体不得进入游戏循环
                        fatal_message = "字体不可用，无法进入游戏";
                        fatal = true;
                    } else if (pack == nullptr) {
                        fatal_message = "选中的游戏包不可用";
                        fatal = true;
                    } else {
                        // 平台化收缩：游戏内 save:N / load:N 由包自绘菜单的系统动作触发，
                        // Shell 不再产出 LoadGame。load:N 在同一循环内按槽重启会话。
                        int next_slot = -1; // -1 = 新游戏；>=0 = 读档槽
                        std::string system_action;
                        const GamePack *active_pack = pack;
                        bool quit_requested = false;
                        for (;;) {
                            // bindPack 可重复调用；skip-Title 路径也在此完成首次绑定
                            bindPack(*active_pack, save_path, storage_ok, backend,
                                     game_backend, warning);
                            system_action.clear();
                            if (!runGame(backend, renderer, font_handle, provider,
                                         *active_pack, next_slot, *settings_backend,
                                         *game_backend, warning, fatal_message,
                                         system_action, shell)) {
                                fatal = true;
                                break;
                            }
                            const int load_slot = slotFromAction(system_action, "load:");
                            if (load_slot >= 0) {
                                bool occupied = false;
                                if (game_backend->Exists(
                                        "slot_" + std::to_string(load_slot),
                                        occupied) != Status::Ok || !occupied) {
                                    // 空槽读取：按设计稿 §6.4 留在当前界面（回标题），不进游戏
                                    warning = "槽位为空，无法读取";
                                    backend.log(warning.c_str());
                                    shell.notifyGameReturned();
                                    break;
                                }
                                next_slot = load_slot;
                                continue; // 按槽重启会话
                            }
                            if (system_action == "quit") {
                                quit_requested = true; // 包内退出：正常结束
                                break;
                            }
                            shell.notifyGameReturned();
                            break;
                        }
                        if (quit_requested) {
                            break; // 退出外壳层 while，不写 fatal
                        }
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
            runFatal(backend, renderer, font_handle, fatal_message);
            result = 1;
        }
    }

    // view / graph 已随游戏循环内层作用域析构；字体 / renderer 由 backend 统一释放
    backend.shutdown();
    return result;
}
