// test_timed_node.cpp —— core 新节点 timed 的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
#include "test_harness.h"

#include <string>
#include <vector>

#include "core/graph.h"
#include "core/machine.h"
#include "core/manager.h"
#include "core/types.h"
#include "presentation/stage.h"
#include <json.hpp>

namespace {

// 构造首节点指定 kind + terminal 的图：首节点单条 auto 边到 S_END；
// add_selectable 为真时额外加一条 choice 边（guard 缺省即可选），
// 用于验证 timed 节点有 selectable 时降级为 NeedChoice。
Graph MakeChain(const std::string &first_kind, bool add_selectable) {
    nlohmann::json doc;
    doc["version"] = "3.1";
    doc["entry_node_id"] = "S_TIMED";
    doc["global_fallback_target_id"] = "S_END";

    nlohmann::json first = nlohmann::json::object();
    first["id"] = "S_TIMED";
    first["kind"] = first_kind;
    first["content"] = nlohmann::json::object({{"dialogue", {{"text", "timed"}}}});
    first["fallback_target_id"] = "S_END";

    nlohmann::json terminal = nlohmann::json::object();
    terminal["id"] = "S_END";
    terminal["kind"] = "terminal";
    terminal["ending_id"] = "END_TIMED";
    doc["nodes"] = nlohmann::json::array({first, terminal});

    nlohmann::json edge = nlohmann::json::object();
    edge["id"] = "e_auto";
    edge["source_id"] = "S_TIMED";
    edge["target_id"] = "S_END";
    edge["mode"] = "auto";
    nlohmann::json edges = nlohmann::json::array({edge});
    if (add_selectable) {
        nlohmann::json choice = nlohmann::json::object();
        choice["id"] = "e_choice";
        choice["source_id"] = "S_TIMED";
        choice["target_id"] = "S_END";
        choice["mode"] = "choice";
        choice["label"] = "1";
        edges.push_back(choice);
    }
    doc["edges"] = edges;

    Graph graph;
    const Status status = LoadGraph(doc.dump(), graph);
    CHECK(status == Status::Ok);
    if (status != Status::Ok) {
        return graph;
    }
    return graph;
}

Graph MakeTimedChain(bool add_selectable = false) {
    return MakeChain("timed", add_selectable);
}

// 两节点 timed 链：S_TIMED --auto--> S_TIMED2 --auto--> S_END。
// 两节点各自携带 content，供 Stage 级自动推进 / 恢复抑制用例使用。
Graph MakeTimedStageChain(const std::string &first_content,
                          const std::string &second_content) {
    nlohmann::json doc;
    doc["version"] = "3.1";
    doc["entry_node_id"] = "S_TIMED";
    doc["global_fallback_target_id"] = "S_END";

    nlohmann::json first = nlohmann::json::object();
    first["id"] = "S_TIMED";
    first["kind"] = "timed";
    first["content"] = nlohmann::json::parse(first_content);
    first["fallback_target_id"] = "S_TIMED2";

    nlohmann::json second = nlohmann::json::object();
    second["id"] = "S_TIMED2";
    second["kind"] = "timed";
    second["content"] = nlohmann::json::parse(second_content);
    second["fallback_target_id"] = "S_END";

    nlohmann::json terminal = nlohmann::json::object();
    terminal["id"] = "S_END";
    terminal["kind"] = "terminal";
    terminal["ending_id"] = "END_TIMED";

    doc["nodes"] = nlohmann::json::array({first, second, terminal});
    nlohmann::json e1 = nlohmann::json::object();
    e1["id"] = "e_1";
    e1["source_id"] = "S_TIMED";
    e1["target_id"] = "S_TIMED2";
    e1["mode"] = "auto";
    nlohmann::json e2 = nlohmann::json::object();
    e2["id"] = "e_2";
    e2["source_id"] = "S_TIMED2";
    e2["target_id"] = "S_END";
    e2["mode"] = "auto";
    doc["edges"] = nlohmann::json::array({e1, e2});

    Graph graph;
    CHECK(LoadGraph(doc.dump(), graph) == Status::Ok);
    return graph;
}

struct StopRecord {
    int count = 0;
};

void RecordStopSe(void *context) {
    ++static_cast<StopRecord *>(context)->count;
}

} // namespace

TEST(timed_node_suspends_as_need_advance_with_kind) {
    Graph graph = MakeTimedChain();
    Session session;
    session.graph = &graph;
    const StepResult step = StepUntilSuspendOrEnd(session);

    CHECK(step.kind == StepResult::Kind::NeedAdvance);
    CHECK(step.node_id == "S_TIMED");
    CHECK(step.node_kind == "timed");
}

TEST(timed_resume_suspended_keeps_kind) {
    Graph graph = MakeTimedChain();
    Session session;
    session.graph = &graph;
    const StepResult first = StepUntilSuspendOrEnd(session);
    CHECK(first.kind == StepResult::Kind::NeedAdvance);

    // 已挂起会话再推进一次走 ResumeSuspended；timed 必须与 presentation 一样被接受。
    const StepResult resumed = StepUntilSuspendOrEnd(session);
    CHECK(resumed.kind == StepResult::Kind::NeedAdvance);
    CHECK(resumed.node_kind == "timed");
    CHECK(resumed.status == Status::Ok);
}

TEST(timed_node_not_silently_skipped) {
    Graph graph = MakeTimedChain();
    Session session;
    session.graph = &graph;
    const StepResult step = StepUntilSuspendOrEnd(session);

    // 静默节点会跨步到 terminal；timed 必须停在原节点并挂起。
    CHECK(session.silent_steps == 0);
    CHECK(session.suspend_kind == SuspendKind::NeedAdvance);
    CHECK(step.node_id == "S_TIMED");
    CHECK(step.kind == StepResult::Kind::NeedAdvance);
}

TEST(timed_node_with_selectable_returns_need_choice) {
    Graph graph = MakeTimedChain(true);
    Session session;
    session.graph = &graph;
    const StepResult step = StepUntilSuspendOrEnd(session);

    CHECK(step.kind == StepResult::Kind::NeedChoice);
    CHECK(step.node_kind == "timed");
    CHECK(step.choices.size() == 1);
    if (step.choices.size() == 1) {
        CHECK(step.choices[0].selectable);
    }
}

TEST(node_kind_only_set_on_suspend) {
    // MakeSuspend 填 node.kind；默认结果与结算结果必须保持空，兼容旧调用。
    CHECK(StepResult().node_kind.empty());

    Graph graph = MakeChain("presentation", false);
    Session session;
    session.graph = &graph;
    const StepResult suspended = StepUntilSuspendOrEnd(session);
    CHECK(suspended.kind == StepResult::Kind::NeedAdvance);
    CHECK(suspended.node_kind == "presentation");

    const StepResult ended = SubmitAdvance(session);
    CHECK(ended.kind == StepResult::Kind::Ended);
    CHECK(ended.node_kind.empty());
}

TEST(stage_auto_delay_returns_value_for_timed) {
    Graph graph = MakeTimedStageChain(
        "{\"dialogue\":{\"text\":\"a\",\"pacing\":{\"autoDelayMs\":500}}}",
        "{\"dialogue\":{\"text\":\"end\"}}");
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(stage.load(graph));
    CHECK(stage.nodeId() == "S_TIMED");
    CHECK(stage.kind() == StepResult::Kind::NeedAdvance);
    CHECK(stage.autoAdvanceDelayMs() == 500);
    CHECK(!stage.timedAutoDelayInvalid());
}

TEST(stage_auto_delay_returns_minus_one_for_presentation) {
    Graph graph = MakeStageGraph(
        "{\"dialogue\":{\"text\":\"a\",\"pacing\":{\"autoDelayMs\":500}}}");
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(stage.load(graph));
    CHECK(stage.nodeId() == "S_01");
    CHECK(stage.autoAdvanceDelayMs() == -1);
    CHECK(!stage.timedAutoDelayInvalid());
}

TEST(stage_auto_delay_non_positive_returns_minus_one) {
    Graph zero = MakeTimedStageChain(
        "{\"dialogue\":{\"text\":\"a\",\"pacing\":{\"autoDelayMs\":0}}}",
        "{\"dialogue\":{\"text\":\"end\"}}");
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(stage.load(zero));
    CHECK(stage.autoAdvanceDelayMs() == -1);
    CHECK(stage.timedAutoDelayInvalid());

    Graph missing = MakeTimedStageChain(
        "{\"dialogue\":{\"text\":\"a\"}}",
        "{\"dialogue\":{\"text\":\"end\"}}");
    Stage stage_missing(StageLayout{100, 14, 5}, FixedMeasure, nullptr,
                        NoPlay, nullptr);
    CHECK(stage_missing.load(missing));
    CHECK(stage_missing.autoAdvanceDelayMs() == -1);
    CHECK(stage_missing.timedAutoDelayInvalid());
}

TEST(stage_restore_suppresses_timed_auto) {
    Graph graph = MakeTimedStageChain(
        "{\"dialogue\":{\"text\":\"a\\nb\",\"pacing\":{\"autoDelayMs\":500}}}",
        "{\"dialogue\":{\"text\":\"end\",\"pacing\":{\"autoDelayMs\":700}}}");
    RoundtripSaveBackend backend;
    Stage play(StageLayout{100, 1, 1}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(play.load(graph));
    CHECK(play.autoAdvanceDelayMs() == 500);
    CHECK(CommitSlotSave(backend, 4, play.session()) == Status::Ok);

    Stage restored(StageLayout{100, 1, 1}, FixedMeasure, nullptr, NoPlay, nullptr);
    restored.attach(graph);
    CHECK(LoadSlotSave(backend, 4, restored.session()) == Status::Ok);
    const StepResult step = StepUntilSuspendOrEnd(restored.session());
    CHECK(step.kind == StepResult::Kind::NeedAdvance);
    CHECK(step.node_kind == "timed");
    CHECK(restored.onAfterRestore(step));
    CHECK(restored.timedRestoreSuppressed());
    CHECK(restored.autoAdvanceDelayMs() == -1);
    CHECK(!restored.timedAutoDelayInvalid()); // 恢复抑制不是非法 delay
}

TEST(stage_restore_suppression_released_after_advance) {
    Graph graph = MakeTimedStageChain(
        "{\"dialogue\":{\"text\":\"a\\nb\",\"pacing\":{\"autoDelayMs\":500}}}",
        "{\"dialogue\":{\"text\":\"end\",\"pacing\":{\"autoDelayMs\":700}}}");
    RoundtripSaveBackend backend;
    Stage play(StageLayout{100, 1, 1}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(play.load(graph));
    CHECK(CommitSlotSave(backend, 5, play.session()) == Status::Ok);

    Stage restored(StageLayout{100, 1, 1}, FixedMeasure, nullptr, NoPlay, nullptr);
    restored.attach(graph);
    CHECK(LoadSlotSave(backend, 5, restored.session()) == Status::Ok);
    const StepResult step = StepUntilSuspendOrEnd(restored.session());
    CHECK(restored.onAfterRestore(step));
    CHECK(restored.timedRestoreSuppressed());

    // 非末页只翻页，不解除抑制
    CHECK(restored.handle(StageInput::Advance));
    CHECK(restored.nodeId() == "S_TIMED");
    CHECK(restored.timedRestoreSuppressed());
    CHECK(restored.autoAdvanceDelayMs() == -1);

    // 末页再推进核心到下一节点：applyStep 清除抑制，新的 timed 节点恢复自动推进
    CHECK(restored.handle(StageInput::Advance));
    CHECK(restored.nodeId() == "S_TIMED2");
    CHECK(!restored.timedRestoreSuppressed());
    CHECK(restored.autoAdvanceDelayMs() == 700);
}

TEST(stage_stop_se_on_enter_calls_once) {
    Graph graph = MakeStageGraph(
        "{\"scene\":{\"stopSeOnEnter\":true},\"dialogue\":{\"text\":\"a\"}}");
    StopRecord stops;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr,
                nullptr, nullptr, nullptr, nullptr, RecordStopSe, &stops);
    CHECK(stage.load(graph));
    CHECK(stops.count == 1);
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stops.count == 1); // 下一节点未声明 stopSeOnEnter
}

TEST(stage_stop_se_not_called_on_restore) {
    Graph graph = MakeStageGraph(
        "{\"scene\":{\"stopSeOnEnter\":true},\"dialogue\":{\"text\":\"a\"}}");
    RoundtripSaveBackend backend;
    Stage play(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(play.load(graph));
    CHECK(CommitSlotSave(backend, 6, play.session()) == Status::Ok);

    StopRecord stops;
    Stage restored(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr,
                   nullptr, nullptr, nullptr, nullptr, RecordStopSe, &stops);
    restored.attach(graph);
    CHECK(LoadSlotSave(backend, 6, restored.session()) == Status::Ok);
    const StepResult step = StepUntilSuspendOrEnd(restored.session());
    CHECK(step.kind == StepResult::Kind::NeedAdvance);
    CHECK(restored.onAfterRestore(step));
    CHECK(stops.count == 0);
}

TEST(timed_rewind_keeps_suppression) {
    Graph graph = MakeTimedStageChain(
        "{\"scene\":{\"stopSeOnEnter\":true},\"dialogue\":{\"text\":\"a\\nb\","
        "\"pacing\":{\"autoDelayMs\":500}}}",
        "{\"dialogue\":{\"text\":\"end\",\"pacing\":{\"autoDelayMs\":700}}}");
    RewindStore store;
    StopRecord stops;
    Stage stage(StageLayout{100, 1, 1}, FixedMeasure, nullptr, NoPlay, nullptr,
                nullptr, nullptr, nullptr, nullptr, RecordStopSe, &stops);
    CHECK(stage.load(graph));
    CHECK(stage.autoAdvanceDelayMs() == 500);
    CHECK(stops.count == 1);
    CHECK(RecordCheckpoint(store, stage.session().state.history.size(),
                           stage.session().state) == Status::Ok);

    // 读完首节点两页并进入下一节点，再回溯到首节点快照。
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_TIMED2");
    StepResult step;
    CHECK(RewindToStep(stage.session(), store, 0, step) == Status::Ok);
    CHECK(step.kind == StepResult::Kind::NeedAdvance);
    CHECK(step.node_id == "S_TIMED");
    CHECK(step.node_kind == "timed");

    // Rewind 走的是快照恢复路径：与读档一样必须静默并抑制自动推进。
    CHECK(stage.onAfterRestore(step));
    CHECK(stage.timedRestoreSuppressed());
    CHECK(stage.autoAdvanceDelayMs() == -1);
    CHECK(stops.count == 1);

    // 页内翻页仍抑制；推进到下一节点后恢复正常自动推进。
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.autoAdvanceDelayMs() == -1);
    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_TIMED2");
    CHECK(!stage.timedRestoreSuppressed());
    CHECK(stage.autoAdvanceDelayMs() == 700);
}

TEST(stop_se_called_once_across_pages) {
    Graph graph = MakeTimedStageChain(
        "{\"scene\":{\"stopSeOnEnter\":true},\"dialogue\":{\"text\":\"a\\nb\"}}",
        "{\"scene\":{\"stopSeOnEnter\":true},\"dialogue\":{\"text\":\"c\\nd\"}}");
    StopRecord stops;
    Stage stage(StageLayout{100, 1, 1}, FixedMeasure, nullptr, NoPlay, nullptr,
                nullptr, nullptr, nullptr, nullptr, RecordStopSe, &stops);
    CHECK(stage.load(graph));
    CHECK(stops.count == 1); // 首节点进入时调一次
    CHECK(stage.pageCount() == 2);

    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.page() == 1);
    CHECK(stops.count == 1); // 翻页不重复调用

    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.nodeId() == "S_TIMED2");
    CHECK(stops.count == 2); // 下一节点声明了 stopSeOnEnter，进入时再调一次
    CHECK(stage.pageCount() == 2);

    CHECK(stage.handle(StageInput::Advance));
    CHECK(stage.page() == 1);
    CHECK(stops.count == 2); // 第二节点翻页同样不重复调用
}
