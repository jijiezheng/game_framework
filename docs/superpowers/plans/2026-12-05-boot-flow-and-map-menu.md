# 启动流程与贴图菜单 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让游戏包可声明跳过框架通用 Title、以包内 LOGO 与贴图按钮启动，并让包内菜单直接触发框架读档。

**Architecture:** 在 manifest 增加一个按包生效的启动开关；core 完全不变。表现层新增 `content.menuMap` 与 `interaction.choiceActions` 的解析与纯函数，VnView 用贴图按钮替代黑框并通过回调把系统动作交给宿主，Shell 负责进入读档菜单。外部包由本轮助手修改。

**Tech Stack:** C++11、nlohmann::json、SDL2/SDL_ttf（仅表现层与平台层）、host Ninja+MSVC 单测、devkitPro Switch 构建。

**Spec:** `docs/superpowers/specs/2026-12-05-boot-flow-and-map-menu-design.md`

## Global Constraints

- C++11；`-fno-exceptions -fno-rtti`；错误用 `Status`/bool + 输出参数，不用异常。
- `source/core/` 不解析 `content`、不含平台头；`boot` / `menuMap` / `choiceActions` 一律不得出现在 core。
- 容器用 `std::map` / `std::set` 保证确定性遍历；出边排序 `(-priority, decl_index)`。
- 输出逻辑分辨率 1280×720（`kScreenW`/`kScreenH`）；菜单贴图源坐标 1024×768。
- `format_version` 保持 `1`；字段缺失/类型错误按未声明处理，不报错、不阻断加载。
- 不新增 `tests/CMakeLists.txt` 源文件；新测试由 `tests/test_main.cpp` 直接 `#include`。
- Switch 构建唯一可靠入口：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make"`。
- host 测试必须从仓库根运行 `tests/build/core_tests.exe`；本会话构建需手工设 VC 14.44.35207 + SDK 10.0.26100.0 的 PATH/INCLUDE/LIB。
- 不在 `tests/CMakeLists.txt` 添加 `graph_check` target。

## Review Focus

1. **非法/缺省 `boot` 不得改变老包行为** —— T1 的 `manifest_boot_defaults_to_menu` 与 `manifest_boot_ignores_invalid` 固定。
2. **skip Title 时 `game_backend` 为空会让游戏内保存/返回失效** —— T4 的 `shell_boot_game_enters_game_mode` 与 T5 的宿主接线审查固定。
3. **`menuMap` 在 content 根而非 `interaction` 内；items 与 choices 数量不等** —— T2 的 `presentation_parse_menu_map_ignores_interaction_scoped` 与 T3 的 `choice_render_map_mode_conditions` 固定。
4. **焦点图是整屏 1024×768 overlay，rect 是 `[style,x1,y1,x2,y2]` 源坐标** —— T3 的 `choice_render_rect_mapping_5` 固定，T5 按 srcrect/dstrect 实现。
5. **`choiceActions` 越界/未知值不得吞掉普通选项** —— T3 的 `choice_render_system_action_unknown_falls_back` 固定。

---

### Task 1: manifest.boot 字段

**Files:**
- Modify: `source/manifest/manifest.h:20-30`
- Modify: `source/manifest/manifest.cpp:91-102`
- Test: `tests/test_manifest.cpp`

**Interfaces:**
- Produces: `Manifest::boot`（`std::string`，默认 `"menu"`）；`LoadManifest` 接受 `"game"` / `"menu"`，其余保留默认。

- [ ] **Step 1: Write failing tests**

在 `tests/test_manifest.cpp` 增加四个 TEST，断言：
  - `manifest_boot_defaults_to_menu`：最小合法 manifest 无 `boot` → `manifest.boot == "menu"`。
  - `manifest_boot_accepts_game`：`"boot":"game"` → `boot == "game"`。
  - `manifest_boot_ignores_invalid`：`"boot":"splash"` → `boot == "menu"`，且 `LoadManifest` 仍返回 `Ok`。
  - `manifest_boot_ignores_non_string`：`"boot":7` → `boot == "menu"`，返回 `Ok`。

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build tests/build && tests/build/core_tests.exe`（从仓库根）
Expected: 四个新 TEST FAIL（`boot` 成员不存在导致编译失败亦可）。

- [ ] **Step 3: Implement**

`manifest.h` 在 `framework_min` 后加 `std::string boot = "menu";`。`manifest.cpp` 用现有 `ReadOptionalString(doc, "boot", parsed.boot)` 读取，随后若 `parsed.boot != "game" && parsed.boot != "menu"` 则重置为 `"menu"`。

- [ ] **Step 4: Run tests to verify they pass**

Run: 同上
Expected: 四个新 TEST PASS；既有 manifest 测试全部 PASS。

- [ ] **Step 5: Commit**

```bash
git add source/manifest/manifest.h source/manifest/manifest.cpp tests/test_manifest.cpp
git commit -m "feat(manifest): add optional boot declaration"
```

---

### Task 2: content 解析 menuMap 与 choiceActions

**Files:**
- Modify: `source/presentation/content.h:120-127,138-146,459-475`
- Test: `tests/test_presentation.cpp`

**Interfaces:**
- Produces:
  - `presentation::MenuMapItemView { std::string label; std::string node; std::string target; std::vector<int> rect; }`
  - `presentation::MenuMapView { std::string map_asset_id; std::string focus_asset_id; std::vector<MenuMapItemView> items; bool present = false; }`
  - `ContentView::menu_map`（MenuMapView）
  - `InteractionView::choice_actions`（`std::vector<std::string>`）
  - `parseContent()` 从**根对象**读 `"menuMap"`，从 `interaction` 读 `"choiceActions"`。

- [ ] **Step 1: Write failing tests**

在 `tests/test_presentation.cpp` 增加：
  - `presentation_parse_content_root_menu_map`：JSON 根含 `"menuMap":{"mapAssetId":"menu_map","focusAssetId":"menu_map_focus","items":[{"label":"A","node":"N","target":"T","rect":[0,715,326,915,366]}]}` → `view.menu_map.present`、`map_asset_id`、`focus_asset_id`、`items.size()==1`、rect 五元素逐个相等。
  - `presentation_parse_menu_map_ignores_interaction_scoped`：把同一 `menuMap` 放进 `interaction` 内 → `!view.menu_map.present`。
  - `presentation_parse_menu_map_invalid_rect_skips_item`：item 的 `rect` 为 3 元素 → 该项被跳过，`items.empty()`。
  - `presentation_parse_choice_actions_whitelist`：`interaction.choiceActions = ["","load","jump","quit"]` → `choice_actions[0]==""`、`[1]=="load"`、`[2]=="jump"`、`[3]=="quit"`（解析阶段保留原值，白名单过滤由 T3 纯函数承担）。
  - `presentation_choice_style_map_and_hotspot_map`：分别解析 `"map"` 与 `"hotspot_map"` → `choice_style` 原样保留。

- [ ] **Step 2: Run tests to verify they fail**

Run: 同上
Expected: 五个新 TEST FAIL（类型不存在/字段不存在）。

- [ ] **Step 3: Implement**

在 `content.h` 定义上述两个 struct；`InteractionView` 增加 `choice_actions`；`ContentView` 增加 `menu_map`。`parseInteraction()` 用现有 `detail::` 辅助读字符串数组。新增 `parseMenuMap(const json &root)`，仅当根成员 `"menuMap"` 是对象时置 `present = true`，逐字段读取；`rect` 只接受长度 4 或 5 的数字数组，其他长度跳过该 item。`parseContent()` 调用它并赋给 `out.menu_map`。

- [ ] **Step 4: Run tests to verify they pass**

Run: 同上
Expected: 五个新 TEST PASS；`presentation_parse_v31_content` 等既有测试 PASS。

- [ ] **Step 5: Commit**

```bash
git add source/presentation/content.h tests/test_presentation.cpp
git commit -m "feat(presentation): parse content menu map and choice actions"
```

---

### Task 3: 平台无关选项渲染纯函数

**Files:**
- Create: `source/presentation/choice_render.h`
- Modify: `tests/test_main.cpp`（增加 `#include "test_choice_render.cpp"`）
- Create: `tests/test_choice_render.cpp`

**Interfaces:**
- Produces（全部在 `namespace presentation`）：
  - `struct ChoiceRect { int x; int y; int w; int h; };`
  - `bool UseMapChoiceRendering(const ContentView &view, std::size_t choice_count, bool map_texture_available);`
  - `ChoiceRect MapRectToScreen(const std::vector<int> &rect, int screen_w, int screen_h);`
  - `std::string SystemActionFor(const ContentView &view, std::size_t index);`

- [ ] **Step 1: Write failing tests**

创建 `tests/test_choice_render.cpp`，增加：
  - `choice_render_map_mode_conditions`：5 个 items、5 个 choices、纹理可用 → `true`；`choice_style=="list"` → `false`；items 数量 4 → `false`；`menu_map.present==false` → `false`；纹理不可用 → `false`。
  - `choice_render_map_accepts_hotspot_map`：`"hotspot_map"` → `true`。
  - `choice_render_rect_mapping_5`：`{0,715,326,915,366}` + 1280×720 → `x=894,y=306,w=250,h=38`（按 1280/1024 与 720/768 线性缩放，`std::lround` 取整）。
  - `choice_render_rect_mapping_4`：`{10,20,30,40}` + 1280×720 → `x=13,y=19,w=38,h=38`。
  - `choice_render_rect_invalid_returns_zero`：长度 3 → 全 0。
  - `choice_render_system_action_whitelist`：`["","load","quit","jump"]` → index0 空、index1 `"load"`、index2 `"quit"`、index3 空。
  - `choice_render_system_action_out_of_range`：index 99 → 空串。
  - `choice_render_system_action_unknown_falls_back`：未知值按空串，调用方据此走普通提交。

- [ ] **Step 2: Run tests to verify they fail**

Run: 同上
Expected: 八个新 TEST FAIL（头文件不存在导致编译失败亦可）。

- [ ] **Step 3: Implement `source/presentation/choice_render.h`**

header-only，`#pragma once`，只 include `presentation/content.h` 与标准头，不 include SDL。`UseMapChoiceRendering` 检查 `choice_style ∈ {"map","hotspot_map"}`、`menu_map.present`、`items.size() == choice_count`、`map_texture_available`。`MapRectToScreen` 对 5 元素取 `[1..4]`、4 元素按 x/y/w/h，按 `screen_w/1024.0`、`screen_h/768.0` 缩放，用 `std::lround` 取整并钳制到画面内。`SystemActionFor` 只返回 `"load"` / `"quit"`，越界或未知返回空串。

`tests/test_main.cpp` 在 `test_font_coverage.cpp` include 之后加 `#include "test_choice_render.cpp"`。

- [ ] **Step 4: Run tests to verify they pass**

Run: 同上
Expected: 八个新 TEST PASS；host 全量 PASS。

- [ ] **Step 5: Commit**

```bash
git add source/presentation/choice_render.h tests/test_choice_render.cpp tests/test_main.cpp
git commit -m "feat(presentation): add platform-independent choice render helpers"
```

---

### Task 4: Shell 启动声明与读档入口

**Files:**
- Modify: `source/shell/shell.h:16-21,140-179,233-243,405-458`
- Test: `tests/test_shell.cpp`

**Interfaces:**
- Produces:
  - `shell::PackDescriptor::boot`（`std::string`，默认 `"menu"`）
  - `ShellAction Shell::consumePendingStart()`：有待启动则返回 `StartGame` action 并清空标志，否则返回默认 action。
  - `void Shell::enterLoadGame()`：仅 `ShellMode::Game` 有效，进入 `LoadGame` 并 `RebuildLoadItems()`。
  - `Shell::boot()`：单包 `boot=="game"` 时 `SelectPack(0); EnterGame();` 且设置 pending，不 `EnterTitle()`；多包 PackSelect 确认时按选中包 `boot` 决定是否跳过 `EnterTitle()`。

- [ ] **Step 1: Write failing tests**

在 `tests/test_shell.cpp` 增加：
  - `shell_boot_game_single_pack_skips_title`：一个 `pack.boot=="game"` → `view().mode == ShellMode::Game`，`consumePendingStart().kind == StartGame`，其 `pack_root` 正确；再次调用返回 `None`。
  - `shell_boot_menu_single_pack_enters_title`：缺省 boot → `mode == Title`，`consumePendingStart().kind == None`。
  - `shell_boot_game_multi_pack_skips_title`：两包，选中第二包 `boot=="game"` → Confirm 后返回 `StartGame` 且 `pack_root` 为第二包，`mode == Game`。
  - `shell_boot_game_multi_pack_menu_fallback`：选中 `boot=="menu"` 包 → Confirm 后仍在 `Title`。
  - `shell_enter_load_game_only_in_game_mode`：`Game` 态调用 → `mode == LoadGame`；`Title` 态调用 → 模式不变。
  - `shell_load_game_action_returns_slot`：进入 `LoadGame` 后放入占用槽位 0，Confirm → `LoadGame` action 且 `slot == 0`。

- [ ] **Step 2: Run tests to verify they fail**

Run: 同上
Expected: 六个新 TEST FAIL（成员/方法不存在）。

- [ ] **Step 3: Implement**

`PackDescriptor` 加 `std::string boot = "menu";`。`Shell` 加私有 `bool pending_start_ = false;`。`boot()` 中单包分支按 `packs[0].boot` 决定 `EnterTitle()` 还是 `SelectPack(0); EnterGame(); pending_start_=true;`。`OnConfirm()` 的 `PackSelect` 分支在 `SelectPack` 后按该包 `boot` 决定 `EnterTitle()` 还是 `EnterGame()` 并直接返回 StartGame action。`consumePendingStart()` 读标志并返回 action。`enterLoadGame()` 仿 `enterSaveGame()` 实现。保持 `notifyGameReturned()` 原语义不变。

- [ ] **Step 4: Run tests to verify they pass**

Run: 同上
Expected: 六个新 TEST PASS；既有 shell 测试全部 PASS（尤其 settings/gallery/credits 路径）。

- [ ] **Step 5: Commit**

```bash
git add source/shell/shell.h tests/test_shell.cpp
git commit -m "feat(shell): boot declaration and in-game load entry"
```

---

### Task 5: 贴图按钮渲染与 system action 接线

**Files:**
- Modify: `source/vnview.h:26-45,69-109`
- Modify: `source/vnview.cpp:143-184,439-477`
- Modify: `source/main.cpp:279-335,548-566,654-685`
- Test: `tests/test_vnview_contract.cpp`

**Interfaces:**
- Consumes: T2 的 `ContentView::menu_map` / `choice_actions`；T3 的三个纯函数；T4 的 `Shell::enterLoadGame()` / `consumePendingStart()`。
- Produces:
  - `typedef void (*SystemActionFn)(const std::string &action, void *context);`
  - `VnView::setSystemAction(SystemActionFn fn, void *context)`
  - `runGame(..., std::string &system_action)` 新增输出参数。

- [ ] **Step 1: Write failing tests**

在 `tests/test_vnview_contract.cpp` 增加：
  - `vnview_system_action_handler_defaults_to_null`：默认无 handler 时纯函数 `SystemActionFor(ContentView(), 0)` 返回空串且不崩溃。
  - `vnview_system_action_handler_setter_shape`：以函数指针 + void* 注入后，回调能收到 `"load"` 字符串（仅测注入形状与上下文透传，不构造 VnView）。
  - `vnview_map_render_uses_content_view`：构造 `presentation::Stage`，加载带 menuMap 的图后用 `stage.content().menu_map` 配合 T3 纯函数验证贴图模式进入条件；确认 `Stage::content()` 是 VnView 的取值来源，不改 core 提交路径。

- [ ] **Step 2: Run tests to verify they fail**

Run: 同上
Expected: 三个新 TEST FAIL。

- [ ] **Step 3: Implement**

`vnview.h` 增加 typedef 与 setter，私有成员 `SystemActionFn mSystemAction` / `void *mSystemActionContext`，默认空。`vnview.cpp` 的 `update()` 在 NeedChoice + confirm 分支先调用 `presentation::SystemActionFor(mStage.content(), mStage.choiceIndex())`，非空则调用回调并返回，否则保持 `mStage.handle(StageInput::Advance)`。`renderChoices()` 在 `UseMapChoiceRendering(...)` 为真时：先画底图 `menu_map.map_asset_id`，再按当前项 `MapRectToScreen(rect, kScreenW, kScreenH)` 以 `focusAssetId` 做 srcrect（1024×768 源坐标）→ dstrect（输出坐标）裁切绘制，文字用 core `ChoiceView.label`；否则保持原 list 黑框路径。`main.cpp`：构造 `PackDescriptor` 时赋值 `descriptor.boot = packs[i].manifest.boot`；`runGame` 增加 `std::string &system_action`，把回调写入；shell 主循环前消费 `consumePendingStart()` 并在 `bindPack` 后进入 StartGame；StartGame/LoadGame 分支统一按 `action.pack_root` 绑定；游戏循环返回后若 `system_action=="load"` 则 `shell.enterLoadGame()`，若 `"quit"` 则退出。

- [ ] **Step 4: Run tests to verify they pass**

Run: 同上
Expected: 三个新 TEST PASS；host 全量 PASS；Switch 全量构建 EXIT=0。

- [ ] **Step 5: Commit**

```bash
git add source/vnview.h source/vnview.cpp source/main.cpp tests/test_vnview_contract.cpp
git commit -m "feat(vnview): map choices and system action bridge"
```

---

### Task 6: 外部游戏包改动

**Files:**
- Modify: `H:/code/rea/smjre/port_manifest/boot_gamepack/manifest.json`
- Modify: `H:/code/rea/smjre/port_manifest/boot_gamepack/script/story.graph.json`
- Create: `H:/code/rea/smjre/port_manifest/boot_gamepack/gfx/logo.png`（源文件 `gra_png/LOGO_02.png` 或 `RE_TITLE_LOGO.png`）

**Interfaces:**
- Consumes: T1 的 `boot`；T2 的 `interaction.choiceActions`；T5 的系统动作 `"load"` / `"quit"`。

- [ ] **Step 1: Inspect current graph edges**

确认 `LOGO → STITLE_INIT` 的 auto 边已存在；若不存在则新增。记录现有 `e_menu_STITLE_0..4` 的顺序与 `STITLE.content.menuMap.items` 的 case 顺序是否一致。

- [ ] **Step 2: Modify manifest**

加 `"boot": "game"`，`assets` 增加 `"logo": "gfx/logo.png"`。保留 `title_bg` / `menu_map` / `menu_map_focus`。

- [ ] **Step 3: Modify graph**

`LOGO` 节点 `kind` 由 `action` 改为 `presentation`；`scene.background.assetId = "logo"`，`scene.background.transition = {"type":"fade","durationMs":500}`；移除 `scene.screen_effects`。`STITLE.content.interaction.choiceActions = ["", "load", "", "", "quit"]`。不改 core 契约字段含义。

- [ ] **Step 4: Verify pack**

运行 `graph_check` 对该 graph 校验；Expected: 0 error。检查 `logo.png` 存在且非空。

- [ ] **Step 5: Commit (if the external repo is under git)**

若外部目录不是 git 仓库则跳过提交，仅汇报改动文件；若是则按其现有习惯提交。本仓库不提交外部包文件。

---

### Task 7: 文档与真机清单同步

**Files:**
- Modify: `docs/framework-game-contract.md`
- Modify: `docs/galgame-authoring-guide.md`
- Modify: `docs/switch-verification-checklist.md`
- Regenerate: `project-analysis-bundle.md`

**Interfaces:**
- Consumes: T1–T6 的最终接口与行为。

- [ ] **Step 1: Update contract**

`framework-game-contract.md` §2.1 表格加 `boot` 字段（可选，默认 `"menu"`），§2.2 加规则；§3.3 增补 `content.menuMap` 与 `interaction.choiceActions` 属表现层版本约定、非 core 契约，不提升 `format_version`。

- [ ] **Step 2: Update authoring guide**

`galgame-authoring-guide.md` 增加：启动声明用法、菜单映射结构（`mapAssetId`/`focusAssetId`/`items[].rect` 的 5 元素源坐标）、`choiceActions` 白名单与 `"load"` 的语义（退出当前会话再以 slot 恢复，未提交进度不自动保存）、list 回退条件。

- [ ] **Step 3: Update verification checklist**

`switch-verification-checklist.md` 增加真机链路：开机 LOGO 第一帧 → 包内贴图按钮与焦点 → "続きから" 打开读档 → 选槽恢复 → Plus 返回 → 多包选择不退化；并标注显示缩放按 1024×768 → 1280×720。

- [ ] **Step 4: Regenerate analysis bundle**

Run: `python tools/bundle_for_analysis.py`
Expected: 58 文件、无 missing。

- [ ] **Step 5: Commit**

```bash
git add docs/framework-game-contract.md docs/galgame-authoring-guide.md docs/switch-verification-checklist.md
git commit -m "docs: boot declaration, map menu and system actions"
```

---

## Final Verification (after all tasks)

- [ ] host 全量：`tests/build/core_tests.exe`，从仓库根运行，250 → 约 275，0 失败。
- [ ] Switch 全量构建：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make"`，EXIT=0；RomFS 仅 `.gitkeep`。
- [ ] `git status --short` 确认无意外产物；本仓库不出现外部包二进制。
- [ ] 独立终审子代理审查整分支；Critical/Important 修复后再合并。
- [ ] 本地合并 main（不推送，除非用户要求）。
