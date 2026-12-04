# M2 平台无关表现层 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 把 `vnview.cpp` 里的视图状态、cue 时机与语义输入收进平台无关的 `presentation::Stage`，让 `VnView` 退化为薄适配器，并消除 main 的重复图加载。

**Architecture:** header-only `source/presentation/stage.h` 持有 Session / StepResult / ContentView / cue dispatcher，布局数值与测宽、播放回调由构造注入；`VnView` 只做 Switch 按键 → `StageInput` 映射、平台回调与 SDL 绘制；main 用 `LoadGraphFromPack` 的结果直接喂 Stage。Stage 不含平台头，host 可独立单测。

**Tech Stack:** C++11、`-fno-exceptions -fno-rtti`、SDL2 / libnx（仅平台适配器）、nlohmann/json（已 vendor）、Switch devkitPro make、MSVC host CMake。

**Spec:** `docs/superpowers/specs/2026-12-04-m2-presentation-stage-design.md`

## Global Constraints

- C++11；`-fno-exceptions -fno-rtti`；错误用 `Status` 错误码 + 输出参数，不用异常。
- `source/core/` 不 include 平台头、不解析 `content`，只透传 `content_raw`。
- `source/presentation/` 不得 include `assets.h`、`switch.h`、SDL 或 libnx 头。
- 容器用 `std::map` / `std::set` 保证确定性遍历。
- 不修改 `H:/code/rea/smjre/`；不修改真实游戏包 `F:/ai/game_dev-gamepack/`；不修改 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md`。
- 不新增 `tests/CMakeLists.txt` 的 target；新增单测由 `tests/test_main.cpp` 直接 `#include`。
- `romfs/` 构建结束必须保持只有 `.gitkeep`。
- Switch 构建唯一可靠入口：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make ..."`。
- 剧本或 RomFS 内容变化后必须 `make clean && make`，增量 make 会打包旧数据。
- host 测试需在每个 shell 显式导出环境变量（vcvars 不继承）：

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

基线：128 个用例、0 失败。

## Review Focus

规格暗示但单任务测试最可能漏掉、且会让使用者踩坑的输入与失败模式。每条都已挂到拥有对应代码的任务里。

1. 终态（Ended / Error）下 A 与 B 同时按下必须仍能退出；若先调 `SkipToEnd` 并被消费，`Dismiss` 会被吞掉 → Task 2 `stage_terminal_input_exit`、`stage_error_state_ignores_non_dismiss`。
2. 玩家提交锁定选项必须不改变会话、不报错，且不产生错误画面 → Task 2 `stage_choice_navigation_and_locked_submission_is_noop`。
3. 坏 `content_raw` 或空 `dialogue.text` 不应崩溃或产生零页 → Task 1 `stage_bad_content_is_safe`、`stage_empty_text_has_one_page`。
4. 测宽回调返回 0（不可达的极端字体）或文本含 `\n` 时折行不能死循环、必须保留硬换行 → Task 1 `stage_wrap_uses_callback_and_keeps_newlines`、`stage_zero_width_measure_terminates`。
5. 快进（B 键）不得补播 `play_all` 字中音效，避免音效叠加刺耳 → Task 2 `stage_skip_does_not_replay_cues`。

另有不可 host 单测的生命周期契约（Graph 必须活得比 Stage 久、VnView 不得再读文件）：Task 3 用代码检查与 Switch 构建验证。

## File Structure

- Create `source/presentation/stage.h`：平台无关 Stage，header-only，全部函数 inline。
- Create `tests/test_stage.cpp`：Stage host 单测，由 `test_main.cpp` 直接 include。
- Modify `tests/test_main.cpp`：include 区追加 `#include "test_stage.cpp"`（Task 1 第一步就加，否则 RED 不可观测）。
- Modify `source/vnview.h` / `source/vnview.cpp`：删掉状态与解释逻辑，改为持有 Stage 并读取其 const 视图。
- Modify `source/main.cpp`：删掉重复加载，把已加载的 Graph 直接交给 `VnView::load`。
- Modify `docs/galgame-authoring-guide.md`：补 Section 11“表现层边界（M2）”。

不改 `Makefile`（stage.h 是头文件，SOURCES 无需变动）与 `tests/CMakeLists.txt`。

## Interface Contract（全局锁定，任务间必须一致）

Task 1 产出，Task 2/3 依赖。全部位于 `namespace presentation`，定义于 `source/presentation/stage.h`：

```cpp
enum class StageInput { Advance, SkipToEnd, ChoiceUp, ChoiceDown, Dismiss };
typedef int (*MeasureTextFn)(const std::string &text, void *context); // 返回像素宽度

struct StageLayout {
    int text_width;         // 默认 1140
    int body_lines;         // 默认 14
    int choice_body_lines;  // 默认 5
    StageLayout();
};

class Stage {
public:
    Stage(const StageLayout &layout, MeasureTextFn measure, void *measure_context,
          PlaySeFn play, void *play_context);

    bool load(const Graph &graph);          // Error 时写 error 串并返回 false
    void advanceTime(int delta_ms);
    bool handle(StageInput input);          // 消费返回 true；当前状态忽略则返回 false 且状态不变
    bool finished() const;
    const std::string &error() const;

    StepResult::Kind kind() const;
    const std::string &nodeId() const;
    const std::string &endingId() const;
    const std::vector<std::string> &displayLines() const;
    size_t page() const;
    size_t pageCount() const;   // 至少为 1
    int choiceIndex() const;
    const std::vector<ChoiceView> &choices() const;
    const ContentView &content() const;     // M3 挂载点
};
```

`load` 把 `Session.graph` 指向外部 Graph；调用方必须保证 Graph 活得比 Stage 久。

---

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

### Task 2: Stage 语义输入、cue 时机与终态行为

**Files:**
- Modify: `source/presentation/stage.h`
- Modify: `tests/test_stage.cpp`

**Interfaces:**
- Consumes: Task 1 的全部接口；`SubmitAdvance` / `SubmitPlayerChoice`（`core/machine.h`）；样例包加载 helper 模式（见 `tests/test_sample_pack.cpp` 的 `LoadSampleGraph`）。
- Produces: `Stage::handle(StageInput)` 的完整分派语义，供 Task 3 的 VnView 调用。

`handle` 分派规则（逐条对应现有 `vnview.cpp:193-250`，不得改序）：

1. `finished()` 为 true 时任何输入返回 false。
2. Error / Ended 态：只有 `Dismiss` 置 finished 并返回 true；其余输入返回 false 且状态不变。
3. `SkipToEnd`：`mCues.onInstantReveal(true)`，`page = pageCount()-1`，返回 true；其他态忽略返回 false。
4. `NeedChoice`：`ChoiceUp` / `ChoiceDown` 在非空选项表上循环移动 `mChoiceIndex`；`Advance` 在未到末页时只翻页，末页才提交当前选项（锁定项直接返回 true 但不提交），先调 `mCues.onInstantReveal(false)` 再 `SubmitPlayerChoice`。
5. `NeedAdvance`：`Advance` 在未到末页时只翻页，末页先 `onInstantReveal(false)` 再 `SubmitAdvance`。

- [ ] **Step 1: 写失败测试**

在 `tests/test_stage.cpp` 追加以下用例。每个测试函数内必须让 `Graph` 局部变量活得比 `Stage` 久（声明顺序：图在前、Stage 在后）。`RecordPlay` 记录 `PlaySeFn` 调用。涉及样例包的用例在 `tests/test_stage.cpp` 内自建一个 helper，写法照抄 `tests/test_sample_pack.cpp:17-24`：创建 `FilesystemResourceProvider` + `LoadGamePack("examples/sample_gamepack", ...)` + `LoadGraphFromPack(...)`；不能跨文件引用 `test_sample_pack.cpp` 匿名 namespace 里的 helper。

- `stage_advance_pages_then_steps_core`：Task 1 的三行图、`pageCount()==2`；第一次 `handle(Advance)` 后 `page()==1` 且 `kind()` 不变；第二次后 `kind()==Ended`、`endingId()=="END_FIXTURE"`。
- `stage_skip_to_end_does_not_advance`：`handle(SkipToEnd)` 后 `page()==pageCount()-1`、`kind()` 仍 `NeedAdvance`。
- `stage_terminal_input_exit`：推进到 Ended；先 `handle(SkipToEnd)` 断言返回 false 且 `finished()==false`；再 `handle(Dismiss)` 断言 true 且 `finished()==true`。
- `stage_error_state_ignores_non_dismiss`：直接构造一个 `Graph`（不经 `LoadGraph`），设 `entry_node_id="NO_SUCH_NODE"`、`nodes` 为空；`load` 后 `kind()==Error`、`error()` 非空、返回 false；`handle(ChoiceUp)` / `handle(SkipToEnd)` 返回 false、`finished()==false`；`handle(Dismiss)` 返回 true、`finished()==true`。
- `stage_choice_navigation_and_locked_submission_is_noop`：样例包图推进到 `SMP_CHOICE`；断言 `choices().size()==2`、按 priority 降序首项为 `e_sample_take` 且 `selectable`；`ChoiceDown` 把 `choiceIndex()` 移到锁定项；`handle(Advance)` 后仍 `NeedChoice`、`nodeId()=="SMP_CHOICE"` 且 `error().empty()`；`ChoiceUp` 回首项后 `handle(Advance)` 进入 `SMP_02` 的 `NeedAdvance`。
- `stage_skip_does_not_replay_cues`：构造含 `immediate` + `play_all` 的 `at_char` SE 的图；`load` 后断言 `RecordPlay` 只有 immediate 一条；`handle(SkipToEnd)` 后断言记录数不变。
- `stage_cue_advance_time_fires_after_ms`：构造含 `after_ms=100` 的 SE；`advanceTime(50)` 无新增，`advanceTime(60)` 新增一条。

- [ ] **Step 2: 运行测试确认 RED**

按 Global Constraints 导出环境变量后运行 host 命令。预期：`handle` 未定义，新用例编译/断言失败。

- [ ] **Step 3: 实现 `Stage::handle` 与 `advanceTime`**

按上面的分派规则实现；`advanceTime` 直接转发 `mCues.advanceTime(delta_ms)`。锁定项判断取 `choices()[mChoiceIndex].selectable`。翻页只改 `mPage`，不触发核心推进。

- [ ] **Step 4: 运行测试确认 GREEN**

预期：133 + 7 = 140 个用例、0 失败。

- [ ] **Step 5: 提交**

```bash
git add source/presentation/stage.h tests/test_stage.cpp
git commit -m "feat: route semantic input and cues through Stage"
```

---

### Task 3: VnView 薄适配器、main 接线与文档

**Files:**
- Modify: `source/vnview.h`
- Modify: `source/vnview.cpp`
- Modify: `source/main.cpp`
- Modify: `docs/galgame-authoring-guide.md`

**Interfaces:**
- Consumes: Task 1/2 的 `presentation::Stage` 与 `StageLayout`；`StageInput` 枚举；`LoadGraphFromPack`（`gamepack/game_pack.h`）。
- Produces: `VnView(SDL_Renderer*, TTF_Font*)`、`bool load(const Graph&)`、`void update(const PadState*, float)`、`void render()`、`bool isFinished() const`、`const std::string& lastError() const`（签名与旧版一致，仅 `load` 参数换类型）。

- [ ] **Step 1: 改 `source/vnview.h`**

删除成员 `mGraph` / `mSession` / `mStep` / `mContent` / `mCues` / `mDisplay` / `mPage` / `mPageSize` / `mChoiceIndex` / `mFinished` / `mError` / `mNodeId`，删除私有方法 `applyStep` / `buildDisplay` / `pageCount` / `onLastPage` / `submitChoice`。新增 `presentation::Stage mStage`。`load` 参数改为 `const Graph &`。保留渲染私有方法名与全部绘制常量归属（常量仍在 `vnview.cpp`）。include 保留 SDL 与 `switch.h`；新增 `presentation/stage.h`。

- [ ] **Step 2: 改 `source/vnview.cpp`**

实现三个平台回调并注入 Stage：`MeasureTextFn` 用 `TTF_SizeUTF8`（对齐原 `wrapText` 的测宽方式）；`PlaySeFn` 保留现有 `playSe` 日志实现。`StageLayout` 传 `kTextW=1140` / `kBodyLines=14` / `kChoiceBodyLines=5`。

`load(const Graph&)` 调 `mStage.load(graph)`，错误时把 `mStage.error()` 作为 `lastError()` 返回 false。`update` 先 `mStage.advanceTime(static_cast<int>(dt*1000))`，再按 Review Focus 1 的顺序把 Switch 按键映射为 `handle` 调用（终态先判 `HidNpadButton_A` → `Dismiss`；非终态 B → `SkipToEnd` 并 return；NeedChoice 上下 → `ChoiceUp` / `ChoiceDown`，A → `Advance`；NeedAdvance A → `Advance`）。`isFinished()` / `lastError()` 转发 Stage。

`render()` 及五个渲染私有方法的数据源全部改为读 Stage 的 const 视图：`kind()` / `nodeId()` / `endingId()` / `displayLines()` / `page()` / `pageCount()` / `choices()` / `choiceIndex()` / `content()`；绘制坐标、颜色、HUD 文案、选项面板与结局/错误画面保持不变。删除 `ReadFile`、`StatusName` 与对 `assets.h` / `textutil.h` 的 include。

- [ ] **Step 3: 改 `source/main.cpp`**

删除 `script_path` 与 `view.load(script_path)` 的重复文件读取/解析；改为 `LoadGraphFromPack` 成功后 `view.load(graph)`（graph 是 main 的局部对象，生命周期覆盖 view）。错误画面分支保留（`err` 优先，其次 `view.lastError()`）。

- [ ] **Step 4: host 全量验证与静态检查**

按 Global Constraints 导出环境变量后运行 host 命令。预期：140 个用例、0 失败。另执行：

```bash
grep -rn '#include.*SDL\|#include.*switch.h\|#include.*libnx\|#include.*assets.h' source/presentation/ || echo CLEAN
grep -n 'ReadFile\|LoadGraph\|script_path' source/vnview.cpp source/main.cpp || echo CLEAN
```

预期两处都输出 CLEAN（`main.cpp` 仍有 `LoadGraphFromPack`，第二条命令若匹配到它属预期，需在报告中说明）。

- [ ] **Step 5: Switch 默认构建与样例包构建**

```bash
"F:/devkitPro/usr/bin/bash.exe" -lc 'cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=${PIPESTATUS[0]}'
"F:/devkitPro/usr/bin/bash.exe" -lc 'cd /f/ai/game_dev && make clean >/dev/null && make ROMFS=examples/sample_gamepack 2>&1 | tail -3; echo EXIT=${PIPESTATUS[0]}'
"F:/devkitPro/usr/bin/bash.exe" -lc 'cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=${PIPESTATUS[0]}'
```

预期三次 EXIT=0；最后 `git status --short romfs` 为空。三条命令顺序不可换：样例构建后必须恢复默认构建。

- [ ] **Step 6: 更新文档**

在 `docs/galgame-authoring-guide.md` 末尾新增 `## 11. 表现层边界（M2）`：说明 Stage 平台无关、只解释 content 与状态；VnView 只做按键映射 / 回调 / 绘制；presentation 目录零平台头；SE 仍是日志、scene / audio 渲染属 M3；新增 `tests/test_stage.cpp` 的跑法（host 命令按 Global Constraints）。不改 §10。

- [ ] **Step 7: 提交**

```bash
git add source/vnview.h source/vnview.cpp source/main.cpp docs/galgame-authoring-guide.md
git commit -m "refactor: reduce VnView to a thin Stage adapter"
```
