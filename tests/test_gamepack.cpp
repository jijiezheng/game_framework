// test_gamepack.cpp —— Task 3 fixture 游戏包与 GamePack 加载器测试
#include "test_harness.h"
#include "core/graph.h"
#include "core/machine.h"
#include "gamepack/game_pack.h"
#include "platform/filesystem_provider.h"

#include <string>

TEST(gamepack_loads_fixture) {
    FilesystemResourceProvider provider;
    GamePack pack;
    std::string error;
    CHECK(LoadGamePack("tests/fixture_game", provider, pack, error));
    CHECK(pack.root == "tests/fixture_game");
    CHECK(pack.manifest.title == "fixture");
}

TEST(gamepack_graph_preserves_content_raw) {
    FilesystemResourceProvider provider;
    GamePack pack;
    std::string error;
    CHECK(LoadGamePack("tests/fixture_game", provider, pack, error));
    Graph graph;
    CHECK(LoadGraphFromPack(pack, provider, graph, error));

    Session session;
    session.graph = &graph;
    const StepResult step = StepUntilSuspendOrEnd(session);
    CHECK(step.kind == StepResult::Kind::NeedAdvance);
    CHECK(step.node_id == "FIX_01");
    CHECK(step.content_raw.find("speaker") != std::string::npos);
    CHECK(step.content_raw.find("第一行") != std::string::npos);
}

TEST(gamepack_missing_script_reports_error) {
    FilesystemResourceProvider provider;
    GamePack pack;
    std::string error;
    CHECK(LoadGamePack("tests/fixture_game_bad", provider, pack, error));
    Graph graph;
    CHECK(!LoadGraphFromPack(pack, provider, graph, error));
    CHECK(!error.empty());
}

TEST(gamepack_missing_manifest_error_includes_resolved_path) {
    FilesystemResourceProvider provider;
    GamePack pack;
    std::string error;
    const std::string root = "tests/no_such_pack_for_manifest_error";
    CHECK(!LoadGamePack(root, provider, pack, error));
    CHECK(error.find("cannot read manifest.json") != std::string::npos);
    CHECK(error.find(root + "/manifest.json") != std::string::npos);
}

TEST(gamepack_advances_to_ending) {
    FilesystemResourceProvider provider;
    GamePack pack;
    std::string error;
    CHECK(LoadGamePack("tests/fixture_game", provider, pack, error));
    Graph graph;
    CHECK(LoadGraphFromPack(pack, provider, graph, error));

    Session session;
    session.graph = &graph;
    CHECK(StepUntilSuspendOrEnd(session).kind == StepResult::Kind::NeedAdvance);
    const StepResult step = SubmitAdvance(session);
    CHECK(step.kind == StepResult::Kind::Ended);
    CHECK(step.ending_id == "END_FIXTURE");
}
