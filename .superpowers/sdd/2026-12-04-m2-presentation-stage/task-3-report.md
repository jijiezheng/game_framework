# Task 3 报告：VnView 薄适配器、main 接线与文档

- 分支：`m2-presentation-stage`；BASE：`e7063ad`
- 状态：DONE_WITH_CONCERNS（一处 brief 文本与代码事实冲突，经控制器裁定后保留 include，详见「问题」）
- 未派发任何子代理；全部工作由本实现者完成。

## 文件清单

| 文件 | 改动 |
| --- | --- |
| `source/vnview.h` | 删 12 个成员与 5 个私有方法；新增 `presentation::Stage mStage`；`load(const Graph&)`；`isFinished()` / `lastError()` 转发 Stage；include 改 `presentation/stage.h` |
| `source/vnview.cpp` | 删 `ReadFile` / `StatusName` / `applyStep` / `buildDisplay` / `pageCount` / `onLastPage` / `submitChoice`；新增 `measureText`（TTF_SizeUTF8）与 `StageLayout` 注入；`update` 映射 `StageInput`；五个 render 方法改读 Stage const 视图；绘制常量与文案/颜色原样保留 |
| `source/main.cpp` | 删 `script_path` 与 `view.load(path)` 重复读取；改 `LoadGraphFromPack` 成功后 `view.load(graph)`；错误画面分支 `err` 优先、其次 `view.lastError()` 原样保留 |
| `docs/galgame-authoring-guide.md` | 末尾新增 `## 11. 表现层边界（M2）`（§10 未改） |
| `.superpowers/sdd/.../task-3-report.md` | 本报告（交付物，不提交） |

`git diff --stat` 原始输出：

```
 docs/galgame-authoring-guide.md |  28 +++++
 source/main.cpp                 |  14 +--
 source/vnview.cpp               | 253 ++++++++++------------------------------
 source/vnview.h                 |  49 +++--------
 4 files changed, 105 insertions(+), 239 deletions(-)
```

改动前 `git status --short romfs` 为空；三次构建后仍为空（见 Step 5）。其它未跟踪文件（`.workbuddy*`、`*.obj`、zip 等）为预先存在，未触碰。

## Step 1 — 改 `source/vnview.h`

完成。删掉 `mGraph` / `mSession` / `mStep` / `mContent` / `mCues` / `mDisplay` / `mPage` / `mPageSize` / `mChoiceIndex` / `mFinished` / `mError` / `mNodeId` 与 `applyStep` / `buildDisplay` / `pageCount` / `onLastPage` / `submitChoice`；新增 `presentation::Stage mStage`。保留 SDL / `switch.h` include，新增 `presentation/stage.h`；`core/machine.h` / `presentation/content.h` / `presentation/cue.h` 由 `stage.h` 传递包含，故删去冗余直接 include（编译已验证）。五个 `render*` 私有方法名与全部绘制常量归属未变（常量仍在 `vnview.cpp`）。

## Step 2 — 改 `source/vnview.cpp`

完成。

- `measureText(const std::string&, void*)` 用 `TTF_SizeUTF8` 量候选整行像素宽，与原 `wrapText` 一致；`void*` 上下文传 `TTF_Font*`。
- `playSe` 日志实现逐字保留：`printf("VNView: SE %s vol=%.2f\n", ...)`。
- 构造注入 `presentation::StageLayout(kTextW=1140, kBodyLines=14, kChoiceBodyLines=5)`。
- `load(const Graph&)` 调 `mStage.load(graph)`，失败时 `lastError()` 即 `mStage.error()`；保留原有的节点/边统计与错误 printf。
- `update` 顺序：先 `mStage.advanceTime(dt*1000)`；终态（Error/Ended）先判 A → `Dismiss` 并 return；非终态 B → `SkipToEnd` 并 return；NeedChoice 上下 → `ChoiceUp` / `ChoiceDown`，A → `Advance`；NeedAdvance A → `Advance`。
- `render()` 与五个渲染方法的数据源全部改为 `kind()` / `nodeId()` / `endingId()` / `displayLines()` / `page()` / `pageCount()` / `choices()` / `choiceIndex()` / `error()`。`content()` 未在绘制中使用（旧版亦未直接用于绘制）。
- `renderBody` 的页大小由 `kind()` 推导（`NeedChoice` → `kChoiceBodyLines`，否则 `kBodyLines`），与 Stage 内部 `mPageSize` 赋值规则同源。
- 绘制坐标、颜色、HUD 文案、选项面板、结局/错误画面逐字未改。

**偏差（控制器裁定）**：brief 要求删除对 `assets.h` / `textutil.h` 的 include，但绘制代码仍调用仅由 `assets.h` 声明的 `drawText`（7 处）与仅由 `textutil.h` 声明的 `wrapText`（错误画面 1 处），且 brief 同时要求错误画面逐字不变；spec 中「`assets.h` 当前未实际使用」与事实不符。已就此询问，控制器裁定「保留两个 include」。代码保留并在 vnview.cpp 注明原因。

## Step 3 — 改 `source/main.cpp`

完成。删除 `script_path` 及其重复读取/解析，改为：

```cpp
    // 图由这里加载并校验，VnView::load 直接消费它，不再重复读文件 / 解析。
    // graph 是局部对象，生命周期覆盖 view（Stage 持有指向它的裸指针）。
    Graph graph;
    if (!LoadGraphFromPack(pack, provider, graph, err) || !view.load(graph)) {
        const std::string message = err.empty() ? view.lastError() : err;
```

错误画面分支、`+` 退出、资源释放与返回码全部保留。

## Step 4 — host 全量验证与静态检查

命令（环境变量显式导出，未依赖继承）：

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

原始输出关键行：

```
ninja: no work to do.
[PASS] stage_advance_pages_then_steps_core
[PASS] stage_bad_content_is_safe
[PASS] stage_choice_navigation_and_locked_submission_is_noop
[PASS] stage_cue_advance_time_fires_after_ms
[PASS] stage_empty_text_has_one_page
[PASS] stage_error_state_ignores_non_dismiss
[PASS] stage_load_exposes_first_page
[PASS] stage_skip_does_not_replay_cues
[PASS] stage_skip_to_end_does_not_advance
[PASS] stage_terminal_input_exit
[PASS] stage_wrap_uses_callback_and_keeps_newlines
[PASS] stage_zero_width_measure_terminates
140 个测试，0 个失败，0 处断言失败
EXIT=0
```

注：`ninja: no work to do.` 表示 host 套件不编译 `vnview.cpp` / `main.cpp`（两者为 Switch 产物）；本任务代码的可编译性由 Step 5 三次 Switch 构建验证。

静态检查原始输出：

```bash
$ grep -rn '#include.*SDL\|#include.*switch.h\|#include.*libnx\|#include.*assets.h' source/presentation/ || echo CLEAN
CLEAN

$ grep -n 'ReadFile\|LoadGraph\|script_path' source/vnview.cpp source/main.cpp || echo CLEAN
source/main.cpp:121:    if (!LoadGraphFromPack(pack, provider, graph, err) || !view.load(graph)) {
```

第二条唯一匹配是 `LoadGraphFromPack` 中合法保留的 `LoadGraph` 子串，属 brief 已预告的预期匹配，不是缺陷；`ReadFile` 与 `script_path` 均无残留。

## Step 5 — 三次 Switch 构建

三条命令按 brief 给定顺序执行，未调换（样例构建后恢复默认构建）：

```
$ "F:/devkitPro/usr/bin/bash.exe" -lc 'cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=${PIPESTATUS[0]}'
Calculating metadata...
Writing F:/ai/game_dev/romfs/.gitkeep to RomFS image...
built ... game_dev.nro
EXIT=0

$ "F:/devkitPro/usr/bin/bash.exe" -lc 'cd /f/ai/game_dev && make clean >/dev/null && make ROMFS=examples/sample_gamepack 2>&1 | tail -3; echo EXIT=${PIPESTATUS[0]}'
Writing F:/ai/game_dev/examples/sample_gamepack/manifest.json to RomFS image...
Writing F:/ai/game_dev/examples/sample_gamepack/script/story.graph.json to RomFS image...
built ... game_dev.nro
EXIT=0

$ "F:/devkitPro/usr/bin/bash.exe" -lc 'cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=${PIPESTATUS[0]}'
Calculating metadata...
Writing F:/ai/game_dev/romfs/.gitkeep to RomFS image...
built ... game_dev.nro
EXIT=0
```

三次退出码均为 0；每次构建均重新 `make clean && make`。构建后：

```
$ git status --short romfs
（无输出）
ROMFS_EXIT=0
```

## Step 6 — 文档

在 `docs/galgame-authoring-guide.md` 末尾追加 `## 11. 表现层边界（M2）`，三小节：11.1 职责划分（Stage 平台无关、只解释 content 与状态；VnView 仅按键映射 / 回调 / 绘制；Graph 所有权契约）、11.2 边界约束（presentation 零平台头 + grep 验证；SE 仍日志、scene/audio 属 M3）、11.3 `tests/test_stage.cpp` 跑法（含完整 MSVC INCLUDE/LIB 导出命令）。§10 未改。

## Step 7 — 自审（读自己的 diff）

逐项核对结果：

1. **接口与签名**：`VnView(SDL_Renderer*, TTF_Font*)`、`update`、`render`、`isFinished`、`lastError` 签名不变；仅 `load` 参数从 `const std::string&` 换为 `const Graph&`。✓
2. **删除完整性**：brief Step 1 列出的 12 个成员、5 个私有方法全部删除；Step 2 的 `ReadFile` / `StatusName` 删除；`core/machine.h` 等传递包含由 `stage.h` 覆盖，编译验证通过。✓
3. **按键映射顺序**：严格按 Review Focus 1 —— 终态先判 A→Dismiss、非终态 B→SkipToEnd 并 return、NeedChoice 上下+A、NeedAdvance A。✓
4. **可见行为保持**：背景色 `(14,16,26)`、正文色 `(234,238,248)`、行高 40、正文顶部 96、选项面板底色 `(10,12,24,205)` / 边框 `(110,150,210,210)` / 行高 44 / 内边距 16 / 底部 24、锁定/选中/普通选项颜色、HUD 文案 `"A:翻页  B:末页"` / `"上下:选择  A:确认  B:末页"` / `"A:结束"` 与 `"%s  %zu/%zu"`、结局遮罩 `(0,0,0,180)` 与 `"结局: "`、`按 A 退出` 均与旧版逐字一致。✓
5. **折行等价性**：旧版先整段测宽，`<= kTextW` 直接成行，否则 `wrapText` 逐字累加；Stage 逐字用 `measureText`（TTF_SizeUTF8）累加、超宽且当前行非空则断行、保留 `\n`。两者对真实字体输出等价（整段不超宽时 Stage 逐字累加也不会触发断行）。✓
6. **页大小**：`renderBody` 从 `kind()` 推导的页大小与 Stage 内部 `mPageSize` 赋值规则同源，Error 态不进入 `renderBody`，无陈旧值风险。✓
7. **生命周期**：`Graph` 由 `main` 持有；`lastError()` 返回 `mStage.error()` 的引用，Stage 存活期内有效。~~声明在 `VnView view` 之前、销毁在其后~~ **（此句为审查发现的错误描述：初次提交时实际是先 `VnView view` 后 `Graph graph`，已在 fix round 1 调换为 graph→view，见文末修复段）**
8. **不过度构建**：未改 Stage、未改 Makefile、未改 tests/CMakeLists.txt、未新增 target、未触碰 romfs 与其它未跟踪文件；仅为编译必需保留两个 include。✓
9. **文档**：§10 原样；§11 内容与 brief 四项要求逐条对应。✓

## 问题

1. **（唯一偏差，已裁定）brief Step 2 / spec 要求删除 `vnview.cpp` 对 `assets.h`、`textutil.h` 的 include，但二者仍被 `drawText`（7 处）与 `wrapText`（错误画面 1 处）使用，「`assets.h` 未实际使用」的前提不成立。** 询问控制器后裁定「保留两个 include（推荐）」。已在代码注释与本文档记录；不影响任何验收项（grep 检查针对 `source/presentation/`，不检查 `vnview.cpp` 的这两个 include）。
2. **host 测试输出 `ninja: no work to do.`**：host 套件不含 `vnview.cpp` / `main.cpp`，140/0/0 验证的是 Stage 与核心，不验证本任务改动的可编译性；后者由三次 Switch 构建 EXIT=0 覆盖。非缺陷。
3. **Step 4 第二条 grep 的预期匹配**：仅命中 `main.cpp:121` 的 `LoadGraphFromPack`，brief 已预告属预期，非缺陷。
4. **未做实机运行验证**：本任务无 Switch 实机环境，画面行为通过逐项对照旧代码与成功构建保证，未做真机截图比对。

## Fix round 1（审查 Important：Graph / VnView 声明顺序）

**审查 Finding**：`source/main.cpp` 初次提交时 `VnView view(ren, font);` 在 `Graph graph;` 之前声明，违反「graph 生命周期覆盖 view」的裸指针契约；局部对象按声明逆序析构，graph 会先于 view 销毁。原报告 Step 7 自审第 7 条却称「Graph 声明在 VnView 之前、销毁在其后」，与代码事实相反。

**修复内容（仅此一处）**：在 `source/main.cpp` 把 `Graph graph;` 移到 `VnView view(ren, font);` 之前，顺序改为 graph → view；把说明注释移到两个声明之前并改写为准确表述：

```cpp
    // 图由这里加载并校验，VnView::load 直接消费它，不再重复读文件 / 解析。
    // graph 必须先于 view 声明：局部对象按声明的逆序析构，
    // 这样 view（及其内部 Stage）先销毁，graph 生命周期完整覆盖 view（裸指针契约）。
    Graph graph;
    VnView view(ren, font);
    if (!LoadGraphFromPack(pack, provider, graph, err) || !view.load(graph)) {
```

未改 VnView / Stage / 任何测试 / 其它逻辑。原报告 Step 7 自审第 7 条已就地加更正标记；Step 3 中引用的 `graph 是局部对象，生命周期覆盖 view` 代码段是初次提交的历史记录，以本段为准。

**构建命令与原始输出**：

```
$ "F:/devkitPro/usr/bin/bash.exe" -lc 'cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=${PIPESTATUS[0]}'
Calculating metadata...
Writing F:/ai/game_dev/romfs/.gitkeep to RomFS image...
built ... game_dev.nro
EXIT=0
```

退出码 0。host 测试未跑：覆盖本改动的产物由 Switch 构建验证，host 套件不编译 `main.cpp`（见「问题」第 2 条）。修复后 `git status --short romfs` 仍为空。

## Fix wave：最终全分支审查 6 项 Minor

- 分支：`m2-presentation-stage`；BASE：`ef66121`；提交：`bc375cdd7367d8348b7cecfc18243ada5610b4e7`（单 commit）。
- 控制器裁定：6 项合并前修；2 项（`stage.h:91-96` Session 重复赋值、`size_t` vs `std::size_t` 未限定）留作后续清理，本轮未触碰。
- 未派发任何子代理；本轮唯一修复代理完成全部改动。

### 逐项修复

1. **`source/presentation/stage.h` + `source/vnview.cpp` — 分页规则副本**：Stage 新增 `size_t pageSize() const { return mPageSize; }`（紧邻 `page()` / `pageCount()`）；`renderBody` 删去 `(kind()==NeedChoice)?kChoiceBodyLines:kBodyLines` 推导，改为 `const size_t page_size = mStage.pageSize();`，`start = mStage.page() * page_size`，循环索引同步改为 `size_t`。`kBodyLines` / `kChoiceBodyLines` 仍用于构造注入 `StageLayout`，无残留规则副本；M3 调整 Stage 分页来源后绘制起点自动跟随。
2. **`source/presentation/stage.h` — handle 契约注释**：在 `bool handle(StageInput input)` 上方补注释，明确通常 `false` 表示忽略且状态不变，但「末页推进核心（`SubmitAdvance` / `SubmitPlayerChoice`）返回 Error 时，返回 false 但状态已进入 Error 态（`mStep` / `mError` 已更新）」，并提示 M3 接入者随后检查 `kind()` / `error()`。行为未改。
3. **`source/vnview.cpp` — 恢复结束守卫**：`update()` 在 `mStage.advanceTime(...)` 之前加 `if (mStage.finished()) { return; }`，与重构前 `if (mFinished) return;` 守卫等价；结束后不再推进 cue 时钟，避免残留 `after_ms` cue 多打 SE 日志。
4. **`source/vnview.cpp` — load 统计打印时机**：`printf("VNView: nodes=...")` 移到 `mStage.load(graph)` 成功之后；失败分支仅打印 `mStage.error()` 并直接 `return ok`，错误信息仍经 `lastError()`（即 `mStage.error()`）可读。与重构前 `LoadGraph` 成功后打印的顺序一致。
5. **`tests/test_stage.cpp` — 终态输入覆盖**：`stage_terminal_input_exit`（Ended）在原有 `!SkipToEnd` 前补 `CHECK(!stage.handle(StageInput::Advance));` 与 `CHECK(!stage.handle(StageInput::ChoiceDown));`；`stage_error_state_ignores_non_dismiss`（Error）在 `ChoiceUp` / `SkipToEnd` 之间补 `CHECK(!stage.handle(StageInput::Advance));`。两处均保留紧随其后的 `CHECK(stage.finished() == false);` 与 `kind()` 断言，确认状态/finished 未被改变。用例数不变，只加断言。
6. **`tests/test_stage.cpp` — 加载失败断言**：`LoadSampleGraphForStage` 的 `if (!loaded)` 分支补 `CHECK(!error.empty());`。

### 验证命令与原始输出

host 全量测试（沿用原报告的环境变量导出方式）：

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

原始输出关键行（完整的 140 行 `[PASS]` 中列出与本次改动相关的 12 条 Stage 用例）：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
[2/2] Linking CXX executable core_tests.exe
[PASS] stage_advance_pages_then_steps_core
[PASS] stage_bad_content_is_safe
[PASS] stage_choice_navigation_and_locked_submission_is_noop
[PASS] stage_cue_advance_time_fires_after_ms
[PASS] stage_empty_text_has_one_page
[PASS] stage_error_state_ignores_non_dismiss
[PASS] stage_load_exposes_first_page
[PASS] stage_skip_does_not_replay_cues
[PASS] stage_skip_to_end_does_not_advance
[PASS] stage_terminal_input_exit
[PASS] stage_wrap_uses_callback_and_keeps_newlines
[PASS] stage_zero_width_measure_terminates
140 个测试，0 个失败，0 处断言失败
EXIT=0
```

Switch 默认构建（devkitPro bash 入口）：

```
$ "F:/devkitPro/usr/bin/bash.exe" -lc 'cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=${PIPESTATUS[0]}'
Calculating metadata...
Writing F:/ai/game_dev/romfs/.gitkeep to RomFS image...
built ... game_dev.nro
EXIT=0
```

romfs 检查：

```
$ git status --short romfs && echo "ROMFS_EXIT=$?" && find romfs -type f | sort
ROMFS_EXIT=0
romfs/.gitkeep
```

`git status --short romfs` 无输出；romfs 仅有原有的 `.gitkeep`，无构建残留。

### 自审与提交

```
$ git diff --stat
 source/presentation/stage.h |  9 +++++++++
 source/vnview.cpp           | 20 +++++++++++---------
 tests/test_stage.cpp        |  4 ++++
 3 files changed, 24 insertions(+), 9 deletions(-)

$ git diff --check
DIFF_CHECK_EXIT=0
```

逐项核对 `git diff` 全文：仅 6 项修复对应的 3 个文件被修改，无额外改动；未改 `Makefile` / `tests/CMakeLists.txt` / `romfs` / 其它测试；两项「后续清理」Issue 未触碰。host 套件不编译 `vnview.cpp`，其可编译性由本次 Switch 构建 EXIT=0 覆盖。

提交：

```
$ git commit -m "fix: address 6 pre-merge Minor findings in Stage and VnView"
[m2-presentation-stage bc375cd] fix: address 6 pre-merge Minor findings in Stage and VnView
 3 files changed, 24 insertions(+), 9 deletions(-)
提交 SHA: bc375cdd7367d8348b7cecfc18243ada5610b4e7
```

本报告按约定为交付物，未纳入 commit（与 task-1/2/3 报告一致）。
