# Dialogue Box Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 开放全局 manifest 对话框配置，使正文与纯色底框可落在画面下方，未配置包保持旧布局。

**Architecture:** 在 manifest 层解析可选 `dialogue_box`，在 presentation 层做平台无关的归一化坐标→屏幕矩形换算；VnView 构造 Stage 时采用派生排版，并在立绘之后绘制框体、在框内绘制正文。core / content 契约 / format_version 不变。

**Tech Stack:** C++11、`-fno-exceptions -fno-rtti`、SDL2、nlohmann::json、host CMake 单测 + devkitPro Switch 构建。

**Spec:** `docs/superpowers/specs/2026-12-06-dialogue-box-design.md`

## Global Constraints

- `format_version` 保持 `1`；`content` 字段不变；core 不解析 `content_raw`。
- 坐标一律归一化 0..1，相对 1280×720；`line_height` / `choice_lines` 为整数。
- 未知 / 非法字段忽略并回退旧布局，不 Fatal；缺省时旧行为逐像素不变。
- `source/core/` 不得 include SDL / libnx；容器用 `std::map` / `std::set`；错误用 `Status` + 输出参数。
- 新增 host 单测由 `tests/test_main.cpp` 直接 `#include`，不改 `tests/CMakeLists.txt`。
- Switch 构建入口等价于 `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make"`。

## Review Focus

- **配置全非法（NaN/inf/负尺寸）**：必须整项禁用并回退旧布局，不得画出 0 尺寸黑框或崩溃；由 Task 1 的 manifest 解析单测覆盖。
- **未提供 `text_rect`**：必须从 `rect` 内缩推导，且不得越出画面；由 Task 1 的 `BuildDialogueBoxLayout` 单测覆盖。
- **短框体只容 1 行**：`body_lines` 必须至少为 1，不能出现 0 页或除零；由 Task 1 推导单测覆盖。
- **无正文节点（LOGO / 菜单）**：不得误画对话框；由 Task 2 的 VnView 源码形状单测 + Switch 真机清单覆盖。
- **旧包无 `dialogue_box`**：StageLayout 必须是 `(1140,14,5)`，正文起点 `(70,96)`；由 Task 2 的 VnView 源码形状单测覆盖。

---

### Task 1: Manifest 字段与布局换算

**Files:**
- Modify: `source/manifest/manifest.h`
- Modify: `source/manifest/manifest.cpp`
- Create: `source/presentation/dialogue_box.h`
- Create: `tests/test_dialogue_box.cpp`
- Modify: `tests/test_main.cpp`（`#include "test_dialogue_box.cpp"`）

**Interfaces:**
- Consumes: `presentation::ParseColor` / `RgbColor`（`source/presentation/screen_flash.h`）。
- Produces:
  - `struct DialogueBoxManifest`（字段：`bool present; double x,y,w,h; std::string color; double opacity; double text_x,text_y,text_w,text_h; bool text_rect_present; int line_height; int choice_lines;`）
  - `Manifest::dialogue_box`
  - `struct DialogueBoxLayout`（字段：`bool enabled; int x,y,w,h; RgbColor color; int alpha; int text_x,text_y,text_w,text_h; int line_height; int body_lines; int choice_lines;`）
  - `DialogueBoxLayout BuildDialogueBoxLayout(const DialogueBoxManifest &src, int screen_w, int screen_h);`

- [ ] **Step 1: 写失败单测（manifest 解析）**

在 `tests/test_dialogue_box.cpp` 写：
- `manifest_dialogue_box_parsed`：`dialogue_box` 含合法 `rect`/`color`/`opacity`/`text_rect`/`line_height`/`choice_lines` 时，各字段精确落位，`present==true`。
- `manifest_dialogue_box_invalid_rect_disables`：任一 rect 分量为 `nan/inf`/非数字，或 `w<=0`/`h<=0` 时 `present==false`。
- `manifest_dialogue_box_clamps_values`：`opacity=-1` → `0`，`opacity=9` → `1`；`line_height=2` → `8`，`line_height=999` → `96`；`choice_lines=0` → `1`，`choice_lines=99` → `14`。
- `manifest_dialogue_box_absent_keeps_defaults`：没有该字段时 `present==false`，默认 `opacity=1`、`line_height=40`。

- [ ] **Step 2: 运行 host 单测确认失败**

按仓库既有临时 INCLUDE/LIB 方式构建 `tests/build/core_tests.exe` 并运行。预期：新测试因字段/函数不存在而编译失败。

- [ ] **Step 3: 实现 manifest 解析**

在 `manifest.h` 增加 `DialogueBoxManifest` 与 `Manifest::dialogue_box`；在 `manifest.cpp` 的 `LoadManifest()` 中用 `FindMember` 读取对象，`rect`/`text_rect` 只接受长度 4 的有限数字数组，`color` 只接受字符串，数值字段按 Step 1 范围钳位。解析失败不改写 `out`，局部字段非法仅禁用该项，不影响 manifest 其余字段。

- [ ] **Step 4: 写并运行布局换算失败单测**

在 `tests/test_dialogue_box.cpp` 增加：
- `dialogue_box_layout_maps_original_coordinates`：`rect=[125/1024,585/768,765/1024,170/768]`，1280×720 → `{x=156,y=548,w=956,h=159}`；`text_rect=[148/1024,606/768,742/1024,149/768]` → `{x=185,y=568,w=928,h=140}`。
- `dialogue_box_layout_derives_text_rect`：无 `text_rect` 时内缩 24×16，`x=rect.x+24`、`y=rect.y+16`、`w=rect.w-48`、`h=rect.h-32`。
- `dialogue_box_layout_min_one_line`：`line_height=96`、`text_rect.h=0.01` 时 `body_lines>=1`；`choice_lines` 缺省为 `min(body_lines,2)`。

运行单测，预期失败（函数不存在）。

- [ ] **Step 5: 实现布局换算**

新建 `source/presentation/dialogue_box.h`：像素用 `llround` 前先 `isfinite` 校验并整段 `long long` 计算；`alpha = round(clamp(opacity,0,1)*255)`；`body_lines = max(1, floor(text_h / line_height))`；`choice_lines` 未声明时取 `min(body_lines,2)`。`rect`/`text_rect` 非法或 `enabled=false` 时返回全 0 布局。

- [ ] **Step 6: 运行单测确认通过**

预期：Task 1 全部新增测试 PASS，host 全量不回退。

- [ ] **Step 7: Commit**

```bash
git add source/manifest/manifest.h source/manifest/manifest.cpp source/presentation/dialogue_box.h tests/test_dialogue_box.cpp tests/test_main.cpp
git commit -m "feat: parse global dialogue box config and map normalized layout"
```

### Task 2: VnView 绘制与宿主接线

**Files:**
- Modify: `source/vnview.h`
- Modify: `source/vnview.cpp`
- Modify: `source/main.cpp`
- Modify: `tests/test_vnview_contract.cpp`

**Interfaces:**
- Consumes: `presentation::DialogueBoxLayout`（Task 1）。
- Produces:
  - `VnView` 全参构造新增末尾参数 `const presentation::DialogueBoxLayout &dialogue_box = presentation::DialogueBoxLayout()`；旧 4 参构造签名不变。
  - `renderDialogueBox()` 私有方法；绘制位置在 `renderCharacters()` 之后、`renderBody()` 之前。

- [ ] **Step 1: 写失败源码形状单测**

在 `tests/test_vnview_contract.cpp` 增加：
- `vnview_uses_configured_dialogue_box_layout`：读 `source/vnview.cpp`，断言存在 `renderDialogueBox()`、`mDialogueBox.enabled`、`mDialogueBox.text_x`、`mDialogueBox.line_height`。
- `vnview_dialogue_box_draws_only_with_text`：断言 `renderDialogueBox` 函数体中出现 `content.dialogue.text.empty()` 早退。
- `vnview_legacy_layout_unchanged`：断言 `kBodyTop = 96`、`kTextX = 70`、`kLineH = 40` 仍存在。

运行单测，预期失败。

- [ ] **Step 2: 改造 VnView 构造与 StageLayout**

全参构造按 `dialogue_box.enabled` 选择 `StageLayout(text_w, body_lines, choice_lines)` 或既有 `(kTextW,kBodyLines,kChoiceBodyLines)`；保存 `mDialogueBox`。旧 4 参构造委托时传默认空布局，保证调用方零改动。

- [ ] **Step 3: 实现框体与正文绘制**

新增 `renderDialogueBox()`：仅在 `mDialogueBox.enabled && !mStage.content().dialogue.text.empty()` 时，用 `SDL_BLENDMODE_BLEND` 与 `mDialogueBox.alpha` 填充 `mDialogueBox.{x,y,w,h}`，随后恢复 blend / draw color。`renderBody()` 按 `mDialogueBox.enabled` 选择 `(text_x,text_y,line_height)` 或旧 `(kTextX,kBodyTop,kLineH)`；`render()` 在 `renderCharacters()` 与 `renderBody()` 之间插入调用。

- [ ] **Step 4: 接线宿主**

`source/main.cpp` include `presentation/dialogue_box.h`；在构造 `VnView` 前用 `pack->manifest.dialogue_box` 与屏幕 1280×720 调 `BuildDialogueBoxLayout()`，把结果作为新末参传入。注意 `load:N` 重启路径同样经过该构造。

- [ ] **Step 5: 运行单测确认通过**

预期：新增形状单测 PASS，host 全量 PASS。

- [ ] **Step 6: Commit**

```bash
git add source/vnview.h source/vnview.cpp source/main.cpp tests/test_vnview_contract.cpp
git commit -m "feat: render configurable dialogue box from manifest"
```

### Task 3: 文档同步与双端验证

**Files:**
- Modify: `docs/framework-game-contract.md`
- Modify: `docs/galgame-authoring-guide.md`
- Modify: `docs/switch-verification-checklist.md`
- Modify: `docs/HANDOFF.md`

**Interfaces:**
- Consumes: Task 1 / Task 2 的全部接口。

- [ ] **Step 1: 写 manifest schema 与示例**

在契约文档的 manifest 字段表增加 `dialogue_box`，写明六字段、归一化坐标、非法回退旧布局、`format_version` 不变；在指南中给出原作坐标示例（设计稿中的数值可直接复制）和“不声明即旧布局”的兼容说明。

- [ ] **Step 2: 增加真机验收项**

在 switch checklist 增加：配置原作坐标后，正文与底框位于画面下方；去除配置后恢复顶部无框；LOGO / 菜单节点不出现底框。

- [ ] **Step 3: 更新 HANDOFF**

记录新增能力、配置归属（包侧）、未做项（逐节点覆盖 / 说话人 / 贴图框）。

- [ ] **Step 4: 全量验证**

依次执行：
1. host 全量单测（临时 MSVC INCLUDE/LIB 环境），要求 `EXIT=0`、失败数 0。
2. Switch clean build：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"`，要求 `EXIT=0`。
3. `git diff --check`，要求无输出。

- [ ] **Step 5: Commit 文档**

```bash
git add docs/framework-game-contract.md docs/galgame-authoring-guide.md docs/switch-verification-checklist.md docs/HANDOFF.md
git commit -m "docs: document global dialogue box configuration"
```
