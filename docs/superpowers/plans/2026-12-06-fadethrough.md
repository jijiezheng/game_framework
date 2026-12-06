# FadeThrough 实施计划

> 对应设计稿：`docs/superpowers/specs/2026-12-06-fadethrough-design.md`
> 基线：main `8fa3720`。严格串行 T1 → T2 → T3。

## 全局约束

- C++11、`-fno-exceptions -fno-rtti`；`source/core/` 零表现层字面（本轮不碰 core）。
- 不新增契约字段：复用 `TransitionSpec.color`，只加 `type` 字面 `fadethrough`。
- 不改 `tests/CMakeLists.txt`、不改 `tests/test_main.cpp`（接线已就位）。
- 不改 `format_version`、不动存档、不改图结构。
- 每任务 TDD：先写/补失败测试 → 确认红 → 实现 → 全量绿 → 独立审查 → 提交。
- 每 bash 会话导出 VC/SDK 环境：
```bash
VC="H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207"
SDK="C:/Program Files (x86)/Windows Kits/10"; SDKV="10.0.26100.0"
export INCLUDE="$VC/include;$SDK/Include/$SDKV/ucrt;$SDK/Include/$SDKV/shared;$SDK/Include/$SDKV/um;$SDK/Include/$SDKV/winrt"
export LIB="$VC/lib/x64;$SDK/Lib/$SDKV/ucrt/x64;$SDK/Lib/$SDKV/um/x64"
export MSYS_NO_PATHCONV=1
```
- 验证命令：`cmake --build tests/build -j 4` + `./tests/build/core_tests.exe`。

## Task 1: 纯逻辑与单测

**Files:**
- Modify: `source/presentation/background_fade.h`
- Modify: `tests/test_background_fade.cpp`
- Modify: `tests/test_screen_flash.cpp`（仅 FadeClearColor 断言）

**Goal:** FadeThrough 解析 + 两段 alpha 查询 + 除零/溢出安全，host 全覆盖。

**Interfaces:**
- Produces: `FadeKind::FadeThrough`、`BackgroundFade::isThroughOutPhase()`、`BackgroundFade::throughAlpha()`
- Consumes: `FadeClearColor`（只读，不改实现）

**Steps:**
1. 补失败测试到 `tests/test_background_fade.cpp`（文件尾 `fade_begin_restarts_elapsed` 之后）：
   - `fade_through_kind_parsed`：`parseFadeKind("fadethrough")==FadeThrough`；`"FadeThrough"`/`""`/`"wipe"` → None
   - `fade_through_phase_split`：duration=400，advance(0) 前半 alpha=255；advance(200) 到中点进入后半、新段 alpha=0；advance(200) 结束 alpha=255、not active
   - `fade_through_monotonic`：前半逐帧 alpha 单调降、后半单调升（用 100ms 步进抽样）
   - `fade_through_odd_duration`：duration=401，前半 200ms、后半 201ms，两段分母非零，总时长精确
   - `fade_through_tiny_duration`：**duration=1/2/3 各一条**，断言不除零、alpha 在 [0,255]、结束时 not active
   - `fade_through_large_duration`：duration=INT_MAX，advance(INT_MAX/2) 不溢出、alpha 在 [0,255]
   - `fade_through_reset_instant`：begin(400)→advance(100)→reset，`isThroughOutPhase()==false`、`throughAlpha()==255`、`kind()==None`
   - `fade_through_zero_duration_instant`：duration=0 → not active、`throughAlpha()==255`
   - `fade_through_negative_excess_clamp`：advance(-50) 与超长 advance 后 alpha 仍 [0,255]
2. 补 `tests/test_screen_flash.cpp` 的 `FadeClearColor`（`:437-442` 用例内追加）。
   **注意：这三条在改代码前即为绿**（`FadeClearColor` 的 else 分支已覆盖未知 type），
   性质是**回归锁**而非红测，不要期待 TDD 红阶段覆盖它们：
   - `CHECK(FadeClearColor("fadethrough", "#FFFFFF") == MakeRgb(255,255,255))`
   - `CHECK(FadeClearColor("fadethrough", "") == MakeRgb(14,16,26))`
   - `CHECK(FadeClearColor("fadethrough", "bad") == MakeRgb(14,16,26))`
3. 构建确认新用例红（符号缺失）。
4. 实现 `background_fade.h`：
   - `FadeKind` 增 `FadeThrough`。
   - `parseFadeKind` 加严格小写 `"fadethrough"` 分支。
   - 抽 `clampAlpha(long long)` 私有 helper（0→0、>255→255），`alpha()` 改为调用它。
   - `isThroughOutPhase()`：`kind_==FadeThrough && duration_ms_>1 && elapsed_ms_<duration_ms_/2`。
   - `throughAlpha()`：**必须直接调用 `isThroughOutPhase()` 决定用哪段公式**（禁止另写独立的
     `elapsed<half` 判定，否则中点两函数不一致会画错纹理）。非 FadeThrough/duration<=0 →
     `alpha()`；duration==1 → `clampAlpha(elapsed*255)`；`isThroughOutPhase()` 为真时
     `clampAlpha(255 - elapsed*255/half)`，否则 `clampAlpha((elapsed-half)*255/(duration-half))`；
     全程 long long，先判 phase 再除。单点断言：duration=400 时 `advance(200)` 后
     `isThroughOutPhase()==false` 且 `throughAlpha()==0`（中点画新图 alpha=0）。
5. 构建全量绿，存量零回归。
6. 提交：
```bash
git add source/presentation/background_fade.h tests/test_background_fade.cpp tests/test_screen_flash.cpp
git commit -m "feat(presentation): add FadeThrough transition kind with two-phase alpha"
```

## Task 2: 渲染层接线

**Files:**
- Modify: `source/vnview.cpp`（仅 `renderBackground` 约 457-480）

**Goal:** FadeThrough 真正画出「旧图淡出到纯色 → 新图从纯色淡入」。

**Steps:**
1. 在 `renderBackground()` 的 `if (mFade.active())` 内新增分支（置于 CrossFade 分支之前或之后均可，互斥）：
```cpp
if (mFade.kind() == presentation::FadeKind::FadeThrough) {
    const int a = mFade.throughAlpha();
    if (mFade.isThroughOutPhase()) {
        SDL_Texture *from = textureForAsset(mFadeFromAssetId, "background");
        if (from != nullptr) { drawWithAlpha(from, a); }
    } else {
        SDL_Texture *tex = textureForAsset(asset_id, "background");
        if (tex != nullptr) { drawWithAlpha(tex, a); }
    }
    return;
}
```
   - 清屏底色由 `render()` 开场的 `FadeClearColor(transition.type, transition.color)` 提供，
     FadeThrough 走 else 分支返回配置色，故渐隐后露出纯色；不改清屏逻辑。
   - 不新增成员、不改装配/推进/恢复路径。
2. host 全量绿（T1 用例保持通过）。
3. Switch 构建验证：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"`，
   EXIT=0，RomFS 仅 `.gitkeep`。
4. 提交：
```bash
git add source/vnview.cpp
git commit -m "feat(presentation): render FadeThrough via color background"
```

## Task 3: 文档与计数同步

**Files:**
- Modify: `docs/galgame-authoring-guide.md`
- Modify: `docs/framework-game-contract.md`
- Modify: `docs/switch-verification-checklist.md`

**Goal:** 文档与实现一致，无夸大，计数为实测值。

**Steps:**
1. 作者指南：
   - §359/§361：transition 说明与 type 取值补 `fadethrough`（旧图淡出到 color 纯色，再淡入新图，两段各占一半）。
   - §862 能力总表补 `fadethrough`。
   - §13.9 补示例 `{ "type": "fadethrough", "durationMs": 800, "color": "#FFFFFF" }`、
     两段各 half=`durationMs/2`、`color` 缺省/非法回退 `RGB(14,16,26)`、背景层边界（上层元素不受影响）、
     `duration<=0` 瞬切、`duration==1` 前半为空。
   - §873 的 `247` 实测同步（见步骤 4）。
2. 契约文档：解析契约表补 `fadethrough` 字面容错（未知→瞬切，不 Fatal，不提升 format_version）。
3. 真机清单：
   - §112（7a.12）补 `fadethrough` 的 color 断言。
   - 新增 7a.15：LOGO→TITLE01 先平滑渐白、再平滑渐出 TITLE01，无瞬切帧；
     背景层纯色期间上层正文/HUD 仍可见属预期；duration≤autoDelayMs(500) 否则过渡被打断（包侧约束）；
     读档恢复不重放过渡。
   - §4/§180 的 `247/247` 实测同步。
4. **实测计数**：运行 host 全量，取实际用例总数，把 guide §873 与 checklist §4/§180 三处统一更新为该值；
   禁止保留过期的 `247` 或写作时的 `373`。命令：
```bash
./tests/build/core_tests.exe 2>&1 | tail -5   # 输出形如 "N cases, 0 failures"，取 N
```
5. 全量绿、core 字面核对、CMakeLists 未改。
6. 提交：
```bash
git add docs/galgame-authoring-guide.md docs/framework-game-contract.md docs/switch-verification-checklist.md
git commit -m "docs: document fadethrough transition and sync test counts"
```

## Review Focus（每任务独立审查）

- T1：两段公式在 duration=1/2/3/奇数/INT_MAX/负值/超长下的正确性；`throughAlpha()` 是否
  直接调用 `isThroughOutPhase()`（不另写判定），中点断言 `out==false && alpha==0`；
  clampAlpha 抽出后 `alpha()` 零回归；FadeClearColor 回归锁是否真断言 fadethrough 分支。
- T2：renderBackground 分支是否真的"淡出只画旧图、淡入只画新图"；blend/alpha 状态是否恢复；
  是否与 CrossFade/FadeIn 分支互斥无冲突；清屏底色是否取到 color。
- T3：文档是否与实现一致、无夸大（明确背景层边界、恢复静默）；计数是否为实测值。
- 全局：core 无表现层字面、CMakeLists/test_main 未改、format_version 不变。

## 风险

- 本能力只作用于背景层，不遮上层元素；启动链场景上层为空故接近全屏纯色，真机验收确认。
- 包侧 `duration > autoDelayMs(500)` 会打断过渡，属配置约束，由真机清单注明；框架不改。
- SDL 绘制无法 host 测，靠 Switch 真机验收。
