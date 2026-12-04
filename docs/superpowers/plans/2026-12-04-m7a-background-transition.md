# M7a Background Transition Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让作者在 `scene.background.transition` 声明的 crossfade/fade 在节点切换时真正播放，读档不重放。

**Architecture:** 类型解析、触发决策与 alpha 时钟放 header-only `presentation/background_fade.h`，host 可测；SDL 适配层 `VnView` 持有单个时钟，按独立的视觉节点基线触发，用显式 blend + alpha 绘制新旧背景；读档经 `VnView::onAfterRestore(step)` 单入口统一完成 Stage 恢复、文本全显与过渡抑制。

**Tech Stack:** C++11、SDL2/SDL_image、CMake host 测试、devkitPro Switch 构建。

**Spec:** `docs/superpowers/specs/2026-12-04-m7a-background-transition-design.md`（终审通过，提交 `d395696`）

## Global Constraints

- C++11；`-fno-exceptions -fno-rtti`；错误用 `Status`/bool + 输出参数，不用异常。
- `source/core/`、`source/presentation/`、`source/shell/` 零平台头；`main.cpp` 零 SDL/libnx 类型、零 `sdmc:` 字面；`switch_backend.cpp` 是唯一 include `<switch.h>` 的运行时实现。
- 不改 `tests/CMakeLists.txt`；新单测由 `tests/test_main.cpp` 直接 `#include`，偏移固定：插在 `test_voice_contract.cpp` 之后、`test_sample_pack.cpp` 之前。
- 测试总数 206 → **216**（新增 10 例）；每个测试用 `TEST(name)` + `CHECK`，按名称排序执行。
- `StageInput`、`StagePresentation`、存档格式、`content` 解析器均不改；过渡声明只从 `mStage.content().scene.background.transition` 读。
- `durationMs` 是作者写的绝对毫秒，`mFade.advance()` 喂**原始** ms，不受 `text_speed` 倍率影响。
- 过渡只在节点切换且背景 assetId 变化时触发；空 assetId 表示淡出到底色 `RGB(14,16,26)`。
- 未知 `type`（含空串）与 `durationMs <= 0` 一律瞬切；类型解析大小写敏感，只认 `crossfade` / `fade` / `fadein`。
- Switch 构建唯一可靠入口：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make"`；样例包用 `ROMFS=examples/sample_gamepack`。

## Review Focus

- **首节点即 NeedChoice/Ended**：`update()` 的早退分支不能让过渡永不触发 → T2 步骤 3/4 把 `syncNodeVisuals` 放在 `load()` 与 `update()` 早退前，并在 `handle()` 后再调一次；验收 grep 两处调用点 + §6.3 真机清单。
- **纹理默认 `SDL_BLENDMODE_NONE`**（`assets.cpp:5`）：只改 alpha mod 不会混合，玩家会看到硬切 → T2 步骤 5 显式设 `SDL_BLENDMODE_BLEND` 并恢复原 blend/alpha；验收 grep `SDL_SetTextureBlendMode`。
- **读档重放淡入**：M4 恢复静默契约要求读档直接看到恢复后画面 → T1 `fade_reset_cancels` 锁 reset 语义，T2 `onAfterRestore(step)` 锁 reset + 基线对齐，T3 验收 grep main 只有单入口调用。
- **同背景 / 未声明 transition 误触发**：会造成连续节点闪一下 → T1 `fade_should_start_only_on_changed_asset_with_transition` 与 `fade_should_start_on_empty_prev` 锁触发决策。
- **未知类型 / 零时长**：拼错类型若静默当 crossfade 会掩盖作者笔误 → T1 `fade_kind_unknown_and_empty_are_none` 与 `fade_zero_duration_is_instant`。

---

### Task 1: 背景过渡纯逻辑与 host 测试

**Files:**
- Create: `source/presentation/background_fade.h`
- Create: `tests/test_background_fade.cpp`
- Modify: `tests/test_main.cpp`（加一行 include）

**Interfaces:**
- Consumes: 无（不依赖任何既有项目接口）。
- Produces: `presentation::FadeKind { None, FadeIn, CrossFade }`；`inline FadeKind parseFadeKind(const std::string& type)`；`inline bool shouldStartFade(const std::string& prev_asset, const std::string& next_asset, bool transition_present)`；`presentation::BackgroundFade` 类，公开 `void begin(FadeKind,int)`, `void advance(int)`, `void reset()`, `int alpha() const`, `int durationMs() const`, `FadeKind kind() const`, `bool active() const`。

- [ ] **Step 1: 写 10 个失败测试并接入测试入口**

在 `tests/test_background_fade.cpp` 用 `test_harness.h` 的 `TEST` / `CHECK` 写下列用例（名称与断言用原文），文件头按既有约定写 `#include "test_harness.h"` 与 `#include "presentation/background_fade.h"`，并在 `tests/test_main.cpp` 的 `test_voice_contract.cpp` 之后插入 `#include "test_background_fade.cpp"`：

```cpp
TEST(fade_kind_crossfade_and_fadein_parse) {
    CHECK(presentation::parseFadeKind("crossfade") == presentation::FadeKind::CrossFade);
    CHECK(presentation::parseFadeKind("fade") == presentation::FadeKind::FadeIn);
    CHECK(presentation::parseFadeKind("fadein") == presentation::FadeKind::FadeIn);
}
TEST(fade_kind_unknown_and_empty_are_none) {
    CHECK(presentation::parseFadeKind("") == presentation::FadeKind::None);
    CHECK(presentation::parseFadeKind("wipe") == presentation::FadeKind::None);
    CHECK(presentation::parseFadeKind("CROSSFADE") == presentation::FadeKind::None);
}
TEST(fade_should_start_only_on_changed_asset_with_transition) {
    CHECK(!presentation::shouldStartFade("bg_a", "bg_a", true));
    CHECK(!presentation::shouldStartFade("bg_a", "bg_b", false));
    CHECK(presentation::shouldStartFade("bg_a", "bg_b", true));
}
TEST(fade_should_start_on_empty_prev) {
    CHECK(presentation::shouldStartFade("", "bg_sample", true));
}
TEST(fade_zero_duration_is_instant) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::CrossFade, 0);
    CHECK(!f.active());
    CHECK(f.alpha() == 255);
}
TEST(fade_alpha_advances_linearly) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::CrossFade, 400);
    f.advance(200);
    CHECK(f.alpha() == 127);
    CHECK(f.active());
}
TEST(fade_negative_and_excess_ms_clamp) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::CrossFade, 100);
    f.advance(-50);
    CHECK(f.alpha() == 0);
    f.advance(500);
    CHECK(!f.active());
    CHECK(f.alpha() == 255);
}
TEST(fade_advance_is_raw_ms) {
    presentation::BackgroundFade a, b;
    a.begin(presentation::FadeKind::FadeIn, 1000);
    a.advance(100);
    a.advance(100);
    b.begin(presentation::FadeKind::FadeIn, 1000);
    b.advance(200);
    CHECK(a.alpha() == b.alpha());
    CHECK(a.alpha() == 51);
}
TEST(fade_reset_cancels) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::CrossFade, 400);
    f.advance(200);
    f.reset();
    CHECK(!f.active());
    CHECK(f.kind() == presentation::FadeKind::None);
}
TEST(fade_begin_restarts_elapsed) {
    presentation::BackgroundFade f;
    f.begin(presentation::FadeKind::CrossFade, 400);
    f.advance(200);
    f.begin(presentation::FadeKind::FadeIn, 400);
    CHECK(f.kind() == presentation::FadeKind::FadeIn);
    CHECK(f.alpha() == 0);
}
```

- [ ] **Step 2: 确认 RED**

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4
```
Expected: 编译失败，报找不到 `presentation/background_fade.h`。把实际输出记入报告。

- [ ] **Step 3: 实现 header-only `source/presentation/background_fade.h`**

按 Interfaces 的签名实现；`alpha()` 用 `long long` 中间量 `elapsed*255/duration` 并钳制 0..255，`duration<=0` 返回 255；`advance()` 负值按 0、累计超过 duration 钳到 duration；`active()` 为 `kind_!=None && duration_ms_>0 && elapsed_ms_<duration_ms_`；`reset()` 把 kind/duration/elapsed 全部复位。只 include `<string>`，不得含平台头。

- [ ] **Step 4: 确认 GREEN**

同 Step 2 的 build 命令，随后：
```bash
./tests/build/core_tests.exe | tail -n 3
```
Expected: `216 个测试，0 个失败，0 处断言失败`。

- [ ] **Step 5: 提交**

```bash
git add source/presentation/background_fade.h tests/test_background_fade.cpp tests/test_main.cpp
git commit -m "feat: add platform-independent background fade logic"
```

---

### Task 2: VnView 过渡接线与绘制

**Files:**
- Modify: `source/vnview.h`
- Modify: `source/vnview.cpp`

**Interfaces:**
- Consumes: Task 1 的全部 `presentation` 接口；既有 `VnView::textureForAsset`, `mStage.content()`, `mStage.presentation()`, `revealAllText()`, `revealedCharIndex()`。
- Produces: `bool VnView::onAfterRestore(const StepResult &step)`（Task 3 唯一调用入口）；私有 `syncNodeVisuals(bool force)` / `drawWithAlpha(SDL_Texture*, int)`；成员 `presentation::BackgroundFade mFade`、`std::string mFadeFromAssetId/mLastVisualNodeId/mBackgroundAssetId`。

- [ ] **Step 1: 在 `source/vnview.h` 声明新增成员与方法**

按 Interfaces 的名字逐项加入 private 区；`onAfterRestore` 放 public 区，紧挨既有 `revealAllText()` 声明，注释写明「Stage 恢复 + 全显 + 抑制背景过渡的单入口」。

- [ ] **Step 2: 实现 `syncNodeVisuals(bool force)`**

按设计 §5.2 六步实现：节点 id 相等且 `force==false` 直接返回；更新 `mLastVisualNodeId`；`background.present==false` 返回；记录 `prev=mBackgroundAssetId`、`next=asset_id` 并立刻把成员更新为 `next`；`shouldStartFade(prev,next,transition.present)==false` 则 `mFade.reset()` 返回；否则 `mFadeFromAssetId=prev` 且 `mFade.begin(parseFadeKind(type), duration_ms)`。不得在本函数内 `advance()` 时钟。

- [ ] **Step 3: 修改 `VnView::load()`**

在既有打字机基线与 NeedChoice/Ended/Error 全显逻辑**之后**，`return ok` 之前：清 `mFade.reset()` / `mFadeFromAssetId.clear()` / `mBackgroundAssetId.clear()` / `mLastVisualNodeId.clear()`，再调 `syncNodeVisuals(true)`。加注释说明重复 load 不得沿用旧背景状态。

- [ ] **Step 4: 修改 `VnView::update()`**

在 `mStage.advanceTime(scaled)` 之后、终态/取消/选项早退之前插入第一次 `syncNodeVisuals(false)`，**紧跟着**调用 `mFade.advance(ms)`（原始 `ms`，不是 `scaled`），确保选项/终态画面里过渡仍继续；在**所有 `handle()` 分支之后**、打字机换页检测附近插入第二次 `syncNodeVisuals(false)`，仅用于同帧换节点立刻起过渡（本帧 alpha 为 0，下一帧继续推进）。本帧只推进一次时钟，不得在第二次同步后再 `advance`。两处同步都必须在 `mStage.finished()` 早退之后。

- [ ] **Step 5: 实现 `drawWithAlpha` 并改 `renderBackground()`**

`drawWithAlpha(tex, alpha)`：用 `SDL_GetTextureBlendMode` / `SDL_GetTextureAlphaMod` 保存旧值，`SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND)`，`SDL_SetTextureAlphaMod(tex, alpha)`，`SDL_RenderCopyEx` 后恢复原 blend 与 alpha。`renderBackground()`：`mFade.active()` 时按 `a=mFade.alpha()` 绘制——CrossFade 先画 `textureForAsset(mFadeFromAssetId)` alpha=`255-a`（失败纹理跳过），再画当前 `background_asset_id` alpha=`a`；FadeIn 只画当前纹理 alpha=`a`；不激活时维持既有静态绘制。不得改 `render()` 的清底色与其它绘制顺序。

- [ ] **Step 6: 实现 `VnView::onAfterRestore(const StepResult &step)`**

先 `const bool ok = mStage.onAfterRestore(step);`；失败直接返回 false。成功后依次 `mFade.reset()`、`mFadeFromAssetId.clear()`、`mBackgroundAssetId = mStage.presentation().background_asset_id`、`mLastVisualNodeId = mStage.nodeId()`、`revealAllText()`，返回 true。`revealAllText()` 必须在 Stage 恢复之后调用（M6 R6）。

- [ ] **Step 7: 验证（host + grep + Switch）**

```bash
# host：仍为 216 例，无新增测试
cmake --build "F:/ai/game_dev/tests/build" -j 4 && ./tests/build/core_tests.exe | tail -n 3
# 接线 grep：三项都必须有输出
grep -n 'syncNodeVisuals(false)' source/vnview.cpp
grep -n 'SDL_SetTextureBlendMode' source/vnview.cpp
grep -n 'VnView::onAfterRestore' source/vnview.cpp
# 回归：M6 的禁用例仍为 0
grep -c 'onInstantReveal' source/vnview.cpp
# Switch 冒烟
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make" 2>&1 | tail -n 6; echo "SWITCH_EXIT=${PIPESTATUS[0]}"
```
Expected: host `216 个测试，0 个失败`；两处 `syncNodeVisuals(false)`；blend 设置存在；`onAfterRestore` 存在；`onInstantReveal` 计数 0；`SWITCH_EXIT=0`。记录实际输出。

- [ ] **Step 8: 提交**

```bash
git add source/vnview.h source/vnview.cpp
git commit -m "feat: render background transitions in VnView"
```

---

### Task 3: 读档单入口接线、作者指南与整体验收

**Files:**
- Modify: `source/main.cpp`（恢复路径约 312–320 行）
- Modify: `docs/galgame-authoring-guide.md`（§4.1、§12.4、§14）

**Interfaces:**
- Consumes: Task 2 的 `bool VnView::onAfterRestore(const StepResult &step)`。
- Produces: 无后续依赖。

- [ ] **Step 1: `main.cpp` 恢复路径改为单入口**

把 `ready = view.stage().onAfterRestore(step);` 与其后的 `view.revealAllText();` 两行合并为 `ready = view.onAfterRestore(step);`，失败文案继续用 `view.lastError()`；注释改成「Step 之后由 VnView 统一完成 Stage 恢复、全显与过渡抑制」。

- [ ] **Step 2: 作者指南 §4.1 补 transition 约定**

写明：`transition.type` 取值 `crossfade`（新旧交叉淡化）、`fade` / `fadein`（从底色淡入），其它值瞬切；`durationMs` 为绝对毫秒，`<=0` 瞬切；空 `assetId` 表示淡出到底色；过渡只在节点切换且 assetId 变化时触发，读档不重放。

- [ ] **Step 3: 作者指南 §12.4 与 §14 同步状态**

§12.4 表格「淡入 / 背景 transition」行改为已交付并注明类型与读档抑制；§14「仍未交付」移除淡入 / 背景 transition，保留 video、桌面/Web 后端、立绘 motion。

- [ ] **Step 4: 全量验收**

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && ./tests/build/core_tests.exe | tail -n 3
grep -n 'sdmc:\|SDL2/\|switch.h\|view.revealAllText' source/main.cpp
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make && make clean && make ROMFS=examples/sample_gamepack && make clean && make" > /tmp/m7a_switch_build.log 2>&1; code=$?; tail -n 8 /tmp/m7a_switch_build.log; echo "SWITCH_EXIT=$code"; git status --short romfs
```
Expected: host `216 个测试，0 个失败`；grep 无输出；`SWITCH_EXIT=0`；`romfs` 干净。

- [ ] **Step 5: 提交**

```bash
git add source/main.cpp docs/galgame-authoring-guide.md
git commit -m "feat: wire restore-time fade suppression and document transitions"
```
