// test_timed_node.cpp —— core 新节点 timed 的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
#include "test_harness.h"

#include <string>
#include <vector>

#include "core/graph.h"
#include "core/machine.h"
#include "core/types.h"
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
