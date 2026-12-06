# 淡出到纯色再淡入（FadeThrough）设计稿

> 2026-12-06。用户提供一手观感证据：原作 LOGO → TITLE01 是「先平滑淡出为白屏，
> 再平滑淡入 TITLE01」，两段均渐变；当前框架把这段做成 `screenEffects` 白闪
> （alpha 单向递增到全白后出队即消失），观感为闪现，不符。
>
> 本轮目标：新增框架能力 `FadeThrough`，让一次背景切换能「旧图 → 纯色 → 新图」
> 两段平滑过渡。用户已选方案 B（改框架），不采用包侧 `transition.color` 的近似方案。

## 1. 背景与根因

- 框架现有三种过渡（`background_fade.h:8`）：`None`/`FadeIn`/`CrossFade`。
  - `FadeIn`：从底色淡入新图，只画新图 alpha 0→255（`vnview.cpp:459-473`）。
  - `CrossFade`：旧图 255-a + 新图 a 交叉，不经过纯色。
  - 均无法表达「画面先整体变白、再从白变出新图」。
- `screenEffects` flash 是单向递增（`screen_flash.h:131-143`）：白覆盖层 alpha
  0→255，到时长出队后瞬间消失、露出底图（`vnview.cpp:670-692`）。这是「渐白→
  瞬切」，不是两段渐变，故观感为闪现。
- 用户已确认原作是两段平滑过渡，要求框架表达。

## 2. 目标 / 非目标

**目标**
1. 新增 `transition.type = "fadethrough"`：一次节点切换内，前半段旧图淡出到
   `color` 指定纯色，后半段从该纯色淡入新图，两段连续、无瞬切帧。
2. 纯色由 `color` 指定（如 `#FFFFFF`）；**缺省 / 非法 / 非字符串一律回退框架固定底色
   `RGB(14,16,26)`**，与 F1 底色规则一致（无"默认白色"语义）。
3. 保持所有既有约束：core 零污染、平台无关纯逻辑下沉、恢复静默、既有包行为不变。

**非目标**
- 不改包侧配置（用户后续自行改 `build_boot_gamepack.py`）。
- 不改 `screenEffects` flash 的语义（它仍表达「瞬时闪光」，用于其它效果）。
- 不引入新资源、不改图结构、不改 `format_version`、不动存档。

## 3. 语义定义

`FadeThrough` 用**单个 duration** 表示两段总时长，前后各占一半。
过渡只作用于**背景层**（与 FadeIn/CrossFade 一致，`vnview.cpp:394-404` 之后仍绘制
CG / 立绘 / 正文 / 选项 / HUD）；在启动链 LOGO→TITLE01 场景下这些上层元素均为空
（HUD 仅左上角调试节点号），故视觉上接近全屏纯色。

| 阶段 | elapsed | 背景层绘制 |
|---|---|---|
| 前半（淡出） | `[0, half)`，`half = duration/2` | 旧图 `from` alpha 从 255 线性降到 >0；底色为 `color` 纯色 → 背景平滑变纯色 |
| 后半（淡入） | `[half, duration]` | 新图 `asset_id` alpha 从 0 线性升到 255；底色同为 `color` → 背景从纯色平滑出新图 |

- 中点 `half`：旧图已出队不再绘制、新图 alpha=0，**背景层为纯色**，是两段衔接帧。
  上层元素（正文 / HUD）不受过渡影响，仍绘制——这是背景 transition 的既有边界，
  不是缺陷。
- `duration <= 0`：瞬切（与既有类型一致）。
- `duration == 1`：前半为空，全程走淡入（该分支无除法，不存在除零）。
- 奇数 duration：前半取 `duration/2` 向下取整，后半取 `duration - duration/2`，
  两段分母均 ≥1，总时长精确等于 duration，无丢帧/除零。
- `color` 复用 `TransitionSpec.color`（`content.h:23`），不新增字段。

## 4. 各层改动

### 4.1 `source/presentation/background_fade.h`（纯逻辑，无平台头）

- `FadeKind` 增枚举值 `FadeThrough`。
- `parseFadeKind` 接受字面 `"fadethrough"`（严格小写匹配，与既有 `crossfade`/`fadein` 风格一致）。
- `BackgroundFade` 增两个只读查询，供渲染层判定当前段与 alpha：
  - `bool isThroughOutPhase() const`：仅 FadeThrough 且 `duration_ms_>1` 且
    `elapsed_ms_ < duration_ms_/2` 为真（duration≤1 时恒 false，前半为空）。
  - `int throughAlpha() const`：返回当前段的绘制 alpha，全程用 `long long` 中间量
    防溢出，并复用抽出的 `clampAlpha(long long)`：
    - 非 FadeThrough 或 duration<=0：返回 `alpha()`（255 或既有语义）。
    - `duration==1`：`clampAlpha(elapsed*255)`（纯淡入，该分支无除法）。
    - 淡出段（`elapsed<half`）：`clampAlpha(255 - elapsed*255/half)`（255→>0）。
    - 淡入段：`clampAlpha((elapsed-half)*255/(duration-half))`（0→255）。
    - 先判 phase 再除，`half>=1`、`duration-half>=1`，无除零。
  - 抽 `clampAlpha(long long)` 到文件内私有 helper，既有 `alpha()` 改为调用它，
    避免钳位逻辑重复。
- 不改 `begin/advance/reset/active/durationMs/kind` 的既有语义：`active()` 仍需
  `duration>0 && elapsed<duration`，FadeThrough 自然复用。

### 4.2 `source/presentation/content.h`（解析）

- 无字段新增：`TransitionSpec.color` 已解析 `transition.color`（`content.h:242`）。
- `parseFadeKind` 的正确性由 `background_fade.h` 保证，解析层不改。

### 4.3 `source/presentation/screen_flash.h`（清屏底色）

- `FadeClearColor(type, color)`（`screen_flash.h:269-275`）：当前只对 CrossFade
  固定底色、其它用配置色。**FadeThrough 必须用配置色**（纯色就是 `color`），
  现有 `else` 分支已覆盖，无需改动；补测试锁定该行为即可。

### 4.4 `source/vnview.cpp`（渲染层，唯一平台相关改动）

- `renderBackground()`（`vnview.cpp:457-480`）增 FadeThrough 分支：
  - 淡出段（`isThroughOutPhase()`）：画 `from` 纹理（`mFadeFromAssetId`）alpha =
    `throughAlpha()`，不画新图；清屏底色由 `render()` 开头按 `FadeClearColor` 设为
    `color`，故旧图渐隐后露出纯色。
  - 淡入段：画新图 alpha = `throughAlpha()`，不画旧图；底色同为纯色。
  - 沿用 `drawWithAlpha` 保证 blend mode/alpha mod 恢复（`vnview.cpp:443-455`）。
- `render()` 清屏（`vnview.cpp:378-385`）：FadeClearColor 已覆盖 FadeThrough，不改。
- `syncNodeVisuals()`（`vnview.cpp:358-378`）：`shouldStartFade` 与 `parseFadeKind`
  已覆盖新类型，`mFadeFromAssetId=prev` 照常赋值，不改装配逻辑。
- 恢复静默：`onAfterRestore()`（`vnview.cpp:288-300`）已 `mFade.reset()` +
  `mFadeFromAssetId.clear()` + `mBackgroundAssetId` 设为当前节点，FadeThrough 自然
  不重放，不改。

### 4.5 文档

- `docs/galgame-authoring-guide.md`：**§359/§361**（transition 说明与 type 取值）、
  **§862**（能力总表）、§13.9.1/§13.9.2：补 `fadethrough` 语义、示例、两段各占一半、
  `color` 缺省/非法回退、背景层边界（上层元素不受影响）。
- `docs/framework-game-contract.md`：解析契约表补 `fadethrough` 字面与容错。
- `docs/switch-verification-checklist.md`：**§112（7a.12）** 补 `fadethrough` 验收、
  新增 7a.15（LOGO→TITLE01 两段渐变、无瞬切帧、恢复静默）。
- **计数同步**：作者指南 §873 与真机清单 §4/§180 的 `247/247` 是 M3 时期历史数字，
  T3 必须实测 host 全量（写作时 373，实施后含新增用例会更多）并把三处统一更新为
  实测值，不得保留过期数字。

## 5. 不变量（可测）

1. `parseFadeKind("fadethrough") == FadeThrough`；未知/空/大小写不符 → None。
2. FadeThrough `active()` 在 `0<=elapsed<duration` 为真，`elapsed>=duration` 为假；
   duration<=0 时 `alpha()==255` 且不 active（瞬切）。
3. 淡出段 alpha 从 255 单调降到 >0（首帧 255、中点前 >0）；淡入段从 0 单调升到 255。
4. 两段衔接处**背景层**为纯色：中点前末帧旧图 alpha 接近 0，中点后新图 alpha=0；
   上层元素不参与过渡（真机验收）。
5. 奇数 duration 两段总时长精确等于 duration（前半 floor、后半 ceil）；
   `duration=1` 前半为空、不除零；超大 duration（含 INT_MAX）用 long long 不溢出。
6. alpha 全程钳在 `[0,255]`，负 elapsed/超长 advance 不溢出。
7. `FadeClearColor("fadethrough", "#FFFFFF")` 返回白；非法色回退 `(14,16,26)`；
   与 CrossFade 固定底色互不影响。
8. FadeThrough `reset()` 后 `isThroughOutPhase()==false`、`throughAlpha()==255`
   （完整显示）；走 `VnView::onAfterRestore` 后同样不重放过渡（真机验收）。
9. 既有 FadeIn/CrossFade/None 行为零回归（存量测试全过）。

## 6. 测试策略

- 不变量 1-6、8 的纯逻辑测试（`FadeKind` 解析、`throughAlpha` 各段/边界/`FadeClearColor`
  的 fadethrough 分支）追加到 **`tests/test_background_fade.cpp`** 与
  **`tests/test_screen_flash.cpp`**（FadeClearColor 测试已在此文件 `:437-442`，
  已在 `test_main.cpp` 接线，无需新增接线）。两文件分属不同任务所有者（见下）。
- SDL 绘制（旧图/新图的实际 alpha 叠加、背景层纯色衔接帧）无法 host 测，由 Switch
  真机验收清单覆盖不变量 4/7。
- 存量测试零回归（审查时确认当前数量；设计稿写作时为 373）。

## 7. 任务切片与依赖

| 任务 | 内容 | 文件所有权 | 依赖 |
|---|---|---|---|
| T1 纯逻辑 | `FadeKind::FadeThrough` + parse + 两查询 + clampAlpha 抽出 + 不变量 1-6/8 单测（含 duration=1/2/3/INT_MAX 各一条断言） | `background_fade.h`、`test_background_fade.cpp`、`test_screen_flash.cpp`（三文件由 T1 独占，后者仅追加 FadeClearColor 的 fadethrough 断言） | 无 |
| T2 渲染层 | `renderBackground` FadeThrough 分支（只改此分支，不改清屏逻辑） | `vnview.cpp` | T1 |
| T3 文档 | 作者指南 §359/361/862/13.9、契约、真机清单 §112/7a.15/§4/§180 | 三份 docs | T2 |

依赖：T1 → T2 → T3，严格串行；T1 独占两个测试文件所有权，无并行冲突；任何任务不得改 `test_main.cpp`。

## 8. 风险与取舍

- **与 timed 自动推进的时序**：`STITLE_INIT` 是 timed 节点、`autoDelayMs=500`，
  `mFade.advance(ms)`（`vnview.cpp:156`）与 timed 累计（`vnview.cpp:228`）共用原始 ms。
  若 FadeThrough duration 大于 500ms，节点可能在过渡未完成时自动推进。此为包侧
  配置约束（duration 需 ≤ autoDelayMs），不是框架缺陷；真机清单注明。
- **纯色衔接帧的观感**：中点一帧为纯色（两图 alpha 均为 0），若 duration 过短
  会显得仍像闪现；包侧应给足时长（建议 ≥ 400ms），真机验收确认。
- **不覆盖 flash**：`screenEffects` flash 语义不变；本能力是 background transition
  的新类型，两者作用于不同字段，可共存但本轮包侧会移除 STITLE_INIT 的 flash。
- **恢复静默**：由既有 reset 路径保证，不新增状态标志。

## 9. 审查要点（供独立审查）

1. `throughAlpha` 两段公式在 duration=1/2/3 等极小值与奇数下的正确性、整数溢出安全。
2. `isThroughOutPhase` 在中点的归属（前半含不含中点）与衔接帧是否为纯色一致。
3. `renderBackground` 分支是否完整覆盖"淡出只画旧图、淡入只画新图"，blend 状态是否恢复。
4. 是否与既有 FadeIn/CrossFade 分支冲突，是否破坏 `mFadeFromAssetId` 语义。
5. 文档是否如实描述"两段各占一半"与恢复静默，是否夸大。
