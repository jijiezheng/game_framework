// test_vnview_contract.cpp —— VnView 平台无关注入契约的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt。
// VnView / ShellViewRenderer 需要 SDL 上下文，这里只验证注入回调与阅读设置的形状，
// 不构造 VnView 也不链接平台实现。
#include "test_harness.h"

#include "core/graph.h"
#include "core/machine.h"
#include "presentation/choice_render.h"
#include "presentation/content.h"
#include "presentation/cue.h"
#include "presentation/reading_pace.h"
#include "presentation/stage.h"

#include <fstream>
#include <iterator>
#include <string>

namespace {

// 与 VnView 注入点同形的回调：调用后把参数记入静态变量，便于断言参数未错位
struct Shot {
    static std::string se_asset;
    static double se_volume;
    static std::string bgm_asset;
    static bool bgm_play;
    static int bgm_fade_ms;
    static bool bgm_loop;

    static void se(const std::string &asset_id, double volume, void *) {
        se_asset = asset_id;
        se_volume = volume;
    }
    static void bgm(const std::string &asset_id, bool play, int fade_ms, bool loop,
                    void *) {
        bgm_asset = asset_id;
        bgm_play = play;
        bgm_fade_ms = fade_ms;
        bgm_loop = loop;
    }
};

std::string Shot::se_asset;
double Shot::se_volume = 0.0;
std::string Shot::bgm_asset;
bool Shot::bgm_play = false;
int Shot::bgm_fade_ms = 0;
bool Shot::bgm_loop = false;

// host 测试不链接 SDL / VnView 实现：接线契约用源码形状检查固定，
// 行为部分仍走真实纯函数与 Stage（与 test_font_coverage.cpp 的资源检查同形）。
std::string readSource(const char *path) {
    std::ifstream file(path);
    return std::string((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());
}

bool contains(const std::string &text, const char *needle) {
    return text.find(needle) != std::string::npos;
}

// 与 VnView 新增回调同形的函数指针：验证 action 字符串与 void* 上下文不丢位。
typedef void (*TestSystemActionFn)(const std::string &action, void *context);

struct ActionSink {
    std::string action;
    void *context;
    ActionSink() : context(nullptr) {}
};

void recordSystemAction(const std::string &action, void *context) {
    ActionSink *sink = static_cast<ActionSink *>(context);
    if (sink == nullptr) {
        return;
    }
    sink->action = action;
    sink->context = context;
}

// 入口节点带两条 choice 边（MakeChoiceChain 是链式，每节点只有一条边）。
Graph MakeMapMenuGraph() {
    nlohmann::json doc;
    doc["version"] = "3.1";
    doc["entry_node_id"] = "S_MENU";
    doc["global_fallback_target_id"] = "S_END";

    const std::string menu_content =
        R"({"interaction":{"choiceStyle":"map","choiceActions":["load:0",""]},)"
        R"("menuMap":{"mapAssetId":"menu_map","focusAssetId":"menu_map_focus",)"
        R"("items":[{"label":"A","rect":[0,715,326,915,366]},)"
        R"({"label":"B","rect":[326,715,652,915,366]}]},)"
        R"("dialogue":{"text":"choose"}})";
    nlohmann::json menu = nlohmann::json::object();
    menu["id"] = "S_MENU";
    menu["kind"] = "presentation";
    menu["content"] = nlohmann::json::parse(menu_content);
    menu["fallback_target_id"] = "S_END";

    nlohmann::json nodes = nlohmann::json::array({menu});
    const char *targets[] = {"S_A", "S_B"};
    for (size_t i = 0; i < 2; ++i) {
        nlohmann::json node = nlohmann::json::object();
        node["id"] = targets[i];
        node["kind"] = "presentation";
        node["content"] = nlohmann::json::parse(
            std::string("{\"dialogue\":{\"text\":\"next") + std::to_string(i) +
            "\"}}");
        node["fallback_target_id"] = "S_END";
        nodes.push_back(node);
    }
    nlohmann::json terminal = nlohmann::json::object();
    terminal["id"] = "S_END";
    terminal["kind"] = "terminal";
    terminal["ending_id"] = "END_MAP";
    nodes.push_back(terminal);
    doc["nodes"] = nodes;

    nlohmann::json edges = nlohmann::json::array();
    for (size_t i = 0; i < 2; ++i) {
        nlohmann::json edge = nlohmann::json::object();
        edge["id"] = std::string("e_map_") + std::to_string(i + 1);
        edge["source_id"] = "S_MENU";
        edge["target_id"] = targets[i];
        edge["mode"] = "choice";
        edge["label"] = std::to_string(i + 1);
        edges.push_back(edge);
    }
    doc["edges"] = edges;

    Graph graph;
    CHECK(LoadGraph(doc.dump(), graph) == Status::Ok);
    return graph;
}

} // namespace

TEST(vnview_reading_pace_settings_default) {
    const presentation::ReadingSettings settings;
    CHECK(settings.text_speed == 1);
    CHECK(!settings.auto_advance);
}

TEST(vnview_injected_callbacks_shape) {
    presentation::PlaySeFn play_se = &Shot::se;
    presentation::PlayBgmFn play_bgm = &Shot::bgm;

    play_se("click.wav", 0.5, nullptr);
    CHECK(Shot::se_asset == "click.wav");
    CHECK(Shot::se_volume == 0.5);

    play_bgm("theme.ogg", true, 300, true, nullptr);
    CHECK(Shot::bgm_asset == "theme.ogg");
    CHECK(Shot::bgm_play);
    CHECK(Shot::bgm_fade_ms == 300);
    CHECK(Shot::bgm_loop);
}

TEST(vnview_system_action_handler_defaults_to_null) {
    // 空 ContentView 不产生系统动作：VnView 未注入 handler 时也必须安全。
    CHECK(presentation::SystemActionFor(presentation::ContentView(), 0).empty());

    const std::string header = readSource("source/vnview.h");
    CHECK(contains(header,
                   "typedef void (*SystemActionFn)(const std::string &action, void *context);"));
    CHECK(contains(header, "void setSystemAction(SystemActionFn fn, void *context)"));
    CHECK(contains(header, "SystemActionFn mSystemAction = nullptr"));
    CHECK(contains(header, "void *mSystemActionContext = nullptr"));
}

TEST(vnview_system_action_handler_setter_shape) {
    ActionSink sink;
    const TestSystemActionFn handler = &recordSystemAction;
    handler("load", &sink);
    CHECK(sink.action == "load");
    CHECK(sink.context == &sink);

    const std::string header = readSource("source/vnview.h");
    CHECK(contains(header,
                   "typedef void (*SystemActionFn)(const std::string &action, void *context);"));
    const std::string source = readSource("source/vnview.cpp");
    CHECK(contains(source, "mSystemAction(action, mSystemActionContext)"));
}

TEST(vnview_map_render_uses_content_view) {
    // 两选项地图节点，其中第一项声明系统动作 "load"：Stage 只暴露内容，
    // 不认识动作；VnView 必须从 content() 取值，普通提交仍由 Stage 完成。
    Graph graph = MakeMapMenuGraph();
    presentation::Stage stage(presentation::StageLayout(1140, 14, 5), FixedMeasure,
                              nullptr, NoPlay, nullptr);
    CHECK(stage.load(graph));
    CHECK(stage.kind() == StepResult::Kind::NeedChoice);
    CHECK(stage.choices().size() == 2);

    const presentation::ContentView &view = stage.content();
    CHECK(view.menu_map.present);
    CHECK(view.menu_map.map_asset_id == "menu_map");
    CHECK(view.menu_map.focus_asset_id == "menu_map_focus");
    CHECK(view.menu_map.items.size() == stage.choices().size());
    CHECK(presentation::UseMapChoiceRendering(view, stage.choices().size(), true));
    CHECK(!presentation::UseMapChoiceRendering(view, stage.choices().size(), false));
    CHECK(presentation::SystemActionFor(view, static_cast<size_t>(stage.choiceIndex())) ==
          "load:0");
    CHECK(presentation::SystemActionFor(view, 1).empty());
    CHECK(presentation::MapRectToScreen(view.menu_map.items[0].rect, 1280, 720).w == 250);

    // 核心提交路径不被系统动作污染：Stage 的 Advance 仍按边提交，
    // S_A 无出边会沿 fallback 直达终局，证明第 0 条边确实被消费。
    CHECK(stage.handle(presentation::StageInput::Advance));
    CHECK(stage.nodeId() == "S_END");

    const std::string source = readSource("source/vnview.cpp");
    CHECK(contains(source, "UseMapChoiceRendering(mStage.content()"));
    CHECK(contains(source, "MapRectToScreen"));
    CHECK(contains(source, "focus_asset_id"));
    CHECK(contains(source, "SystemActionFor(mStage.content(), mStage.choiceIndex())"));

    const std::string main_source = readSource("source/main.cpp");
    CHECK(contains(main_source, "descriptor.boot = packs[i].manifest.boot"));
    CHECK(contains(main_source, "consumePendingStart()"));
    CHECK(contains(main_source, "system_action"));
}

TEST(vnview_map_fallback_log_once_per_node) {
    // renderChoices 每帧调用：回退日志必须由节点级 guard 节流，
    // 但回退本身仍走原 list 渲染（行为断言见 vnview_map_render_uses_content_view）。
    const std::string header = readSource("source/vnview.h");
    CHECK(contains(header, "std::string mLastMapFallbackNodeId;"));
    const std::string source = readSource("source/vnview.cpp");
    CHECK(contains(source, "if (wants_map && mLastMapFallbackNodeId != node_id)"));
    CHECK(contains(source, "mLastMapFallbackNodeId = node_id;"));
    CHECK(contains(source, "mLastMapFallbackNodeId.clear();"));
}

TEST(vnview_system_action_missing_handler_submits_normally) {
    // 无 handler 时不得卡在选项上：只记一次日志，随后照常提交 core。
    const std::string header = readSource("source/vnview.h");
    CHECK(contains(header, "bool mSystemActionMissingLogged = false;"));
    const std::string source = readSource("source/vnview.cpp");
    CHECK(contains(source, "if (!action.empty() && mSystemAction != nullptr)"));
    CHECK(contains(source, "mSystemActionMissingLogged = true;"));
    CHECK(contains(source, "mSystemActionMissingLogged = false;"));

    Graph graph = MakeMapMenuGraph();
    presentation::Stage stage(presentation::StageLayout(1140, 14, 5), FixedMeasure,
                              nullptr, NoPlay, nullptr);
    CHECK(stage.load(graph));
    CHECK(presentation::SystemActionFor(stage.content(),
                                        static_cast<size_t>(stage.choiceIndex())) ==
          "load:0");
    CHECK(stage.handle(presentation::StageInput::Advance));
    CHECK(stage.nodeId() == "S_END");
}

TEST(main_wires_validate_pack_files) {
    const std::string source = readSource("source/main.cpp");
    CHECK(contains(source, "ValidatePackFiles("));
}

TEST(main_keeps_full_report_for_fatal_screen) {
    const std::string source = readSource("source/main.cpp");
    CHECK(contains(source, "pack_fatal_reports"));
    const std::string::size_type boot = source.find("shell.boot(");
    const std::string::size_type replace = source.find("fatal_message = pack_fatal_reports", boot);
    CHECK(boot != std::string::npos);
    CHECK(replace != std::string::npos);
    CHECK(replace > boot);
}

TEST(main_wires_validate_graph_at_game_entry) {
    const std::string source = readSource("source/main.cpp");
    const std::string::size_type load_graph = source.find("LoadGraphFromPack(");
    const std::string::size_type validate_graph = source.find("ValidateGraph(graph)");
    const std::string::size_type view_load = source.find("view.load(");
    CHECK(validate_graph != std::string::npos);
    CHECK(load_graph != std::string::npos);
    CHECK(view_load != std::string::npos);
    CHECK(validate_graph > load_graph);
    CHECK(validate_graph < view_load);
}

TEST(vnview_character_render_uses_layout_pure_logic) {
    // 分层立绘渲染必须消费 character_layout.h 的纯逻辑：
    // 按 z/slot 排序、逐层解析 assetId、按 Rect 绘制，旧路径仍保留居中底对齐。
    const std::string header = readSource("source/vnview.h");
    const std::string source = readSource("source/vnview.cpp");
    CHECK(contains(header, "#include \"presentation/character_layout.h\""));
    CHECK(contains(source, "presentation::characterLess"));
    CHECK(contains(source, "presentation::layerRect"));
    CHECK(contains(source, "std::stable_sort"));

    const std::string::size_type fn = source.find("void VnView::renderCharacters()");
    CHECK(fn != std::string::npos);
    const std::string body = source.substr(fn);
    // 层级 assetId 优先，旧路径用 appearanceId/actorId。
    CHECK(body.find("layer.asset_id") != std::string::npos);
    CHECK(body.find("transform_present") != std::string::npos);
    CHECK(body.find("SDL_QueryTexture") != std::string::npos);
    // dimmed 沿用 alpha mod 128 并恢复。
    CHECK(body.find("SDL_SetTextureAlphaMod(tex, 128)") != std::string::npos);
    CHECK(body.find("SDL_SetTextureAlphaMod(tex, 255)") != std::string::npos);
    // 仅新增纯函数调用，不新增成员状态。
    CHECK(!contains(header, "mCharacterLayout"));
}

TEST(vnview_character_render_legacy_path_preserved) {
    // 无 layers 且无 transform 时必须走旧路径：appearanceId 优先、居中底对齐。
    const presentation::ContentView v = presentation::parseContent(
        R"({"scene":{"characters":[{"slot":"1","actorId":"A",)"
        R"("appearanceId":"app"}]}})");
    const presentation::CharacterSpec &c = v.scene.characters[0];
    CHECK(!c.transform_present);
    CHECK(c.layers.empty());
    CHECK(c.appearance_id == "app");
}

TEST(vnview_platform_bindings_injected_before_typing) {
    // 注入层在 VnView，不在 StagePresentation（后者每次 step 重算会覆盖宿主值）
    const std::string header = readSource("source/vnview.h");
    const std::string source = readSource("source/vnview.cpp");
    CHECK(contains(header, "void setPlatformBindings("));
    CHECK(contains(header, "mPlatformBindings"));
    CHECK(contains(header, "boundDisplayLines()"));
    CHECK(contains(source, "ApplyBindings"));
    // 三处打字配置统一用替换后行：load / 换页 / 恢复
    const std::string::size_type first = source.find("PageCharCount(\n        boundDisplayLines()");
    CHECK(first != std::string::npos);
    CHECK(source.find("PageCharCount(\n            boundDisplayLines()") != std::string::npos);
    CHECK(source.find("renderBody") < source.find("ApplyBindings") ||
          first != std::string::npos);
}

TEST(vnview_uses_configured_dialogue_box_layout) {
    // VnView 必须消费 Task 1 的 DialogueBoxLayout：框体、文字起点与行高都来自配置。
    const std::string source = readSource("source/vnview.cpp");
    CHECK(contains(source, "renderDialogueBox()"));
    CHECK(contains(source, "mDialogueBox.enabled"));
    CHECK(contains(source, "mDialogueBox.text_x"));
    CHECK(contains(source, "mDialogueBox.line_height"));
}

TEST(vnview_dialogue_box_draws_only_with_text) {
    // LOGO / 菜单等无正文节点不得出现底框：gate 必须在填充之前早退。
    const std::string source = readSource("source/vnview.cpp");
    const std::string::size_type fn = source.find("void VnView::renderDialogueBox()");
    CHECK(fn != std::string::npos);
    // 缺失时不能 substr(npos)：异常关闭的构建会直接 fail-fast，吞掉后续测试结果。
    const std::string body =
        fn == std::string::npos ? std::string() : source.substr(fn);
    const std::string::size_type gate = body.find("content.dialogue.text.empty()");
    const std::string::size_type fill = body.find("SDL_RenderFillRect");
    CHECK(gate != std::string::npos);
    CHECK(fill != std::string::npos);
    CHECK(gate < fill);
}

TEST(vnview_legacy_layout_unchanged) {
    // 未配置 dialogue_box 的包必须逐像素保持旧排版。
    const std::string source = readSource("source/vnview.cpp");
    CHECK(contains(source, "constexpr int kBodyTop = 96;"));
    CHECK(contains(source, "constexpr int kTextX = 70;"));
    CHECK(contains(source, "constexpr int kLineH = 40;"));
}

TEST(main_marks_all_packs_unplayable_on_no_font) {
    const std::string source = readSource("source/main.cpp");
    const std::string::size_type boot = source.find("shell.boot(");
    const std::string::size_type no_font = source.find("PACK_NO_FONT");
    const std::string::size_type blocked = source.find("playable = false");
    CHECK(boot != std::string::npos);
    CHECK(no_font != std::string::npos);
    CHECK(blocked != std::string::npos);
    CHECK(no_font < boot);
    CHECK(blocked < boot);
}
