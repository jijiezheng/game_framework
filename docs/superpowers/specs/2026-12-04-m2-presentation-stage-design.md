# M2 平台无关表现层（完整设计）

## 意图与为什么

通用平台路线图 M2 的目标是把“剧本内容怎么解释成画面状态”与“怎么画、怎么读输入、怎么出声”拆开。拆开后，换平台（Switch → 桌面 → Web）只需换薄适配器，解释逻辑在 host 上可独立单测，M3 接 scene / audio / media 也有稳定挂载点。

当前状态经勘察确认：

- `source/presentation/content.h`（v3.1 六模块解析）与 `cue.h`（immediate / after_ms / at_char + 快显策略）已经**零平台头**，7 个 host 单测在跑——M2 不是从零开始，而是收尾拆分。
- `source/vnview.cpp` 仍混着五类职责：读文件 + `LoadGraph`、`StepResult` → 分页 / 选项的视图状态、cue 触发时机、Switch 按键语义、SDL 绘制。
- `textutil.h` 的 `wrapText` 需要 `TTF_Font`，所以平台无关分页必须把“测文本宽度”做成注入回调。
- `main.cpp` 已经用 `LoadGraphFromPack` 加载并校验过图，`VnView::load(path)` 又读一遍文件、再 `LoadGraph` 一次——这是 M1 遗留的重复加载。
- `Makefile` 的 `SOURCES` 不含 `source/presentation`；presentation 现有模块都是 header-only。

## 目标

- 新增平台无关的 `presentation::Stage`，承载：核心推进后的视图状态（分页、选项、结局、错误）、cue 调度、语义输入处理。
- `presentation/` 源码保持零平台头（SDL / libnx / switch.h / assets.h 一个都没有）。
- `VnView` 退化为薄适配器：只做按键映射、平台回调注入、SDL 绘制；类名与 main 主循环结构不变。
- 清掉重复加载：Stage 直接吃 `main` 已加载的 `Graph`，`VnView` 不再读剧本文件。
- 可见行为不变：分页规则、快进策略、HUD 文案、颜色布局、错误画面都保持现状。
- host 新增 Stage 单测；既有单测（当前 128 个）继续全绿；Switch 默认构建与样例包构建都通过。

## 非目标

- 不改 core：不碰 `StepResult` / `Session` / 三个推进入口，core 仍只透传 `content_raw`。
- 不改 v3.1 契约、不碰迁移器 `H:/code/rea/smjre/`、不碰真实游戏包 `F:/ai/game_dev-gamepack/`。
- 不实现 scene / audio / media 的真实渲染与播放——那是 M3；本阶段 SE 仍是日志回调。
- 不改 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md`。
- 不新增 `tests/CMakeLists.txt` 的 target；新增单测沿用 `test_main.cpp` 直接 `#include` 的约定。

## 反目标（做出来就算失败）

- Stage 里出现任何平台头或平台类型 → 换平台仍要重写解释逻辑，M2 白做。
- core 开始感知 Stage 或 content 语义 → 破坏既有契约边界。
- 借 M2 顺手把 scene / audio 渲染做掉 → 行为变化不可控，且属于 M3。

## 约束

- C++11；`-fno-exceptions -fno-rtti`；错误用 `Status` 错误码 + 输出参数，不用异常。
- `source/core/` 不 include 平台头、不解析 content，只透传 `content_raw`。
- `source/presentation/` 不得 include `assets.h`、`switch.h`、SDL 或 libnx 头。
- 容器用 `std::map` / `std::set` 保证确定性遍历。

## 方案取舍

1. **平台无关 Stage + 回调注入（选用）**：把 `StepResult → 可显示状态 + 语义输入` 收进 `presentation::Stage`，文本测宽与音效播放通过函数指针注入；`VnView` 只剩按键映射与 SDL 绘制。代价：要拆 VnView 内部状态，改动是多文件里最大的；收益：M3 / M5 都有一条干净且可单测的边界，一次做完比返工便宜。
2. 只搬文件不立接口：逻辑整体挪进 `presentation/`，用临时回调拿平台能力。省事，但接口是过渡品，M3 / M5 必然返工。
3. 只验收现状：加 grep 断言 presentation 无平台头，VnView 不动。名义完成，M3 没有挂载点。

**内部取舍：Stage 做成 header-only（`stage.h` 全 inline），不新增 `.cpp`。** 这是我（实施前）的调用，理由：与 presentation 现有 header-only 风格一致；不改 `Makefile` 的 `SOURCES` 与 `tests/CMakeLists.txt` 源文件列表；host 测试按既有约定 `#include` 即可。代价是所有逻辑在头文件中，单文件会到约 200–300 行；如果实施中发现膨胀失控，可升级为 `.cpp` 并同步改两处构建配置，但要在计划里显式说明。

## 架构

### 数据流

```
main ──LoadGraphFromPack──> Graph（main 持有）
  │                           │ 裸指针（生命周期由 main 保证）
  VnView ──load(graph)──> Stage ──> Session / StepResult
     │                        ├── parseContent(content_raw) → ContentView
     │                        ├── TypewriterCueDispatcher（PlaySeFn 注入）
     │                        ├── UTF-8 折行（MeasureTextFn 注入）
     │                        └── 语义输入 handle(StageInput)
     ├── Switch 按键 → StageInput
     ├── TTF_SizeUTF8 → MeasureTextFn
     └── 读取 Stage 的 const 视图 → SDL 绘制
```

### Stage 契约（草图，最终命名留给实施者）

平台无关，namespace `presentation`，全部 inline：

- `bool load(const Graph &graph)`：把 `Session.graph` 指向外部图，初始化 Session，推进第一步；`Error` 时写错误串并返回 false。
- `void advanceTime(int delta_ms)`：转发给 cue dispatcher。
- `bool handle(StageInput input)`：按当前 `StepResult::Kind` 分派语义输入，返回是否被消费。
- `bool finished() const` / `const std::string &error() const`。
- const 视图访问器供适配器绘制：`kind()`、`nodeId()`、`endingId()`、`displayLines()`、`page()`、`pageCount()`、`choiceIndex()`、`step()`（含 `choices`）、`content()`（M3 挂载点）。

语义输入枚举（只表达意图，不表达按键）：

- `Advance`：A 键——按状态解释为翻页 / 推进核心 / 提交选项。
- `SkipToEnd`：B 键——跳到本节点末页，快进 cue 不补播。
- `ChoiceUp` / `ChoiceDown`：上下键——选项循环移动。
- `Dismiss`：结束态 / 错误态的 A 键——置 `finished`。

行为映射必须逐条保持现状（对照 `vnview.cpp:193-250`）：

1. 终态（Ended / Error）优先：只把 A 解释为 `Dismiss` 并置 `finished`；`SkipToEnd` / `Advance` / `ChoiceUp` / `ChoiceDown` 在这些状态下返回 false（未消费）且**不改变任何状态**。
2. 非终态才处理 B：`SkipToEnd` 跳末页并直接返回，不再处理本帧其余输入。
3. NeedChoice：先处理上下，再处理 A；A 在未到末页时只翻页，末页才提交选项。
4. NeedAdvance：A 在未到末页时只翻页，末页才推进核心。
5. 锁定选项不提交。

`handle` 的返回值语义：**输入在当前状态下被消费并返回 true；当前状态忽略该输入则返回 false 且状态不变**。适配器按上述顺序多次调用 `handle`，不要把多个按键合并成一个输入而丢失同时按键语义。终态下必须先判终态再调 `Dismiss`，不能先调 `SkipToEnd` 而让它吞掉退出输入。

### 文本测量回调

```cpp
// 返回 UTF-8 字符串在目标平台上的渲染像素宽度
typedef int (*MeasureTextFn)(const std::string &text, void *context);
```

Stage 内部实现平台无关的折行：逐 UTF-8 字符累加前缀，用回调测宽，超宽且当前行非空则断行；`\n` 强制断行；末尾保留非空行。算法与 `textutil.cpp::wrapText` 等价，但**不 include `textutil.h`**（它含 `SDL_ttf.h`）。两处 UTF-8 边界扫描有少量重复，是有意为之：换取 presentation 目录零平台头。VnView 注入 `TTF_SizeUTF8` 版本；host 测试注入固定字宽版本。

三个布局数值 `text_width=1140`、`body_lines=14`、`choice_body_lines=5`（现为 `vnview.cpp:19-27` 的常量）作为 Stage 的构造配置由调用方传入，不写死在 stage.h 内部：VnView 传 Switch 布局值，host 测试传小值以便构造短文本分页用例。这些是纯数值配置，不是平台类型，不破坏 presentation 零平台头；归调用方所有也符合“VnView 管布局、Stage 管状态”的分工。

### 生命周期

`Graph` 由 main 持有，必须活得比 Stage 久（Session 持有裸指针）。把所有权从 VnView 上移到 main，与“main 已加载过图”的事实一致。文档和代码注释都要写明这条契约。

### M3 挂载点

`Stage::content()` 暴露当前节点的 `ContentView`。M3 在 Stage 内增加 scene / audio / media 的平台无关状态机，适配器仍只读状态渲染；不需要再改边界。

## 已定细节

- 文件：新增 `source/presentation/stage.h`（header-only）；修改 `source/vnview.h/.cpp`、`source/main.cpp`；新增 `tests/test_stage.cpp` 并在 `tests/test_main.cpp` 的 include 区追加一行；更新 `docs/galgame-authoring-guide.md` 的架构说明。
- `VnView::load` 参数从路径改为 `const Graph &`；删除 vnview.cpp 里的 `ReadFile` / `LoadGraph` / `StatusName`（错误串由 Stage 提供）、`assets.h` include（当前未实际使用）、平台折行调用。
- main 删除 `script_path` 与重复加载判断，改为 `LoadGraphFromPack` 成功后 `view.load(graph)`；错误画面逻辑保留。
- 音效仍由 VnView 的日志回调播放，接口保持 `presentation::PlaySeFn` 不变，M5 换真实音频不动 Stage。
- Stage 的错误串沿用现有中文风格（如“核心返回错误: <Status> node=<id>”），不改可见文案。

## 测试策略

`tests/test_stage.cpp` 由 `test_main.cpp` 直接 `#include`（不改 CMake target），用固定字宽测宽回调与记录型 SE 回调，覆盖：

1. 加载与首页：`load` 后 `kind` / `nodeId` / 首屏行数 / 页码正确。
2. 翻页与推进：`Advance` 未到末页只加页，末页才推进核心并重置页码。
3. 跳末页：`SkipToEnd` 停在本节点最后一页且不推进核心，cue 补播策略为 skip。
4. 选项导航与锁定：上下循环移动；提交锁定项后状态不变、不报错；提交可选边后进入下一节点。
5. 结局与退出：`Ended` 后 `Dismiss` 置 finished；错误态下 `Dismiss` 同样置 finished 且错误串可读。
6. cue 注入：`onEnter` / `advanceTime` / `onInstantReveal` 经 Stage 正确转发，记录型回调按现有语义触发。
7. 折行：固定字宽下，长行按回调测宽断行，`\n` 强制断行。

测试图用内联 JSON 经 `LoadGraph` 构造（参照 `tests/test_machine.cpp`），或复用 `tests/fixture_game/script/story.graph.json`，由实施者择一。

## 验收标准

- `grep -rn "SDL\|switch.h\|libnx\|assets.h" source/presentation/` 无结果（注释不算代码依赖，但最好连注释都写“不依赖”而非头名）。
- host 全量单测通过（当前 128 + 新用例，0 失败 / 0 断言失败）。
- Switch 默认构建：`make clean && make` 退出码 0；样例包构建：`make clean && make ROMFS=examples/sample_gamepack` 退出码 0；`romfs/` 保持只有 `.gitkeep`。
- 可见行为逐项对照“已定细节”无回归：HUD 文案、选项面板、结局画面、错误画面、按键映射语义不变。

## 留给实施者

- Stage 各 const 访问器的最终命名与是否合并 `step()` / `content()` 的暴露面，以 VnView 绘制代码改动最小为准。
- 测试图来源（内联 JSON 或 fixture）按现有测试风格选择。
- 若 header-only 导致单文件膨胀超出可控范围，按“内部取舍”里的升级路径处理并写进计划。
- 实施顺序建议：先写 `stage.h` 与单测（RED/GREEN），再把 VnView 的数据源换成 Stage 访问器，最后改 main 接线；每步都跑 host 单测。
