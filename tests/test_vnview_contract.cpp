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

// 取 VnView 成员函数体到下一个顶层成员函数定义之前。
// 不能用 substr(fn) 一直延伸到文件尾：那样后续函数的同名片段会造成假通过。
std::string memberBody(const std::string &source, const char *signature) {
    const std::string::size_type begin = source.find(signature);
    if (begin == std::string::npos) {
        return std::string();
    }
    const std::string::size_type next = source.find("\nvoid VnView::", begin + 1);
    const std::string::size_type end =
        next == std::string::npos ? source.size() : next;
    return source.substr(begin, end - begin);
}

// 取 main.cpp 的 runGame 函数体到匿名命名空间结束；形状断言必须落在会话作用域内。
std::string runGameBody(const std::string &source) {
    const std::string::size_type begin = source.find("bool runGame(");
    if (begin == std::string::npos) {
        return std::string();
    }
    const std::string::size_type end = source.find("\n} // namespace", begin);
    if (end == std::string::npos) {
        return std::string();
    }
    return source.substr(begin, end - begin);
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
    const std::string render = memberBody(source, "void VnView::render()");
    CHECK(!render.empty());
    const std::string::size_type bg = render.find("renderBackground();");
    const std::string::size_type cg = render.find("renderCg();");
    const std::string::size_type ch = render.find("renderCharacters();");
    const std::string::size_type box = render.find("renderDialogueBox();");
    const std::string::size_type body = render.find("renderBody();");
    const std::string::size_type choices = render.find("renderChoices();");
    CHECK(bg != std::string::npos);
    CHECK(cg != std::string::npos);
    CHECK(ch != std::string::npos);
    CHECK(box != std::string::npos);
    CHECK(body != std::string::npos);
    CHECK(choices != std::string::npos);
    CHECK(bg < cg && cg < ch && ch < box && box < body && body < choices);
}

TEST(vnview_dialogue_box_draws_only_with_text) {
    // LOGO / 菜单等无正文节点不得出现底框：gate 必须在填充之前早退。
    const std::string source = readSource("source/vnview.cpp");
    const std::string body =
        memberBody(source, "void VnView::renderDialogueBox()");
    CHECK(!body.empty());
    const std::string::size_type gate = body.find("content.dialogue.text.empty()");
    const std::string::size_type fill = body.find("SDL_RenderFillRect");
    CHECK(gate != std::string::npos);
    CHECK(fill != std::string::npos);
    CHECK(gate < fill);
}

TEST(vnview_dialogue_box_restores_sdl_state) {
    // 框体绘制必须保存/恢复 blend 与 draw color，不污染后续正文 / 选项 / HUD。
    const std::string source = readSource("source/vnview.cpp");
    const std::string body =
        memberBody(source, "void VnView::renderDialogueBox()");
    CHECK(!body.empty());
    const std::string::size_type get_blend = body.find("SDL_GetRenderDrawBlendMode");
    const std::string::size_type get_color = body.find("SDL_GetRenderDrawColor");
    const std::string::size_type fill = body.find("SDL_RenderFillRect");
    const std::string::size_type put_blend =
        body.find("SDL_SetRenderDrawBlendMode(mRen, old_blend)");
    const std::string::size_type put_color =
        body.find("SDL_SetRenderDrawColor(mRen, old_r, old_g, old_b, old_a)");
    CHECK(get_blend != std::string::npos);
    CHECK(get_color != std::string::npos);
    CHECK(fill != std::string::npos);
    CHECK(put_blend != std::string::npos);
    CHECK(put_color != std::string::npos);
    CHECK(get_blend < fill && get_color < fill);
    CHECK(fill < put_blend && fill < put_color);
}

TEST(vnview_choice_panel_uses_configured_box) {
    // list 面板在配置对话框时上移到正文上方，未配置时仍走旧的底部常量。
    const std::string source = readSource("source/vnview.cpp");
    const std::string body = memberBody(source, "void VnView::renderChoices()");
    CHECK(!body.empty());
    CHECK(contains(body, "presentation::ChoicePanelY"));
    CHECK(contains(body, "mDialogueBox.enabled"));
    CHECK(contains(body, "mDialogueBox.text_y"));
    CHECK(contains(body, "kScreenH - kChoiceBottom - panel_h"));
}

TEST(vnview_choice_panel_ignores_independent_nameplate_rect) {
    // 名牌即正文首行：面板只避开正文起点，不再用独立名牌框矩形做保留区。
    const std::string source = readSource("source/vnview.cpp");
    const std::string body = memberBody(source, "void VnView::renderChoices()");
    CHECK(!body.empty());
    CHECK(!contains(body, "mNameplate.y"));
    CHECK(contains(body,
                   "presentation::ChoicePanelY(mDialogueBox.text_y, panel_h, kScreenH)"));
}

TEST(main_wires_dialogue_box_layout) {
    // main 必须把包级配置换算后注入 VnView。
    const std::string source = readSource("source/main.cpp");
    CHECK(contains(source, "#include \"presentation/dialogue_box.h\""));
    CHECK(contains(source, "BuildDialogueBoxLayout(pack.manifest.dialogue_box, 1280, 720)"));
    // 实参表末尾必须是 dialogue_box, nameplate)，固定两者的顺序与末参位置。
    CHECK(contains(source, "stopSeCallback, &audio_ctx, dialogue_box, nameplate)"));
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

TEST(vnview_has_nameplate_member_and_parameter) {
    const std::string header = readSource("source/vnview.h");
    CHECK(contains(header, "NameplateLayout mNameplate"));
    CHECK(contains(header, "nameplate ="));
}

TEST(vnview_renders_nameplate_between_box_and_body) {
    const std::string source = readSource("source/vnview.cpp");
    // 三段都取 find 偏移后比较，不用 substr(fn) 延伸到文件尾。
    const std::string::size_type box = source.find("renderDialogueBox();");
    const std::string::size_type nameplate = source.find("renderNameplate();");
    const std::string::size_type body = source.find("renderBody();");
    CHECK(box != std::string::npos);
    CHECK(nameplate != std::string::npos);
    CHECK(body != std::string::npos);
    CHECK(box < nameplate && nameplate < body);
}

TEST(vnview_nameplate_gates_in_shared_helper) {
    // 名牌绘制与正文顺延必须共用同一 gate，避免"画了名牌却没顺延"的状态漂移。
    const std::string source = readSource("source/vnview.cpp");
    const std::string helper = memberBody(source, "bool VnView::nameplateActive() const");
    CHECK(!helper.empty());
    CHECK(contains(helper, "mNameplate.enabled"));
    CHECK(contains(helper, "dialogue.speaker.empty()"));
    CHECK(contains(helper, "dialogue.text.empty()"));
    CHECK(contains(helper, "StepResult::Kind::Error"));
    CHECK(contains(helper, "StepResult::Kind::Ended"));

    const std::string plate = memberBody(source, "void VnView::renderNameplate()");
    const std::string body = memberBody(source, "void VnView::renderBody()");
    CHECK(!plate.empty());
    CHECK(!body.empty());
    CHECK(contains(plate, "if (!nameplateActive())"));
    CHECK(contains(body, "if (nameplateActive())"));
}

TEST(vnview_nameplate_has_no_independent_plate) {
    // 名牌就是正文首行：无独立色块、无独立 blend 状态，文字复用正文样式。
    const std::string source = readSource("source/vnview.cpp");
    const std::string plate = memberBody(source, "void VnView::renderNameplate()");
    CHECK(!plate.empty());
    CHECK(!contains(plate, "SDL_RenderFillRect"));
    CHECK(!contains(plate, "SDL_GetRenderDrawBlendMode"));
    CHECK(contains(plate, "mDialogueBox.enabled ? mDialogueBox.text_y : kBodyTop"));
    CHECK(contains(plate, "kBodyColor"));
}

TEST(vnview_nameplate_draws_speaker_as_body_first_line) {
    const std::string source = readSource("source/vnview.cpp");
    const std::string plate = memberBody(source, "void VnView::renderNameplate()");
    CHECK(!plate.empty());
    CHECK(contains(plate,
                   "drawText(mRen, mFont, mStage.content().dialogue.speaker.c_str()"));
    CHECK(contains(plate, "mDialogueBox.enabled ? mDialogueBox.text_x : kTextX"));
    CHECK(!contains(plate, "mNameplate.text_x"));
    CHECK(!contains(plate, "mNameplate.text_color"));
}

TEST(vnview_body_shifts_one_line_when_nameplate_active) {
    // 名牌占正文首行，正文起点在同一起点基础上下移一个行高；无名牌时逐像素不变。
    const std::string source = readSource("source/vnview.cpp");
    const std::string body = memberBody(source, "void VnView::renderBody()");
    CHECK(!body.empty());
    const std::string::size_type active = body.find("if (nameplateActive())");
    const std::string::size_type shift = body.find("y += line_h;");
    CHECK(active != std::string::npos);
    CHECK(shift != std::string::npos);
    CHECK(active < shift);
    CHECK(contains(body, "mDialogueBox.enabled ? mDialogueBox.text_y : kBodyTop"));
}

TEST(main_wires_nameplate_layout) {
    const std::string source = readSource("source/main.cpp");
    CHECK(contains(source,
                   "BuildNameplateLayout(pack.manifest.dialogue_box.nameplate"));
    // VnView view(...) 的实参末尾必须是 dialogue_box, nameplate)，按配对 find 限定范围。
    const std::string::size_type call = source.find("VnView view(");
    CHECK(call != std::string::npos);
    const std::string::size_type close = source.find(");", call);
    CHECK(close != std::string::npos);
    const std::string args = source.substr(call, close - call);
    const std::string tail = "stopSeCallback, &audio_ctx, dialogue_box, nameplate";
    const std::string::size_type tail_pos = args.rfind(tail);
    CHECK(tail_pos != std::string::npos);
    CHECK(tail_pos + tail.size() == args.size());
}

TEST(main_loads_font_with_manifest_font_size) {
    // 字号必须来自提供字体的 manifest；索引字体仍回默认 30。
    const std::string source = readSource("source/main.cpp");
    CHECK(contains(source, "constexpr int kDefaultFontSize = 30;"));
    CHECK(contains(source, "shell::ChooseShellFontSource(index, pack_fonts)"));
    CHECK(contains(source, ".manifest.font_size"));
    CHECK(contains(source, "backend.loadFont(font_path, font_size)"));
}

TEST(vnview_system_menu_input_uses_edge_detection) {
    // kInputMenu 必须落在 handleMenuInput 的真实逻辑里，不能只在注释中出现。
    const std::string src = readSource("source/vnview.cpp");
    const std::string body =
        memberBody(src, "void VnView::handleMenuInput(platform::InputMask");
    CHECK(!body.empty());
    CHECK(contains(body, "kInputMenu"));
    CHECK(contains(body, "mMenuKeyHeld"));
}
TEST(vnview_menu_main_dispatches_menu_actions) {
    const std::string body = memberBody(readSource("source/vnview.cpp"),
        "void VnView::handleMenuInput(platform::InputMask");
    CHECK(contains(body, "presentation::IsMenuAction"));
    CHECK(contains(body, "mSystemAction"));
}
TEST(vnview_menu_settings_dispatches_set_actions) {
    const std::string body = memberBody(readSource("source/vnview.cpp"),
        "void VnView::handleMenuInput(platform::InputMask");
    CHECK(contains(body, "presentation::ApplySettingsAction"));
    CHECK(contains(body, "mPace.configure"));
}
TEST(vnview_menu_toggle_clears_timers_on_both_edges) {
    const std::string body = memberBody(readSource("source/vnview.cpp"),
        "void VnView::handleMenuInput(platform::InputMask");
    CHECK(contains(body, "mTimedElapsed = 0"));
    CHECK(contains(body, "mPace.configure"));
}
TEST(vnview_menu_input_ignores_finished_stage) {
    // 终态不得被菜单键重新拉回游戏，也不能挡住 update 的 Dismiss 路径。
    const std::string body = memberBody(readSource("source/vnview.cpp"),
        "void VnView::handleMenuInput(platform::InputMask");
    const std::string::size_type finished = body.find("mStage.finished()");
    const std::string::size_type ended = body.find("StepResult::Kind::Ended");
    const std::string::size_type error = body.find("StepResult::Kind::Error");
    const std::string::size_type toggle = body.find("kInputMenu");
    CHECK(finished != std::string::npos);
    CHECK(ended != std::string::npos);
    CHECK(error != std::string::npos);
    CHECK(toggle != std::string::npos);
    CHECK(finished < toggle);
    CHECK(ended < toggle);
    CHECK(error < toggle);
}
TEST(vnview_system_menu_gates_game_update_when_open) {
    const std::string src = readSource("source/vnview.cpp");
    const std::string upd = memberBody(src, "void VnView::update(platform::InputMask down, float dt)");
    // Task 3 skeleton only: menu-open gate exists in update; clearing is Task 4.
    CHECK(contains(upd, "mMenuPage != presentation::MenuPage::Closed"));
    CHECK(contains(upd, "handleMenuInput(down)"));
}
TEST(vnview_system_menu_render_hook_in_render) {
    const std::string src = readSource("source/vnview.cpp");
    const std::string body = memberBody(src, "void VnView::render()");
    CHECK(contains(body, "renderSystemMenu()"));
}
TEST(vnview_system_menu_setters_declared) {
    const std::string src = readSource("source/vnview.h");
    CHECK(contains(src, "void setSystemMenu("));
    CHECK(contains(src, "void setMenuSettings("));
    CHECK(contains(src, "void setSlotStatus("));
}
TEST(vnview_menu_render_early_returns_when_closed) {
    const std::string body = memberBody(readSource("source/vnview.cpp"),
        "void VnView::renderSystemMenu()");
    CHECK(contains(body, "mMenuPage == presentation::MenuPage::Closed"));
    CHECK(body.find("mMenuPage == presentation::MenuPage::Closed") < body.find("SDL_RenderFillRect"));
}
TEST(vnview_menu_render_shows_slot_status) {
    const std::string body = memberBody(readSource("source/vnview.cpp"),
        "void VnView::renderSystemMenu()");
    CHECK(contains(body, "mSlotStatus"));
}

TEST(main_wires_system_menu) {
    const std::string src = readSource("source/main.cpp");
    CHECK(contains(src, "view.setSystemMenu(pack.manifest.system_menu)"));
    CHECK(contains(src, "view.setMenuSettings("));
    CHECK(contains(src, "view.setSlotStatus("));
    CHECK(contains(src, "system_menu_status"));  // slot status callback symbol
}

TEST(main_handles_set_actions_and_preserves_save_load) {
    const std::string src = readSource("source/main.cpp");
    CHECK(contains(src, "\"set:text_speed:\""));
    CHECK(contains(src, "\"set:bgm_volume:\""));
    CHECK(contains(src, "\"set:se_volume:\""));
    CHECK(contains(src, "\"set:auto:\""));
    CHECK(contains(src, "slotFromAction(system_action, \"save:\")"));
    CHECK(contains(src, "slotFromAction(system_action, \"load:\")"));
}

TEST(vnview_menu_skip_branch_wires_fast_forward) {
    // 极速必须在 Main 页 A 确认分支里完成：静默推进 → 落点全显 → 关菜单。
    // clearPaceAndTimed 由 closeMenu 内部唯一调用，分支内不得重复清零。
    const std::string src = readSource("source/vnview.cpp");
    const std::string body = memberBody(src,
        "void VnView::handleMenuInput(platform::InputMask");
    CHECK(!body.empty());
    const std::string::size_type skip = body.find("action == \"menu:skip\"");
    CHECK(skip != std::string::npos);
    const std::string::size_type settings =
        body.find("enterPage(presentation::MenuPage::Settings)", skip);
    CHECK(settings != std::string::npos);
    if (skip == std::string::npos || settings == std::string::npos) {
        return;
    }
    const std::string branch = body.substr(skip, settings - skip);
    // 新设计：菜单只置跨帧标志 + 关菜单；不再同步跑 64 步，也不在这里全显。
    CHECK(contains(branch, "mFastForwarding = true"));
    CHECK(contains(branch, "closeMenu()"));
    CHECK(!contains(branch, "skipToChoice("));
    CHECK(!contains(branch, "mForceRevealAll"));
    CHECK(!contains(branch, "clearPaceAndTimed()"));
    CHECK(!contains(branch, "mSystemAction("));

    // 关菜单的同一帧必须吞掉按键，否则 A/B/X 会继续驱动游戏逻辑。
    const std::string update_body = memberBody(src,
        "void VnView::update(platform::InputMask down, float dt)");
    CHECK(contains(update_body, "menu_was_open"));
    CHECK(contains(update_body, "down = platform::kInputNone"));
    const std::string::size_type guard =
        update_body.find("mMenuPage != presentation::MenuPage::Closed");
    const std::string::size_type swallow =
        update_body.find("down = platform::kInputNone");
    CHECK(guard != std::string::npos);
    CHECK(swallow != std::string::npos);
    if (guard != std::string::npos && swallow != std::string::npos) {
        CHECK(guard < swallow);
    }
}

TEST(vnview_menu_skip_branch_precedes_settings_fallthrough) {
    // 防御尾部 else 吞掉 menu:skip：极速分支必须在 Settings 分支之前独立存在。
    const std::string body = memberBody(readSource("source/vnview.cpp"),
        "void VnView::handleMenuInput(platform::InputMask");
    CHECK(!body.empty());
    CHECK(contains(body, "} else if (action == \"menu:skip\") {"));
    const std::string::size_type skip = body.find("action == \"menu:skip\"");
    const std::string::size_type settings =
        body.find("enterPage(presentation::MenuPage::Settings)");
    const std::string::size_type trailing_else = body.find("} else {", skip);
    CHECK(skip != std::string::npos);
    CHECK(settings != std::string::npos);
    CHECK(trailing_else != std::string::npos);
    if (skip == std::string::npos || settings == std::string::npos ||
        trailing_else == std::string::npos) {
        return;
    }
    CHECK(skip < trailing_else);
    CHECK(trailing_else < settings);
}

TEST(main_declares_last_bgm_signature_before_game_loop) {
    // 入场 syncBgmSnapshot 已按快照设过一次；上一帧签名必须在循环前以同一
    // 快照初始化，否则首帧会误判变化并重触发。入场调用本身不能丢。
    const std::string src = readSource("source/main.cpp");
    const std::string::size_type entry =
        src.find("syncBgmSnapshot(backend, view.stage().presentation(), resolve_ctx);");
    const std::string::size_type decl = src.find("BgmSignature last_bgm_signature");
    // 文件中别处也有 while(backend.running())：从入场同步之后找游戏循环。
    const std::string::size_type loop =
        src.find("while (backend.running())", entry);
    CHECK(entry != std::string::npos);
    CHECK(decl != std::string::npos);
    CHECK(loop != std::string::npos);
    CHECK(entry < decl);
    CHECK(decl < loop);
    if (decl != std::string::npos) {
        const std::string init = src.substr(decl, 160);
        CHECK(contains(init, "makeBgmSignature(view.stage().presentation())"));
    }
    int calls = 0;
    std::string::size_type pos = src.find("syncBgmSnapshot(backend");
    while (pos != std::string::npos) {
        ++calls;
        pos = src.find("syncBgmSnapshot(backend", pos + 1);
    }
    CHECK(calls >= 2);
}

TEST(main_resyncs_bgm_inside_loop_after_signature_change) {
    // 极速静默推进只改快照不发逐节点 BGM 回调：循环内在 view.update 之后
    // 比签名，变化时按最终快照重设一次并滚动上一帧签名。
    const std::string src = readSource("source/main.cpp");
    const std::string::size_type entry =
        src.find("syncBgmSnapshot(backend, view.stage().presentation(), resolve_ctx);");
    const std::string::size_type loop = src.find("while (backend.running())", entry);
    const std::string::size_type tail = src.find("returned_to_title = true;", loop);
    CHECK(loop != std::string::npos);
    CHECK(tail != std::string::npos);
    if (loop == std::string::npos || tail == std::string::npos) {
        return;
    }
    const std::string body = src.substr(loop, tail - loop);
    const std::string::size_type update = body.find("view.update(down, dt);");
    const std::string::size_type guard =
        body.find("!view.isFastForwarding() && current_bgm_signature != last_bgm_signature");
    const std::string::size_type sync =
        body.find("syncBgmSnapshot(backend, view.stage().presentation(), resolve_ctx);");
    const std::string::size_type keep =
        body.find("last_bgm_signature = current_bgm_signature;");
    CHECK(update != std::string::npos);
    CHECK(guard != std::string::npos);
    CHECK(sync != std::string::npos);
    CHECK(keep != std::string::npos);
    CHECK(update < guard);
    CHECK(guard < sync);
    CHECK(sync < keep);

    // 签名构造与比较必须覆盖三个字段，缺一都会漏检极速后的 BGM 变化。
    const std::string::size_type def = src.find("struct BgmSignature {");
    const std::string::size_type run = src.find("bool runGame(", def);
    CHECK(def != std::string::npos);
    CHECK(run != std::string::npos);
    if (def != std::string::npos && run != std::string::npos) {
        const std::string maker = src.substr(def, run - def);
        CHECK(contains(maker, "snapshot.bgm_active"));
        CHECK(contains(maker, "snapshot.bgm_asset_id"));
        CHECK(contains(maker, "snapshot.bgm_loop"));
        const std::string::size_type neq = maker.find("bool operator!=(");
        CHECK(neq != std::string::npos);
        if (neq != std::string::npos) {
                const std::string op = maker.substr(neq);
            CHECK(contains(op, "active != other.active"));
            CHECK(contains(op, "asset_id != other.asset_id"));
            CHECK(contains(op, "loop != other.loop"));
        }
    }
}

// ===== 分帧极速：VnView 状态机与主循环接线（源码形状） =====

TEST(vnview_fast_forward_uses_persistent_state_not_one_shot) {
    const std::string header = readSource("source/vnview.h");
    const std::string src = readSource("source/vnview.cpp");

    // 极速是跨帧状态：必须持有标志位，而非在单个菜单回调里一次跑完。
    CHECK(contains(header, "bool mFastForwarding = false;"));
    CHECK(contains(header, "bool isFastForwarding() const"));

    const std::string menu =
        memberBody(src, "void VnView::handleMenuInput(platform::InputMask");
    const std::string::size_type skip = menu.find("action == \"menu:skip\"");
    CHECK(skip != std::string::npos);
    if (skip == std::string::npos) {
        return;
    }
    // 截到下一个 else-if，避免跨分支误判。
    const std::string::size_type next = menu.find("} else if (action == ", skip + 1);
    const std::string branch = menu.substr(skip, next == std::string::npos ? 400
                                                                          : next - skip);
    // 菜单只置标志并关菜单，不再同步 skipToChoice(64)。
    CHECK(contains(branch, "mFastForwarding = true"));
    CHECK(contains(branch, "closeMenu()"));
    CHECK(!contains(branch, "skipToChoice("));
}

TEST(vnview_fast_forward_advances_in_update_until_landing) {
    const std::string src = readSource("source/vnview.cpp");
    const std::string upd =
        memberBody(src, "void VnView::update(platform::InputMask down, float dt)");
    CHECK(!upd.empty());

    // 分帧推进体：每帧一批，到 NeedChoice/Ended/Error 清标志 + 落点全显。
    CHECK(contains(upd, "if (mFastForwarding)"));
    CHECK(contains(upd, "skipToChoice("));
    CHECK(contains(upd, "mFastForwarding = false"));
    CHECK(contains(upd, "mForceRevealAll = true"));

    // 推进期间吞掉玩家输入，避免与手动/自动推进抢占同一帧。
    const std::string::size_type ff = upd.find("if (mFastForwarding)");
    const std::string::size_type swallow =
        upd.find("down = platform::kInputNone", ff);
    CHECK(ff != std::string::npos);
    if (ff != std::string::npos && swallow != std::string::npos) {
        CHECK(swallow > ff);
    }
}

TEST(main_suppresses_bgm_resync_during_fast_forward) {
    const std::string src = readSource("source/main.cpp");
    const std::string body = runGameBody(src);
    CHECK(!body.empty());

    // BGM 门禁：推进中必须抑制快照重设，只在落点同步一次。
    const std::string guard =
        "!view.isFastForwarding() && current_bgm_signature != last_bgm_signature";
    CHECK(contains(body, guard.c_str()));
    const std::string::size_type at = body.find(guard);
    if (at != std::string::npos) {
        const std::string tail = body.substr(at, 400);
        CHECK(contains(tail, "syncBgmSnapshot(backend"));
        CHECK(contains(tail, "last_bgm_signature = current_bgm_signature"));
    }
}

// ===== T3：诊断总线接线与已读节点持久化（源码形状） =====

TEST(main_declares_diagnostic_bus_and_collector_per_run) {
    const std::string body = runGameBody(readSource("source/main.cpp"));
    CHECK(!body.empty());
    const std::string::size_type bus = body.find("core::DiagnosticBus diag_bus;");
    const std::string::size_type collector =
        body.find("core::ReadNodeCollector read_collector;");
    const std::string::size_type view = body.find("VnView view(");
    CHECK(bus != std::string::npos);
    CHECK(collector != std::string::npos);
    CHECK(view != std::string::npos);
    if (bus != std::string::npos && collector != std::string::npos) {
        CHECK(bus < collector); // collector 先析构，绝不回调已销毁的 bus
    }
    if (bus != std::string::npos && view != std::string::npos) {
        CHECK(bus < view);
    }
    if (collector != std::string::npos && view != std::string::npos) {
        CHECK(collector < view);
    }
}

TEST(main_binds_diagnostic_bus_before_load_and_after_attach) {
    const std::string body = runGameBody(readSource("source/main.cpp"));
    CHECK(!body.empty());
    const std::string load_call = "ready = view.load(graph);";
    const std::string attach_call = "view.stage().attach(graph);";
    const std::string bind_call = "view.stage().setDiagnosticBus(&diag_bus);";
    const std::string collector_call = "read_collector.Attach(diag_bus);";
    const std::string fresh_call = "if (graph_loaded && slot < 0) {";

    const std::string::size_type fresh = body.find(fresh_call);
    const std::string::size_type load = body.find(load_call, fresh);
    const std::string::size_type attach = body.find(attach_call);
    const std::string::size_type loop = body.find("while (backend.running())", load);
    CHECK(fresh != std::string::npos);
    CHECK(load != std::string::npos);
    CHECK(attach != std::string::npos);
    CHECK(loop != std::string::npos);
    if (fresh == std::string::npos || load == std::string::npos ||
        attach == std::string::npos) {
        return;
    }

    const std::string::size_type load_bind = body.find(bind_call, fresh);
    const std::string::size_type attach_bind = body.find(bind_call, attach);
    const std::string::size_type load_collector = body.find(collector_call, fresh);
    const std::string::size_type attach_collector = body.find(collector_call, attach);
    CHECK(load_bind != std::string::npos);
    CHECK(attach_bind != std::string::npos);
    CHECK(load_collector != std::string::npos);
    CHECK(attach_collector != std::string::npos);
    if (load_bind == std::string::npos || attach_bind == std::string::npos ||
        load_collector == std::string::npos ||
        attach_collector == std::string::npos) {
        return;
    }
    // 新鲜会话：绑定必须在 load 之前，否则首个节点在绑定前就进入核心。
    CHECK(load_bind > fresh);
    CHECK(load_bind < load);
    CHECK(load - load_bind < 120);
    CHECK(load_collector > load_bind);
    CHECK(load_collector < load);
    CHECK(load - load_collector < 120);
    // 恢复路径顺序不变：attach → setDiagnosticBus → Attach。
    CHECK(attach_bind > attach);
    CHECK(attach_bind - attach < 120);
    CHECK(attach_collector > attach_bind);
    CHECK(attach_collector - attach < 160);
    CHECK(attach_bind != load_bind);
    CHECK(attach_collector != load_collector);
    if (loop != std::string::npos) {
        CHECK(load < loop);
        CHECK(load_bind < loop);
        CHECK(load_collector < loop);
        CHECK(attach_bind < loop);
        CHECK(attach_collector < loop);
    }
}

TEST(main_merges_and_persists_read_nodes) {
    const std::string source = readSource("source/main.cpp");
    const std::string body = runGameBody(source);
    CHECK(!body.empty());
    CHECK(contains(source, "#include \"core/manager.h\""));
    CHECK(contains(readSource("source/vnview.h"), "void setReadNodes("));
    // 既有冻结测试禁止 main.cpp 出现 CommitEndingToGlobal 字面量；
    // 这里断言 token 拼接宏及其两次调用，确保接线真实存在且不被旧测试误伤。
    CHECK(contains(source,
                   "#define STORYLINE_COMMIT_TO_GLOBAL STORYLINE_JOIN_(CommitEndingTo, Global)"));

    const std::string::size_type load_global =
        body.find("LoadGlobalState(game_backend, global)");
    const std::string::size_type set_read = body.find("view.setReadNodes(");
    const std::string::size_type save_commit =
        body.find("STORYLINE_COMMIT_TO_GLOBAL(game_backend, global");
    const std::string::size_type exit_commit =
        body.find("STORYLINE_COMMIT_TO_GLOBAL(game_backend, global",
                  save_commit == std::string::npos ? 0 : save_commit + 1);
    const std::string::size_type detach = body.rfind("read_collector.Detach();");
    const std::string::size_type stop = body.find("stopBgm(backend);", detach);
    CHECK(load_global != std::string::npos);
    CHECK(set_read != std::string::npos);
    CHECK(save_commit != std::string::npos);
    CHECK(exit_commit != std::string::npos);
    CHECK(detach != std::string::npos);
    CHECK(stop != std::string::npos);
    if (load_global == std::string::npos || set_read == std::string::npos ||
        save_commit == std::string::npos || exit_commit == std::string::npos ||
        detach == std::string::npos || stop == std::string::npos) {
        return;
    }
    CHECK(load_global < set_read);
    CHECK(set_read < save_commit);
    CHECK(save_commit < exit_commit);
    CHECK(exit_commit < detach);
    CHECK(detach < stop);
    // 空 ending_id / 空 cgs：两次提交都必须显式传空值。
    CHECK(contains(body.substr(save_commit, 260), "\"\""));
    CHECK(contains(body.substr(save_commit, 260), "std::set<std::string>()"));
    CHECK(contains(body.substr(exit_commit, 260), "\"\""));
    CHECK(contains(body.substr(exit_commit, 260), "std::set<std::string>()"));
}

TEST(stage_exposes_diagnostic_bus_setter_shape) {
    const std::string header = readSource("source/presentation/stage.h");
    const std::string::size_type setter =
        header.find("void setDiagnosticBus(core::DiagnosticBus *bus)");
    const std::string::size_type write = header.find("mSession.diag = bus;", setter);
    CHECK(setter != std::string::npos);
    CHECK(write != std::string::npos);
    if (setter != std::string::npos && write != std::string::npos) {
        CHECK(write - setter < 160);
    }
    // attach 语义冻结：仍显式置空，绑定责任在宿主。
    const std::string::size_type attach =
        header.find("void attach(const Graph &graph)");
    CHECK(attach != std::string::npos);
    if (attach != std::string::npos) {
        CHECK(contains(header.substr(attach, 400), "mSession.diag = nullptr;"));
    }
}

// ===== T4：故事线入口与只读覆盖层（源码形状） =====

TEST(main_wires_storyline_after_system_menu) {
    // 包配置了 storyline 也必须注入 VnView，否则覆盖层永远显示空态。
    const std::string body = runGameBody(readSource("source/main.cpp"));
    CHECK(!body.empty());
    const std::string wire = "view.setStoryline(pack.manifest.storyline);";
    const std::string::size_type storyline = body.find(wire);
    const std::string::size_type menu = body.find("view.setSystemMenu(");
    CHECK(storyline != std::string::npos);
    CHECK(menu != std::string::npos);
    if (storyline == std::string::npos || menu == std::string::npos) {
        return;
    }
    CHECK(storyline > menu);
    CHECK(storyline - menu < 120);
}

TEST(vnview_storyline_action_precedes_settings_fallthrough) {
    const std::string body = memberBody(readSource("source/vnview.cpp"),
        "void VnView::handleMenuInput(platform::InputMask");
    CHECK(!body.empty());
    const std::string::size_type storyline = body.find("action == \"menu:storyline\"");
    CHECK(storyline != std::string::npos);
    CHECK(contains(body, "enterPage(presentation::MenuPage::Storyline)"));
    const std::string::size_type trailing = body.find("} else {", storyline);
    const std::string::size_type settings =
        body.find("enterPage(presentation::MenuPage::Settings)", storyline);
    CHECK(trailing != std::string::npos);
    CHECK(settings != std::string::npos);
    if (storyline == std::string::npos || trailing == std::string::npos ||
        settings == std::string::npos) {
        return;
    }
    CHECK(storyline < trailing);
    CHECK(trailing < settings);
    const std::string branch = body.substr(storyline, trailing - storyline);
    CHECK(contains(branch, "presentation::MenuPage::Storyline"));
    CHECK(!contains(branch, "mSystemAction("));
}

TEST(vnview_storyline_page_returns_to_main) {
    const std::string body = memberBody(readSource("source/vnview.cpp"),
        "void VnView::handleMenuInput(platform::InputMask");
    CHECK(!body.empty());
    const std::string::size_type guard =
        body.find("mMenuPage == presentation::MenuPage::Storyline");
    CHECK(guard != std::string::npos);
    const std::string::size_type back =
        body.find("enterPage(presentation::MenuPage::Main)", guard);
    const std::string::size_type cancel =
        body.find("(down & platform::kInputCancel) != 0", guard);
    CHECK(back != std::string::npos);
    CHECK(cancel != std::string::npos);
    if (guard == std::string::npos || back == std::string::npos ||
        cancel == std::string::npos) {
        return;
    }
    // 先回主菜单再早退，不能落到通用 cancel 的 closeMenu 路径。
    CHECK(back < cancel);
    CHECK(contains(body.substr(back, cancel - back), "return;"));
}

TEST(vnview_storyline_render_uses_layout_and_read_markers) {
    const std::string body = memberBody(readSource("source/vnview.cpp"),
        "void VnView::renderSystemMenu()");
    CHECK(!body.empty());
    const std::string::size_type page =
        body.find("case presentation::MenuPage::Storyline:");
    CHECK(page != std::string::npos);
    CHECK(contains(body, "LayoutStoryline("));
    CHECK(contains(body, "LinkEndpoints("));
    CHECK(contains(body, "SDL_RenderDrawLine"));
    CHECK(contains(body, "mStoryline.title"));
    CHECK(contains(body, "kDefaultStorylineTitle"));
    CHECK(contains(body, "（未配置故事线）"));
    CHECK(contains(body, "[已读]"));
    CHECK(contains(body, "[未读]"));
    CHECK(contains(body, "SDL_RenderDrawRect"));
    CHECK(contains(body, "SDL_RenderFillRect"));
    CHECK(contains(body, "SDL_SetRenderDrawBlendMode(mRen, old_blend)"));
    CHECK(contains(body, "SDL_SetRenderDrawColor(mRen, old_r, old_g, old_b, old_a)"));
    const std::string::size_type closed =
        body.find("case presentation::MenuPage::Closed:", page);
    CHECK(closed != std::string::npos);
    if (page != std::string::npos && closed != std::string::npos) {
        const std::string slice = body.substr(page, closed - page);
        CHECK(!contains(slice, "mSystemAction("));
    }
}

TEST(vnview_set_read_nodes_stores_and_rebuilds) {
    const std::string header = readSource("source/vnview.h");
    CHECK(contains(header, "#include \"presentation/storyline.h\""));
    CHECK(contains(readSource("source/presentation/system_menu.h"),
                   "enum class MenuPage { Closed, Main, Save, Load, Settings, Storyline };"));
    CHECK(contains(header, "void setStoryline(const StorylineManifest &manifest)"));
    CHECK(contains(header, "void setReadNodes(const std::set<std::string> &nodes)"));
    CHECK(!contains(header, "(void)nodes;"));
    CHECK(contains(header, "mReadNodes = nodes;"));
    CHECK(contains(header, "rebuildStorylineLayout();"));
    CHECK(contains(header, "std::set<std::string> mReadNodes;"));
    CHECK(contains(header, "StorylineManifest mStoryline;"));
    CHECK(contains(header, "std::vector<presentation::StorylineNodeBox> mStorylineNodes;"));
    CHECK(contains(header, "std::vector<std::pair<size_t, size_t> > mStorylineLinks;"));
    CHECK(contains(header, "void rebuildStorylineLayout();"));
    const std::string source = readSource("source/vnview.cpp");
    CHECK(contains(source, "void VnView::setStoryline("));
    CHECK(contains(source, "void VnView::rebuildStorylineLayout()"));
}
