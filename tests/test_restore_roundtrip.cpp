// test_restore_roundtrip.cpp —— M6 存档读取 + 恢复静默的端到端 host 验证
//
// 本文件由 test_main.cpp 直接 #include，不加入 CMake 源文件列表。
// 必须位于 test_stage.cpp / test_voice_contract.cpp 之后：
// 复用其匿名 namespace 中的 MakeChoiceChain / FixedMeasure / PlayRecord /
// RecordPlay / BgmRecord / RecordBgm / VoiceRecord / RecordVoice（同一 TU）。
//
// 复现 source/main.cpp 的真实恢复顺序：
//   attach(graph) → LoadSlotSave → StepUntilSuspendOrEnd → onAfterRestore
// 对应真机「标题 → 读档 → 续播」路径，并验证读档不重播语音、SE、BGM。
#include "test_harness.h"

#include <map>
#include <string>

#include "core/machine.h"
#include "core/manager.h"
#include "presentation/stage.h"

namespace {

// 端到端测试用内存存档后端（与 test_manager.cpp 的 MemorySaveBackend 同语义，
// 但该文件是独立 TU，其匿名 namespace helper 在此不可见，故本地再定义一份）。
class RoundtripSaveBackend : public SaveBackend {
  public:
    Status Load(const std::string &key, std::string &out) {
        std::map<std::string, std::string>::const_iterator it = data_.find(key);
        if (it == data_.end()) {
            return Status::NodeNotFound;
        }
        out = it->second;
        return Status::Ok;
    }

    Status Save(const std::string &key, const std::string &data) {
        data_[key] = data;
        return Status::Ok;
    }

    Status Exists(const std::string &key, bool &out) {
        out = data_.find(key) != data_.end();
        return Status::Ok;
    }

  private:
    std::map<std::string, std::string> data_;
};

} // namespace

// 真实存档槽位 → 全新 Stage attach → 读档 → 续播 → 静默恢复。
// 覆盖：节点/文本/BGM 快照一致；SE/语音/BGM 回调全程静默；恢复后仍可推进。
TEST(restore_roundtrip_slot_save_then_attach_replays_silently) {
    Graph graph = MakeChoiceChain({
        "{\"scene\":{\"background\":{\"assetId\":\"bg_A\"}},"
        "\"audio\":{\"bgm\":{\"policy\":\"play\",\"assetId\":\"bgm_A\"},"
        "\"seList\":[{\"assetId\":\"se_1\",\"trigger\":{\"mode\":\"immediate\"}}],"
        "\"voice\":{\"assetId\":\"voice_A\"}},"
        "\"dialogue\":{\"text\":\"a\"}}",
        "{\"scene\":{\"background\":{\"assetId\":\"bg_B\"}},"
        "\"audio\":{\"bgm\":{\"policy\":\"play\",\"assetId\":\"bgm_B\"},"
        "\"voice\":{\"assetId\":\"voice_B\"}},"
        "\"dialogue\":{\"text\":\"b\"}}",
        "{\"dialogue\":{\"text\":\"c\"}}"
    });

    // 阶段一：从头玩到 S_02，写入槽位。load 阶段应触发一次语音 + SE + BGM。
    PlayRecord plays;
    BgmRecord bgm;
    VoiceRecord voice;
    Stage play(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays,
               RecordBgm, &bgm, RecordVoice, &voice);
    CHECK(play.load(graph));
    CHECK(play.nodeId() == "S_01");
    CHECK(voice.count == 1);
    CHECK(voice.asset == "voice_A");
    CHECK(play.handle(StageInput::Advance));
    CHECK(play.nodeId() == "S_02");

    RoundtripSaveBackend backend;
    CHECK(CommitSlotSave(backend, 2, play.session()) == Status::Ok);

    // 阶段二：模拟回标题后读档。全新 Stage 只 attach，绝不能先 load。
    PlayRecord plays2;
    BgmRecord bgm2;
    VoiceRecord voice2;
    Stage restored(StageLayout{100, 14, 5}, FixedMeasure, nullptr, RecordPlay, &plays2,
                   RecordBgm, &bgm2, RecordVoice, &voice2);
    restored.attach(graph);
    CHECK(LoadSlotSave(backend, 2, restored.session()) == Status::Ok);
    CHECK(restored.session().graph == &graph);

    const StepResult step = StepUntilSuspendOrEnd(restored.session());
    CHECK(step.kind == StepResult::Kind::NeedChoice);
    CHECK(step.node_id == "S_02");
    // attach 与核心推进都不碰表现层音频回调。
    CHECK(plays2.ids.empty());
    CHECK(bgm2.events.empty());
    CHECK(voice2.count == 0);

    CHECK(restored.onAfterRestore(step));
    CHECK(restored.nodeId() == "S_02");
    CHECK(restored.content().dialogue.text == "b");
    CHECK(restored.presentation().background_asset_id == "bg_B");
    CHECK(restored.presentation().bgm_active);
    CHECK(restored.presentation().bgm_asset_id == "bgm_B");
    CHECK(restored.error().empty());
    // 静默恢复：SE / 语音 / BGM 回调仍全空——真机「读档不重播上一句台词」。
    CHECK(plays2.ids.empty());
    CHECK(voice2.count == 0);
    CHECK(bgm2.events.empty());

    // 恢复后全显文本 + 推进 10 秒，不得补触发任何 cue。
    restored.revealChars(999);
    restored.advanceTime(10000);
    CHECK(plays2.ids.empty());
    CHECK(voice2.count == 0);

    // 恢复后的会话可继续推进到下一个节点。
    CHECK(restored.handle(StageInput::Advance));
    CHECK(restored.nodeId() == "S_03");
}
