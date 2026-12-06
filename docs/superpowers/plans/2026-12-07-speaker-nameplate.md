# Speaker Nameplate Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 新增全局可配的说话人名牌框，让 675 个带 `dialogue.speaker` 的节点在对话框上方显示角色名，未配置时行为不变。

**Architecture:** 配置复用 `manifest.dialogue_box` 的子对象 `nameplate`，由 `presentation/dialogue_box.h` 中的纯函数换算成像素布局；`VnView` 持有布局并在底框之后、正文之前绘制；解析层与 core/契约均不改。

**Tech Stack:** C++11、`-fno-exceptions -fno-rtti`、SDL2/TTF、libnx；host 单测用 CMake/Ninja + MSVC，Switch 用 devkitPro make。

**Spec:** `docs/superpowers/specs/2026-12-07-speaker-nameplate-design.md`

## Global Constraints

- `format_version` 保持 `1`；`content` 契约字段不变；core 不解析 `content_raw`。
- 坐标一律归一化 0..1，相对 1280×720；`opacity` 为 number 0..1。
- 未知 / 非法字段忽略并回退旧行为，不 Fatal；缺省时旧行为逐像素不变。
- `source/core/` 不得 include SDL / libnx；容器用 `std::map` / `std::set`；错误用 `Status` + 输出参数。
- 新增 host 单测由 `tests/test_main.cpp` 直接 `#include`，不改 `tests/CMakeLists.txt`。
- 说话人字符串原样绘制，不做剥离 / 折行 / 裁剪；旁白节点不画名牌。
- Switch 构建入口等价于 `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make"`。
- 名牌字号沿用全局 `mFont`，不引入字号切换。

## Review Focus

1. **非法 `rect` 与越界 0..1**：用户写 `rect:[1.2,...]` 或 `NaN` → 只禁用名牌，对话框与正文不受影响；测试在 Task 1 的 `test_nameplate.cpp`。
2. **声明后非法的 `text_rect`**：用户写了 `text_rect` 但尺寸为 0 → 禁用名牌而非回退内缩；测试在 Task 1。
3. **映射后零尺寸**：极小矩形四舍五入成 0 宽/高 → 禁用名牌而非喂给绘制；测试在 Task 1。
4. **颜色 / opacity 继承**：名牌未写 `color`/`opacity` → 继承父对话框色与透明度；解析失败 → 回退正文色 / 父 opacity，不禁用；测试在 Task 1。
5. **旁白与节点类型 gate**：`speaker` 为空、`Error`/`Ended` 节点 → 不画空名牌；测试在 Task 2 的 `test_vnview_contract.cpp` 源码形状断言。
6. **绘制顺序与状态 hygiene**：名牌必须在底框之后、正文之前；blend/draw color 必须恢复；测试在 Task 2。
7. **字体覆盖**：9 种说话人的 36 个唯一字符必须全部有字形。已在设计阶段用 TTF cmap format 4 取证确认 `sample_zh.ttf` 覆盖 36/36、正文 909/909（换行符除外），不是阻塞项；`test_font_coverage.cpp` 保持不动，避免把包侧具体取值硬编码进框架测试。

---

### Task 1: manifest 解析与名牌布局换算

**Files:**
- Modify: `source/manifest/manifest.h`
- Modify: `source/manifest/manifest.cpp`
- Modify: `source/presentation/dialogue_box.h`
- Create: `tests/test_nameplate.cpp`
- Modify: `tests/test_main.cpp`（`#include "test_nameplate.cpp"`）

**Interfaces:**
- Consumes: `DialogueBoxManifest`（现有）、`dialogue_box_detail::{validQuad, mapToScreen, clampToInt}`、`ParseColor`（`presentation/screen_flash.h`）
- Produces:
  ```cpp
  struct NameplateManifest {
      bool present = false;
      double x = 0.0, y = 0.0, w = 0.0, h = 0.0;
      double text_x = 0.0, text_y = 0.0, text_w = 0.0, text_h = 0.0;
      bool text_rect_present = false;
      std::string color;
      std::string text_color;
      double opacity = -1.0;
  };
  // DialogueBoxManifest 增加 NameplateManifest nameplate;
  struct NameplateLayout {
      bool enabled = false;
      int x = 0, y = 0, w = 0, h = 0;
      RgbColor color = {0,0,0};
      int alpha = 0;
      RgbColor text_color = {234,238,248};
      int text_x = 0, text_y = 0, text_w = 0, text_h = 0;
  };
  NameplateLayout BuildNameplateLayout(const NameplateManifest &src,
                                       const DialogueBoxLayout &parent,
                                       int screen_w, int screen_h);
  ```

- [ ] **Step 1: 写失败用例到 `tests/test_nameplate.cpp`**

按 `tests/test_dialogue_box.cpp` 的既有风格，新增以下用例（名称与断言逐字使用）：
  - `nameplate_absent_yields_disabled_layout`：`NameplateManifest()` → `BuildNameplateLayout(..., valid_parent, 1280, 720).enabled == false`。
  - `nameplate_rect_maps_exact_pixels`：`rect={0.12,0.72,0.30,0.043}` → `x=154, y=518, w=384, h=31`（`llround` 语义）。
  - `nameplate_text_rect_absent_derives_inset`：`rect={0.12,0.72,0.30,0.043}`，无 `text_rect` → `text_x=166, text_y=524, text_w=360, text_h=19`（`px+12, py+6, pw-24, ph-12`）。
  - `nameplate_invalid_rect_disables_only_nameplate`：`x=1.2` → 返回布局 `enabled==false` 且 `x/y/w/h/text_x/text_y/text_w/text_h/alpha` 全为 0，颜色为 `{0,0,0}`（即完整全 0 布局）。父布局按 `const&` 传入，无法被修改，无需断言。
  - `nameplate_present_invalid_text_rect_disables`：`text_rect={0.1,0.1,0.0,0.1}` → `enabled==false`。
  - `nameplate_zero_mapped_text_size_disables`：`text_rect` 极小使 `text_w` 映射为 0 → `enabled==false`。
  - `nameplate_inherits_parent_color_and_opacity`：`color`/`opacity` 空 → `layout.color==parent.color` 且 `layout.alpha==parent.alpha`。
  - `nameplate_explicit_color_and_opacity`：`color="rgb(1,2,3)"`, `opacity=0.5` → `color={1,2,3}`, `alpha=128`。
  - `nameplate_invalid_color_falls_back_to_parent`：`color="not-a-color"` → 回退 `parent.color`，`enabled==true`。
  - `nameplate_text_color_defaults_to_body`：`text_color` 空 → `{234,238,248}`。
  - `manifest_parses_nameplate_fields`：`LoadManifest` 解析含 `nameplate` 的 JSON → `manifest.dialogue_box.nameplate.present==true`，各字段值精确断言（含 `text_rect_present==true`、`opacity=0.5`）。
  - `manifest_nameplate_without_rect_leaves_disabled`：`nameplate` 只有 `color` → `present==false`。
  - `manifest_nameplate_invalid_text_rect_disables`：`text_rect` 长度错误 → `present==false`。

- [ ] **Step 2: 运行 host helper 验证 RED**

Run: `powershell -NoProfile -ExecutionPolicy Bypass -File F:/ai/game_dev/.worktrees/nameplate/.superpowers/sdd/2026-12-07-speaker-nameplate/run_host_tests.ps1`
Expected: 编译失败或相关用例 FAIL（符号不存在），既有 438 用例仍通过。

- [ ] **Step 3: 实现 manifest 解析**

在 `manifest.h` 定义 `NameplateManifest`，`DialogueBoxManifest` 增加 `nameplate` 成员。
在 `manifest.cpp` 新增 `ReadNameplate(const json*, NameplateManifest&)`，紧随 `ReadDialogueBox` 之后
并在其末尾把解析结果写入 `parsed.nameplate`；复用 `ReadRect` 与 `ClampNumber`，
`opacity` 缺省用 `-1.0` 表示未声明。`color`/`text_color` 用 `ReadOptionalString`。
`nameplate` 非法只影响自身：`ReadNameplate` 返回时保持 `out` 默认禁用状态，不写 `present=true`。

- [ ] **Step 4: 实现布局换算**

在 `dialogue_box.h` 增加 `NameplateLayout` 与 `BuildNameplateLayout`，复用 `dialogue_box_detail`
三个 helper。`rect` 非法时直接返回全 0；`text_rect` 声明后非法返回全 0；映射后 `tw<=0 || th<=0`
返回全 0。颜色用 `ParseColor(src.color, fallback=parent.color)`，
`text_color` 用 `ParseColor(src.text_color, fallback={234,238,248})`；opacity 负数取 `parent.alpha/255.0`。

- [ ] **Step 5: 运行 host helper 验证 GREEN**

Run: 同 Step 2。
Expected: 全部用例 PASS；记录总数与 EXIT=0。

- [ ] **Step 6: 提交**

```bash
git add source/manifest/manifest.h source/manifest/manifest.cpp \
        source/presentation/dialogue_box.h tests/test_nameplate.cpp tests/test_main.cpp
git commit -m "feat: parse nameplate config and map normalized layout"
```

---

### Task 2: VnView 绘制与宿主接线

**Files:**
- Modify: `source/vnview.h`
- Modify: `source/vnview.cpp`
- Modify: `source/main.cpp`
- Modify: `tests/test_vnview_contract.cpp`

**Interfaces:**
- Consumes: `presentation::NameplateLayout` 与 `BuildNameplateLayout(const NameplateManifest&, const DialogueBoxLayout&, int, int)`（Task 1）
- Produces: `VnView` 构造函数末尾新增可选参数
  `const presentation::NameplateLayout &nameplate = presentation::NameplateLayout()`；
  私有成员 `presentation::NameplateLayout mNameplate;`；私有方法 `void renderNameplate();`

- [ ] **Step 1: 写失败的形状断言到 `tests/test_vnview_contract.cpp`**

按现有 `test_vnview_contract.cpp` 的 `substr`/`find` 风格新增用例（断言逐字使用）：
  - `vnview_has_nameplate_member_and_parameter`：`readSource("source/vnview.h")` 含 `NameplateLayout mNameplate` 且含 `nameplate =` 默认参数。
  - `vnview_renders_nameplate_between_box_and_body`：`readSource("source/vnview.cpp")` 中 `renderDialogueBox();` 的位置 < `renderNameplate();` < `renderBody();`，三段用 `find` 取偏移后比较（不要用 `substr` 到文件尾）。
  - `vnview_nameplate_gates_on_speaker_and_kind`：源码同时含 `dialogue.speaker.empty()`、`StepResult::Kind::Error`、`StepResult::Kind::Ended` 且都在 `renderNameplate` 函数体内（用成对 `find` 限定函数范围）。
  - `vnview_nameplate_restores_sdl_state`：函数体内含 `SDL_GetRenderDrawBlendMode`、`SDL_SetRenderDrawBlendMode(old_blend)`、`SDL_GetRenderDrawColor`、`SDL_SetRenderDrawColor(old_r)` 四类调用。
  - `vnview_nameplate_draws_speaker_text`：函数体含 `drawText(mRen, mFont, ... speaker ...)` 形态（断言 `speaker` 与 `mNameplate.text_x` 同在函数体内）。
  - `main_wires_nameplate_layout`：`readSource("source/main.cpp")` 含 `BuildNameplateLayout(pack.manifest.dialogue_box.nameplate` 且 `VnView view(` 调用实参含 `nameplate`。

- [ ] **Step 2: 运行 host helper 验证 RED**

Run: 同 Task 1 Step 2。
Expected: 上述 6 个用例 FAIL，Task 1 的用例仍 PASS。

- [ ] **Step 3: 接入 VnView 构造与成员**

`vnview.h`：构造函数（void* 版本）参数表末尾追加
`const presentation::NameplateLayout &nameplate = presentation::NameplateLayout()`；
私有区追加 `presentation::NameplateLayout mNameplate;` 与 `void renderNameplate();`。
构造初始化列表中按成员声明顺序初始化 `mNameplate(nameplate)`。
旧 4 参构造函数委托时传默认 `NameplateLayout()`，保持既有多数调用点不变。

- [ ] **Step 4: 实现 renderNameplate**

在 `vnview.cpp` 的 `renderDialogueBox()` 之后、`renderBody()` 之前定义：
  - gate：`if (!mNameplate.enabled) return;` → `if (mStage.content().dialogue.speaker.empty()) return;` → `if (kind == Error || kind == Ended) return;`
  - 保存 `SDL_GetRenderDrawBlendMode` / `SDL_GetRenderDrawColor`，设 `SDL_BLENDMODE_BLEND` 与
    `mNameplate.color` + `mNameplate.alpha`，`SDL_RenderFillRect` 画 `{x,y,w,h}`，按原顺序恢复。
  - `drawText(mRen, mFont, mStage.content().dialogue.speaker.c_str(),
    mNameplate.text_x, mNameplate.text_y, mNameplate.text_color);`
  - 不写折行 / 裁剪 / 字符串清洗逻辑。
  - `render()` 中在 `renderDialogueBox();` 后插入 `renderNameplate();`。

- [ ] **Step 5: 宿主接线**

`main.cpp`：在 `dialogue_box` 计算之后新增
`const presentation::NameplateLayout nameplate = presentation::BuildNameplateLayout(pack.manifest.dialogue_box.nameplate, dialogue_box, 1280, 720);`
并在 `VnView view(...)` 实参末尾传 `nameplate`（在 `dialogue_box` 之后）。
`load:N` 重启路径同样经过此构造点，无需额外改动。

- [ ] **Step 6: 运行 host helper 验证 GREEN 与 Switch 构建**

Run: host helper（同 Step 2）；Switch：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev/.worktrees/nameplate && make"`
Expected: host 全 PASS 且 EXIT=0；Switch EXIT=0（证明新增 VnView 方法实际编译通过）。

- [ ] **Step 7: 提交**

```bash
git add source/vnview.h source/vnview.cpp source/main.cpp tests/test_vnview_contract.cpp
git commit -m "feat: render speaker nameplate after dialogue box"
```

---

### Task 3: 文档同步与双端全量验证

**Files:**
- Modify: `docs/framework-game-contract.md`
- Modify: `docs/galgame-authoring-guide.md`
- Modify: `docs/switch-verification-checklist.md`
- Modify: `docs/HANDOFF.md`

**Interfaces:**
- Consumes: 设计稿 `2026-12-07-speaker-nameplate-design.md`、Task 1/2 的已实现契约

- [ ] **Step 1: 更新契约**

`docs/framework-game-contract.md` 的 `dialogue_box` 小节追加 `nameplate` 字段表（字段名、类型、默认值、
非法回退规则）与一段 JSON 示例，注明坐标是归一化值而非原作像素，且字符串原样绘制。

- [ ] **Step 2: 更新开发指南**

`docs/galgame-authoring-guide.md` 增加 `dialogue_box.nameplate` 配置说明；明确：
未配置时不显示名牌、旁白节点不显示、字符由包侧保证字形覆盖。

- [ ] **Step 3: 更新真机清单**

`docs/switch-verification-checklist.md` §7b 新增一条：
配置 `nameplate` 后进入序章，带 speaker 的节点显示名牌、旁白节点不显示空名牌、
名牌不遮挡正文、NeedChoice 节点名牌与选项面板不互相遮挡。

- [ ] **Step 4: 更新 HANDOFF**

`docs/HANDOFF.md` 追加本轮交付摘要：新增全局名牌、未配置行为不变、
包侧需在 `build_prologue_gamepack.py` 的 `manifest` 中填 `dialogue_box.nameplate` 后重新生成资源包。

- [ ] **Step 5: 全量验证**

Run（三项独立执行）:
```bash
powershell -NoProfile -ExecutionPolicy Bypass -File F:/ai/game_dev/.worktrees/nameplate/.superpowers/sdd/2026-12-07-speaker-nameplate/run_host_tests.ps1
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev/.worktrees/nameplate && make clean && make"
git -C F:/ai/game_dev/.worktrees/nameplate diff --check
```
Expected: host 全 PASS 且 EXIT=0；Switch EXIT=0 且 `game_dev.nro` 重建；`diff --check` 无输出。

- [ ] **Step 6: 提交（仅四个文档）**

```bash
git add docs/framework-game-contract.md docs/galgame-authoring-guide.md \
        docs/switch-verification-checklist.md docs/HANDOFF.md
git commit -m "docs: document speaker nameplate configuration"
```
