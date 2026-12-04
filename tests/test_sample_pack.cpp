// test_sample_pack.cpp —— Task 1/2 样例包骨架、资源与端到端流程测试
// 本文件由 test_main.cpp 直接包含，不加入 CMake 源文件列表
#include "test_harness.h"
#include "gamepack/game_pack.h"
#include "manifest/manifest.h"
#include "platform/filesystem_provider.h"
#include "core/graph.h"
#include "core/machine.h"
#include "core/validator.h"
#include "presentation/content.h"

#include <string>
#include <vector>

namespace {

using presentation::ContentView;
using presentation::SeTriggerMode;
using presentation::parseContent;

// 加载样例包及其入口剧本图；失败时 error 写入原因
bool LoadSampleGraph(GamePack &pack, Graph &graph, std::string &error) {
    FilesystemResourceProvider provider;
    if (!LoadGamePack("examples/sample_gamepack", provider, pack, error)) {
        return false;
    }
    return LoadGraphFromPack(pack, provider, graph, error);
}

// 用样例图创建全新会话
Session MakeSampleSession(const Graph &graph) {
    Session session;
    session.graph = &graph;
    session.suspend_kind = SuspendKind::None;
    return session;
}

// 按 edge_id 查找选项视图；不存在返回空指针
const ChoiceView *FindChoiceView(const std::vector<ChoiceView> &choices,
                                 const std::string &edge_id) {
    for (size_t i = 0; i < choices.size(); ++i) {
        if (choices[i].edge_id == edge_id) {
            return &choices[i];
        }
    }
    return nullptr;
}

} // namespace

TEST(sample_pack_manifest_loads) {
    FilesystemResourceProvider provider;
    GamePack pack;
    std::string error;
    CHECK(LoadGamePack("examples/sample_gamepack", provider, pack, error));
    CHECK(pack.manifest.format_version == 1);
    CHECK(pack.manifest.title == "sample");
    CHECK(pack.manifest.entry == "script/story.graph.json");
    CHECK(pack.manifest.font == "font/sample_zh.ttf");
}

TEST(sample_pack_assets_resolve_and_exist) {
    FilesystemResourceProvider provider;
    GamePack pack;
    std::string error;
    CHECK(LoadGamePack("examples/sample_gamepack", provider, pack, error));
    const char *ids[] = {"bg_sample", "bgm_sample", "se_click"};
    for (int i = 0; i < 3; ++i) {
        std::string path;
        CHECK(ResolveAsset(pack.manifest, ids[i], path));
        std::string bytes;
        CHECK(provider.read(JoinPath(pack.root, path), bytes));
        CHECK(!bytes.empty());
    }
    std::string font_bytes;
    CHECK(provider.read(JoinPath(pack.root, pack.manifest.font), font_bytes));
    CHECK(font_bytes.size() > 1024);
}

TEST(sample_pack_graph_validates_clean) {
    GamePack pack;
    Graph graph;
    std::string error;
    const bool loaded = LoadSampleGraph(pack, graph, error);
    CHECK(loaded);
    if (!loaded) {
        return;
    }
    const ValidationReport report = ValidateGraph(graph);
    CHECK(!report.HasError());
    CHECK(report.issues.empty());
}

TEST(sample_pack_flow_covers_choice_guard_and_ending) {
    GamePack pack;
    Graph graph;
    std::string error;
    const bool loaded = LoadSampleGraph(pack, graph, error);
    CHECK(loaded);
    if (!loaded) {
        return;
    }
    Session session = MakeSampleSession(graph);

    // 入口节点：挂起等推进，content 六模块齐全
    StepResult step = StepUntilSuspendOrEnd(session);
    CHECK(step.kind == StepResult::Kind::NeedAdvance);
    CHECK(step.node_id == "SMP_01");
    const ContentView view = parseContent(step.content_raw);
    CHECK(view.valid);
    // content 原样透传：原始串中必须保留 v3.1 字段名
    CHECK(step.content_raw.find("seList") != std::string::npos);
    CHECK(step.content_raw.find("dialogue") != std::string::npos);
    CHECK(view.dialogue.text == "SAMPLE line one");
    CHECK(view.scene.background.asset_id == "bg_sample");
    CHECK(view.audio.bgm.asset_id == "bgm_sample");
    CHECK(view.audio.se_list.size() == 1);
    if (view.audio.se_list.size() == 1) {
        CHECK(view.audio.se_list[0].asset_id == "se_click");
        CHECK(view.audio.se_list[0].mode == SeTriggerMode::AtChar);
        CHECK(view.audio.se_list[0].char_index == 3);
    }
    CHECK(view.media.title_card.present);
    CHECK(view.interaction.choice_style == "list");
    CHECK(view.system_flags.save_enabled);

    // 推进到选项节点：两项可见，仅 take 可选，lock 给出锁定提示
    step = SubmitAdvance(session);
    CHECK(step.kind == StepResult::Kind::NeedChoice);
    CHECK(step.node_id == "SMP_CHOICE");
    CHECK(step.choices.size() == 2);
    if (step.choices.size() == 2) {
        CHECK(step.choices[0].edge_id == "e_sample_take");
        CHECK(step.choices[0].selectable);
        CHECK(step.choices[1].edge_id == "e_sample_lock");
        CHECK(!step.choices[1].selectable);
        CHECK(step.choices[1].locked_hint == "LOCKED");
    }

    // 提交被锁选项：报错且不清挂起态，再次 step 仍在 NeedChoice
    step = SubmitPlayerChoice(session, "e_sample_lock");
    CHECK(step.kind == StepResult::Kind::Error);
    step = StepUntilSuspendOrEnd(session);
    CHECK(step.kind == StepResult::Kind::NeedChoice);

    // 提交可选项：effect 落进状态，经 router 自动分流到 SMP_02
    step = SubmitPlayerChoice(session, "e_sample_take");
    CHECK(step.kind == StepResult::Kind::NeedAdvance);
    CHECK(step.node_id == "SMP_02");
    CHECK(session.state.flags["took_path"] == true);
    CHECK(session.state.collections["items"].count("sample_item") == 1);

    // 推进到终局：显式 ending_id
    step = SubmitAdvance(session);
    CHECK(step.kind == StepResult::Kind::Ended);
    CHECK(step.ending_id == "END_SAMPLE");
}

TEST(sample_pack_hidden_choice_not_presented) {
    GamePack pack;
    Graph graph;
    std::string error;
    const bool loaded = LoadSampleGraph(pack, graph, error);
    CHECK(loaded);
    if (!loaded) {
        return;
    }
    Session session = MakeSampleSession(graph);

    StepResult step = StepUntilSuspendOrEnd(session);
    CHECK(step.kind == StepResult::Kind::NeedAdvance);
    CHECK(step.node_id == "SMP_01");
    step = SubmitAdvance(session);
    CHECK(step.kind == StepResult::Kind::NeedChoice);
    CHECK(step.node_id == "SMP_CHOICE");
    CHECK(step.choices.size() == 2);
    CHECK(FindChoiceView(step.choices, "e_sample_hidden") == nullptr);
}
