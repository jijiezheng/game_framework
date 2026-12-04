// test_voice_contract.cpp —— Stage 语音回调注入契约的 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
// 必须位于 test_stage.cpp 之后：复用其匿名 namespace 中的
// MakeStageGraph / MakeChoiceChain / FixedMeasure / PlayRecord / PrepareRestoreStage /
// RestoreFixture（所有 test .cpp 编入同一个 TU）。
#include "test_harness.h"

#include <string>

#include "presentation/stage.h"

namespace {

using presentation::PlayVoiceFn;
using presentation::Stage;
using presentation::StageLayout;

// 语音回调记录：最后一次参数 + 累计调用次数
struct VoiceRecord {
    std::string asset;
    bool interrupt;
    int count;

    VoiceRecord() : interrupt(true), count(0) {}
};

void RecordVoice(const std::string &asset_id, bool interrupt_previous, void *context) {
    VoiceRecord *record = static_cast<VoiceRecord *>(context);
    record->asset = asset_id;
    record->interrupt = interrupt_previous;
    ++record->count;
}

} // namespace

TEST(stage_voice_fires_on_apply_step) {
    Graph graph = MakeStageGraph(
        "{\"audio\":{\"voice\":{\"assetId\":\"voice_A\","
        "\"interruptPrevious\":false}},\"dialogue\":{\"text\":\"a\"}}");
    PlayRecord plays;
    VoiceRecord record;
    // R4：play_voice 位于两个默认 BGM 槽之后，必须显式写出 nullptr, nullptr
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays,
                nullptr, nullptr, RecordVoice, &record);

    CHECK(stage.load(graph));
    CHECK(record.asset == "voice_A");
    CHECK(record.interrupt == false);
    CHECK(record.count == 1);
}

TEST(stage_voice_silent_on_restore) {
    Graph graph = MakeChoiceChain({
        "{\"dialogue\":{\"text\":\"a\"}}",
        "{\"audio\":{\"voice\":{\"assetId\":\"voice_B\"}},\"dialogue\":{\"text\":\"b\"}}",
        "{\"dialogue\":{\"text\":\"c\"}}"
    });
    PlayRecord plays;
    VoiceRecord record;
    Stage stage(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays,
                nullptr, nullptr, RecordVoice, &record);

    CHECK(stage.load(graph));
    const RestoreFixture fixture = PrepareRestoreStage(stage);
    CHECK(fixture.status == Status::Ok);
    CHECK(stage.nodeId() == "S_03");
    // 正常推进到 S_02 时播过一次；回溯本身不得再播
    const int before = record.count;
    CHECK(before == 1);
    CHECK(record.asset == "voice_B");

    CHECK(stage.onAfterRestore(fixture.step));
    CHECK(stage.nodeId() == "S_02");
    CHECK(record.count == before);
}
