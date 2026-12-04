// test_line_cursor.cpp —— Stage 行游标接入 host 单测
//
// 本文件由 test_main.cpp 直接 #include，不加入 tests/CMakeLists.txt 的源文件列表。
// 放在 test_stage.cpp 之后以复用其匿名 namespace 的 MakeChoiceChain / FixedMeasure。
#include "test_harness.h"

#include <map>
#include <string>

#include "presentation/stage.h"
#include "presentation/block_lines.h"

TEST(stage_line_cursor_written_on_load) {
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"甲\\n乙\"}}"});
    Stage s(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(s.load(g));
    CHECK(s.lineCount() == 2);
    CHECK(s.lineCursor() == 0);
    std::map<std::string, Value>::const_iterator it =
        s.session().state.context.find("vn.line_node_id");
    CHECK(it != s.session().state.context.end());
    CHECK(it->second.type == Value::Type::String && it->second.str == "S_01");
}
TEST(stage_advance_page_updates_cursor_without_stepping_core) {
    // text_width=30、FixedMeasure 每 ASCII 字符 10px："aaa" 与 "bbb" 各占一段、各一折行
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"aaa\\nbbb\"}}",
                               "{\"dialogue\":{\"text\":\"end\"}}"});
    Stage s(StageLayout{30, 1, 1}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(s.load(g));
    CHECK(s.pageCount() == 2);
    CHECK(s.lineCursor() == 0);
    CHECK(s.handle(StageInput::Advance));
    CHECK(s.nodeId() == "S_01");             // 非末页不提交核心边
    CHECK(s.page() == 1);
    CHECK(s.lineCursor() == 1);
}
TEST(stage_advance_last_page_submits_core_and_resets_cursor) {
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"aaa\\nbbb\"}}",
                               "{\"dialogue\":{\"text\":\"end\"}}"});
    Stage s(StageLayout{30, 1, 1}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(s.load(g));
    CHECK(s.handle(StageInput::Advance));
    CHECK(s.handle(StageInput::Advance));
    CHECK(s.nodeId() == "S_02");
    CHECK(s.lineCursor() == 0);
    std::map<std::string, Value>::const_iterator it =
        s.session().state.context.find("vn.line_node_id");
    CHECK(it->second.str == "S_02");
}
TEST(stage_skip_to_end_sets_last_line) {
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"aaa\\nbbb\\nccc\"}}"});
    Stage s(StageLayout{30, 1, 1}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(s.load(g));
    CHECK(s.handle(StageInput::SkipToEnd));
    CHECK(s.lineCursor() == 2);
    CHECK(s.nodeId() == "S_01");              // SkipToEnd 不推进核心
}
TEST(stage_empty_text_block_choice_unchanged) {
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"\"}}",
                               "{\"dialogue\":{\"text\":\"end\"}}"});
    Stage s(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(s.load(g));
    CHECK(s.lineCount() == 0);
    CHECK(s.lineCursor() == 0);
    CHECK(s.pageCount() == 1);
    CHECK(s.kind() == StepResult::Kind::NeedChoice);
    CHECK(s.handle(StageInput::Advance));
    CHECK(s.nodeId() == "S_02");
}
TEST(stage_line_starts_track_display_folds) {
    // text_width=10、FixedMeasure 每字符 10px："aaa" / "bbb" 各折成 3 个 display 行
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"aaa\\nbbb\"}}"});
    Stage s(StageLayout{10, 1, 1}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(s.load(g));
    CHECK(s.lineStarts().size() == 2);
    CHECK(s.lineStarts()[0] == 0);
    CHECK(s.lineStarts()[1] == 3);
    CHECK(s.displayLines().size() == 6);
}
TEST(stage_cursor_reads_context_and_clamps) {
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"a\\nb\"}}"});
    Stage s(StageLayout{100, 14, 5}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(s.load(g));
    // 直接按真实存档形状写 context，验证读取路径的绑定校验与钳制
    s.session().state.context["vn.line_node_id"] =
        Value(Value::Type::String, false, 0.0, "S_01");
    s.session().state.context["vn.line_cursor"] =
        Value(Value::Type::Number, false, 99.0, "");
    CHECK(s.lineCursor() == 1);
    s.session().state.context["vn.line_node_id"] =
        Value(Value::Type::String, false, 0.0, "S_WRONG");
    CHECK(s.lineCursor() == 0);   // node_id 不匹配视为 0
}
TEST(stage_choice_page_advances_before_submit) {
    Graph g = MakeChoiceChain({"{\"dialogue\":{\"text\":\"aaa\\nbbb\"}}",
                               "{\"dialogue\":{\"text\":\"end\"}}"});
    Stage s(StageLayout{30, 1, 1}, FixedMeasure, nullptr, NoPlay, nullptr);
    CHECK(s.load(g));
    CHECK(s.kind() == StepResult::Kind::NeedChoice);
    CHECK(s.handle(StageInput::Advance));
    CHECK(s.nodeId() == "S_01");      // 非末页先翻页，选项仍在本节点
    CHECK(s.lineCursor() == 1);
}
