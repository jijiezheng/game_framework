### Task 1: Stage 骨架、加载与视图状态

**Files:**
- Create: `source/presentation/stage.h`
- Create: `tests/test_stage.cpp`
- Modify: `tests/test_main.cpp`（include 区，`#include "test_presentation.cpp"` 之后）

**Interfaces:**
- Consumes: `presentation::parseContent`（`content.h`）、`presentation::TypewriterCueDispatcher::configure/onEnter/advanceTime/onInstantReveal`（`cue.h`）、`LoadGraph`（`core/graph.h`）、`StepUntilSuspendOrEnd`（`core/machine.h`）、`test_harness.h` 的 `TEST` / `CHECK`。
- Produces: “Interface Contract” 中全部类型与访问器；测试内 helper `MakeStageGraph(const std::string &content_json)`、`FixedMeasure`（每字符 10 像素）、`RecordPlay`。

- [ ] **Step 1: 写失败测试并同步接入测试入口**

创建 `tests/test_stage.cpp`（匿名 namespace 内放 helper），并在 `tests/test_main.cpp` 的 `#include "test_presentation.cpp"` 之后追加 `#include "test_stage.cpp"`。测试代码：

```cpp
// 构造只含一个 presentation 节点 + 一个 terminal 节点的图。
// content_obj 必须是合法 JSON 对象文本（如 "{\"dialogue\":{\"text\":\"...\"}}"），
// 作为 S_01.content 内嵌；entry=S_01，fallback_target_id=S_END，
// auto 边 e_1: S_01 -> S_END，S_END kind=terminal / ending_id="END_FIXTURE"。
Graph MakeStageGraph(const std::string &content_obj);

// 固定字宽回调：UTF-8 字符串按字节数 * 10 返回像素宽（测试文本全 ASCII）
int FixedMeasure(const std::string &text, void *) {
    return static_cast<int>(text.size()) * 10;
}
```

写五个用例（断言列全，实现者补最小 JSON）：

- `stage_load_exposes_first_page`：三行各 10 字符的文本，`StageLayout{100, 2, 2}`；断言 `load` 为 true、`kind()==NeedAdvance`、`nodeId()=="S_01"`、`displayLines().size()==3`、`pageCount()==2`、`page()==0`。
- `stage_wrap_uses_callback_and_keeps_newlines`：单行 25 字符 + 一个 `\n` + 短行；断言长行被切成 3 行（每行 ≤ 10 字符）、`\n` 后另起一行。
- `stage_bad_content_is_safe`：`content_obj` 传一个只有未知字段的合法对象 `"{\"unknown\":{\"foo\":1}}"`；断言 `load` 为 true、`content().valid==true`（对象合法但无 dialogue）、`content().dialogue.text.empty()`、`displayLines().empty()`、`pageCount()==1`。坏 JSON 串无法经 `LoadGraph` 进入 `content_raw`，故由 `test_presentation.cpp` 的解析器用例覆盖，不在此重复。
- `stage_empty_text_has_one_page`：`dialogue.text` 为空串；断言 `displayLines().empty()`、`page()==0`、`pageCount()==1`。
- `stage_zero_width_measure_terminates`：测宽回调恒返回 0、文本为 5 字符单行；断言 `load` 返回 true（折行未死循环）、`displayLines().size()==5`。

- [ ] **Step 2: 运行测试确认 RED**

按 Global Constraints 导出 INCLUDE/LIB 后运行 host 命令。预期：编译失败，`stage.h` 不存在、符号未定义。

- [ ] **Step 3: 实现 `source/presentation/stage.h`**

按 Interface Contract 定义全部类型与 inline 方法；实现内容：

- 构造：保存 layout / 四个回调。
- `load`：把 `Session.graph` 指向参数图，`diag=nullptr`、状态清空、挂起态清零；`StepUntilSuspendOrEnd`；Error 时写 error 串（中文风格如“核心返回错误: <StatusName> node=<id>”，需自带 `StatusName`）并返回 false。
- 成功时：`parseContent(content_raw)` → `mContent`；`mCues.configure(mContent.audio.se_list, play, play_context)` → `onEnter()`；按 `kind()==NeedChoice` 选 `choice_body_lines` 或 `body_lines`；折行生成 `mDisplay`；`mPage=0`、`mChoiceIndex=0`、`mFinished=false`。
- 折行：逐 UTF-8 字符取前缀调用 `measure`；宽度 > `text_width` 且当前行非空则断行；`\n` 强制断行；`measure` 返回 0 时按字符逐字成行以终止循环；末尾保留非空行。**不 include `textutil.h`**，UTF-8 边界扫描自带。
- 访问器返回 const 引用/值。

- [ ] **Step 4: 运行测试确认 GREEN**

按 Global Constraints 的 host 命令执行。预期：128 + 5 = 133 个用例、0 失败。

- [ ] **Step 5: 提交**

```bash
git add source/presentation/stage.h tests/test_stage.cpp tests/test_main.cpp
git commit -m "feat: add platform-agnostic Stage with content view state"
```

---

