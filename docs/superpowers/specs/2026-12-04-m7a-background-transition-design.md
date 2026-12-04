# M7a 背景过渡 — 设计文档

日期：2026-12-04
状态：待审查
前置：`main`（M6 已合并，合并提交 `6b4f2c3`）

## 1. 意图与 why

样例包首节点已经声明 `"transition": { "type": "crossfade", "durationMs": 400 }`，
解析器也把它读进了 `TransitionSpec`；但 M3 明定「背景 transition 不进快照、不做淡入」，
`VnView::renderBackground()` 至今只把 `background_asset_id` 静态铺满。于是作者写了过渡，
玩家看不到任何效果。

本里程碑只补这一块：**背景切换时的淡入 / crossfade**。桌面/Web 多平台后端、video、
立绘 motion、屏幕特效依然推迟（用户明确本轮「后端多平台不着急」）。

## 2. 目标 / 非目标 / 反目标

### 目标

1. 节点切换且背景 `assetId` 变化时，按作者声明的 `transition.type` / `durationMs`
   播放过渡；未声明 `transition` 或时长 <=0 时保持瞬切。
2. 支持 `crossfade`（新旧两图交叉淡化）与 `fade` / `fadein`（从底色淡入新图）；
   空 `assetId`（清屏）可淡出到底色。
3. 过渡逻辑放平台无关 header，由 `VnView` 持有并用 SDL alpha 绘制；host 可测时钟与类型解析。
4. 首节点即选项 / 结局也能触发过渡；读档恢复不重放过渡；保存菜单期间过渡时钟冻结。
5. 保持边界：`core` / `presentation` / `shell` 零平台头；`switch_backend.cpp` 仍是唯一
   include `<switch.h>` 的运行时文件；`main.cpp` 零 SDL/libnx/`sdmc:`。

### 非目标

- 桌面 / Web 平台后端（用户明确暂缓）。
- video 播放、`title_card` / `screen_effects` 绘制、立绘 motion 动画。
- 立绘 / CG 的淡入，背景以外的任何过渡。
- 把 `transition` 写进 `StagePresentation` 快照或存档。

### 反目标（做了反而算失败）

- 让 `text_speed` 改变过渡时长：`durationMs` 是作者写的绝对时间，必须按原始毫秒走。
- 读档时重新播放淡入：M4 已定恢复静默契约，读档应直接看到恢复后的画面。
- 每次正文换页都淡入一次：过渡只在**节点切换且背景 assetId 变化**时触发。

## 3. 约束（继承既有工程约定）

- C++11；`-fno-exceptions -fno-rtti`；错误用 bool/`Status` + 输出参数，不用异常。
- 容器用 `std::map` / `std::set` 保证确定性遍历。
- 不改 `tests/CMakeLists.txt`；新单测由 `tests/test_main.cpp` 直接 `#include`。
- `Stage` 的 cue / 输入语义不改；`StageInput` 不新增枚举。
- `content` 只接受 v3.1 契约字段；解析器不改，过渡信息从既有 `content().scene.background.transition` 读。

## 4. 方案与取舍（已定案）

### 4.1 范围 — A：只做背景过渡，M7 其余切片继续推迟

- A（采用）：本轮只做 `scene.background.transition` 的渲染；video、屏幕特效、立绘 motion、
  桌面/Web 后端均不在本轮。代价：M7 名义上仍未整体完成，但用户可尽快看到背景效果。
- B：把 M7 剩下的都一起做。代价：用户明确后端不急，范围翻倍且与本轮诉求不匹配。

### 4.2 状态归属 — A：header-only 纯逻辑 + VnView 持有，`transition` 留在 `content()`

- A（采用）：新增 `presentation/background_fade.h`（类型解析 + 时钟 + alpha 计算），
  `VnView` 持有一个 `BackgroundFade` 实例；触发时从 `mStage.content().scene.background.transition`
  一次性读取，不改 `StagePresentation`、不改存档格式。代价：快照不暴露过渡状态，
  宿主只能从 `content()` 取声明值（这与 M3 既有约定一致）。
- B：把 `TransitionSpec` 加进快照并做累积/恢复语义。代价：改契约面与恢复路径，
  但 Stage 本身不消费过渡，收益为零。

### 4.3 类型与时长 — A：两种类型，未知值瞬切，原始毫秒计时

- A（采用）：`crossfade` → 新旧双纹理交叉淡化；`fade` / `fadein` → 只画新图、alpha 递增
  （底色为 `render()` 既有的 `RGB(14,16,26)`，不是纯黑）；其它值（含空串）→ 瞬切并打日志。
  `durationMs <= 0` 也瞬切。`advance()` 收**原始**毫秒，不受 `text_speed` 倍率影响。
  代价：作者若写了拼错的类型只会瞬切，不会淡入——作者指南会写明取值。
- B：未知类型一律当 crossfade。代价：拼写错误被静默「纠正」，难以排查。

### 4.4 触发条件 — A：仅节点切换 + 背景 assetId 变化

- A（采用）：`syncNodeVisuals()` 只在节点 id 变化时读取本节点 `background`；
  若未声明 `background` 则保持当前背景、不触发；声明了但 `assetId` 与当前相同、或没有
  `transition`，则瞬切/保持。首节点（`load()`）按「从空 assetId 切换」处理，
  因此首节点声明了过渡会从底色淡入。代价：作者想给「同背景重播淡入」没有入口。
- B：每次节点声明背景都淡入。代价：连续同背景节点会闪一下，属于体验退化。

### 4.5 首帧检测 — A：独立视觉基线，两处同步，避开 NeedChoice/Ended 早退

- A（采用）：`VnView` 增加独立的 `mLastVisualNodeId`（与打字机的 `mLastNodeId/mLastPage` 分离）。
  `syncNodeVisuals(false)` 在 `update()` 中调用**两次**：一次在 `mStage.advanceTime()` 之后、
  所有早退分支之前（捕捉上一帧已经换节点的情况，选项/结局节点也覆盖）；
  一次在所有 `handle()` 分支之后（捕捉本帧 Advance 造成的同帧换节点）。
  `load()` 先清空视觉状态再强制调用 `syncNodeVisuals(true)`。基线相等时第二次调用自然空转。
  代价：多一个基线成员与一次幂等调用，但避免重演 M6 终审的
  「首节点 NeedChoice/Ended 正文全空」同类 bug，也不会晚一帧才起过渡。
- B：复用打字机的 `(node_id,page)` 变化检测，或只在早退前同步一次。代价：前者让选项/结局节点的
  过渡永不触发，后者让同帧换节点先静态显示一帧再起过渡。

### 4.6 读档抑制 — A：`VnView::onAfterRestore(const StepResult&)` 单入口

- A（采用）：`VnView` 新增 `bool onAfterRestore(const StepResult &step)`，内部**先**调
  `mStage.onAfterRestore(step)`，成功后依次 `mFade.reset()`、把 `mBackgroundAssetId` 对齐到
  `mStage.presentation().background_asset_id`、把 `mLastVisualNodeId` 对齐当前节点、
  再调用既有 `revealAllText()`。这样「Stage 先切到恢复节点，再全显/抑制过渡」的顺序由方法自身
  保证，不依赖调用方写对；M6 的 R6 约束不破坏。`main.cpp` 把
  `ready = view.stage().onAfterRestore(step);` 与 `view.revealAllText();` 合并为
  `ready = view.onAfterRestore(step);`，失败文案仍用 `view.lastError()`。
  代价：VnView 多一个公开方法，`main` 的恢复路径有两行合并为一行。
- B：无参 `onAfterRestore()` 依赖 main 先调 Stage 版本。代价：顺序靠约定而非结构保证，
  后续维护者容易调换两行导致全显落在旧页（M6 终审已踩过同类坑）。
- C：在 `revealAllText()` 内部顺手取消过渡。代价：玩家按 A 全显正文时也会杀掉正在播放的
  过渡，两个不相关行为被耦合。

### 4.7 绘制与时钟 — A：双纹理 alpha + 显式 blend，raw ms 推进，存档菜单自然冻结

- A（采用）：`render()` 先清底色，再由 `renderBackground()` 在过渡期绘制：
  crossfade 先画 from 纹理 alpha=`255-a`，再画当前纹理 alpha=`a`；fade 只画当前纹理
  alpha=`a`。alpha 线性、`long long` 中间计算，钳制 0..255。
  **关键**：`assets.cpp:5` 的 `IMG_LoadTexture` 不设 blend，纹理默认是 `SDL_BLENDMODE_NONE`，
  只改 alpha mod 不会混合。过渡层必须显式 `SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND)`，
  绘制后恢复该纹理原有的 blend mode 与 alpha mod（用 `SDL_GetTextureBlendMode` /
  `SDL_GetTextureAlphaMod` 保存，不必假定 255）。from/to 都复用既有 `textureForAsset()`
  缓存与负缓存，加载失败就跳过该层（底色兜底）。保存菜单期间 `VnView::update()` 不被调用，
  时钟自然冻结。代价：过渡期每帧两次 blend/alpha 设置与恢复，开销可忽略。
- B：在 `loadTexture()` 里全局设 `SDL_BLENDMODE_BLEND`。代价：改变所有静态图的既有绘制语义，
  且立绘 dimmed 复用同一纹理，容易互相污染。

## 5. 详细设计

### 5.1 纯逻辑（`source/presentation/background_fade.h`，新增 header-only）

```cpp
namespace presentation {

enum class FadeKind { None, FadeIn, CrossFade };
inline FadeKind parseFadeKind(const std::string &type);
// "crossfade" -> CrossFade；"fade" / "fadein" -> FadeIn；其它 -> None

// 触发决策也放纯函数，host 可测；与类型/时长无关（None/<=0 由 begin 内部消化）
inline bool shouldStartFade(const std::string &prev_asset,
                            const std::string &next_asset,
                            bool transition_present) {
    return transition_present && next_asset != prev_asset;
}

class BackgroundFade {
public:
    void begin(FadeKind kind, int duration_ms); // 重启：清零 elapsed
    void advance(int raw_ms);                   // 负 ms 钳 0；累计钳到 duration
    void reset();                               // 立即结束，render 走静态背景
    int alpha() const;                          // 0..255，linear
    int durationMs() const;
    FadeKind kind() const;
    bool active() const;                        // kind!=None && duration>0 && elapsed<duration
private:
    FadeKind kind_ = FadeKind::None;
    int duration_ms_ = 0;
    int elapsed_ms_ = 0;
};

}  // namespace presentation
```

`alpha()` 用 `static_cast<int>((static_cast<long long>(elapsed_ms_) * 255) / duration_ms_)`
并钳制 0..255；`duration_ms_ <= 0` 时返回 255。`active()` 为 false 时 `renderBackground()`
只画静态背景。

### 5.2 VnView（`source/vnview.h/.cpp`）

新增成员：

```cpp
presentation::BackgroundFade mFade;
std::string mFadeFromAssetId;
std::string mLastVisualNodeId;
std::string mBackgroundAssetId;
```

新增私有方法 `void syncNodeVisuals(bool force)`：

1. `node = mStage.nodeId()`；`!force && node == mLastVisualNodeId` → 直接返回。
2. 更新 `mLastVisualNodeId = node`。
3. `content().scene.background.present == false` → 返回（保持当前背景，不触发）。
4. `next = asset_id`；`prev = mBackgroundAssetId`；立即把 `mBackgroundAssetId = next`。
5. `shouldStartFade(prev, next, transition.present) == false` → `mFade.reset()`，返回。
6. `kind = parseFadeKind(transition.type)`；`mFadeFromAssetId = prev`；
   `mFade.begin(kind, transition.duration_ms)`（None/<=0 时内部自然不激活）。

调用点：

- `load()`：成功装载后先清空视觉状态（`mFade.reset()`、`mFadeFromAssetId.clear()`、
  `mBackgroundAssetId.clear()`、`mLastVisualNodeId.clear()`，避免重复 load 沿用旧状态），
  再走既有打字机基线与 `revealAllText()`，最后调用 `syncNodeVisuals(true)`。
- `update()`：`mStage.advanceTime(scaled)` 之后、终态/取消/选项早退之前调用
  `syncNodeVisuals(false)`，**紧接着** `mFade.advance(ms)`（原始毫秒），保证选项/终态画面里
  过渡仍继续；再在**所有 `handle()` 分支之后**（打字机换页检测附近）调用一次
  `syncNodeVisuals(false)`，仅用于同帧换节点立刻起过渡。本帧只推进一次时钟，
  不得在第二次同步后再 `advance`。两次同步幂等。
- 新增 `bool onAfterRestore(const StepResult &step)`：先 `mStage.onAfterRestore(step)`，
  失败直接返回 false；成功后 `mFade.reset()` → `mFadeFromAssetId.clear()` →
  对齐 `mBackgroundAssetId = mStage.presentation().background_asset_id` →
  对齐 `mLastVisualNodeId = mStage.nodeId()` → `revealAllText()` → 返回 true。

`renderBackground()` 按 §4.7 绘制；不改 `render()` 的清底色与其它绘制顺序。
blend/alpha 保存与恢复写成小 helper（如 `drawWithAlpha(tex, alpha)`），避免两处复制粘贴。

### 5.3 main 恢复路径（`source/main.cpp`）

`main.cpp:312` 附近：`ready = view.stage().onAfterRestore(step);` 与后面的
`view.revealAllText();` 合并为 `ready = view.onAfterRestore(step);`；失败文案仍取
`view.lastError()`。注释同步说明「Step 之后由 VnView 统一完成 Stage 恢复、全显与过渡抑制」。
其余恢复顺序 `attach → LoadSlotSave → StepUntilSuspendOrEnd → VnView::onAfterRestore` 不变。

### 5.4 文档与样例

- 作者指南 §4.1 补：背景 `transition.type` 取值（`crossfade` / `fade` / `fadein`）、
  `durationMs` 为绝对毫秒、空 `assetId` 表示淡出到底色、未知类型瞬切。
- §12.4 的「淡入 / 背景 transition」行改为已交付。
- §14「仍未交付」移除淡入 / 背景 transition，保留 video、桌面/Web 后端、立绘 motion。
- 样例包无需改：`SMP_01` 已声明 `crossfade/400ms`，可直接真机验证。

## 6. 验证计划

### 6.1 Host 单测（`tests/build/core_tests.exe`，206 → 216）

新增 `tests/test_background_fade.cpp`（由 `test_main.cpp` 直接 `#include`，无 helper 依赖），10 例：

1. `fade_kind_crossfade_and_fadein_parse`
2. `fade_kind_unknown_and_empty_are_none`
3. `fade_should_start_only_on_changed_asset_with_transition`（同 assetId / 无 transition 不触发）
4. `fade_should_start_on_empty_prev`（首节点从空 assetId 淡入）
5. `fade_zero_duration_is_instant`
6. `fade_alpha_advances_linearly`（400ms / 200ms → 127）
7. `fade_negative_and_excess_ms_clamp`
8. `fade_advance_is_raw_ms`（两次 100 == 一次 200）
9. `fade_reset_cancels`
10. `fade_begin_restarts_elapsed`

回归：既有 206 例全绿，尤其 `vnview_injected_callbacks_shape` 与恢复相关 Stage 用例。
SDL 侧的 blend/alpha 与触发接线无法 host 验证：靠 VnView 签名/调用点 grep + Switch 编译 +
§6.3 真机清单兜底；实施者须在报告中如实列出未能验证的部分。

### 6.2 Switch 构建

沿用 M4–M6 配方：
`make` → `make clean && make ROMFS=examples/sample_gamepack` → `make clean && make`，
三次 EXIT=0，`romfs/` 仅 `.gitkeep`。

### 6.3 无法 host 验证的部分（需用户真机确认）

- 视觉：首节点 crossfade 是否柔和、空 assetId 是否淡出到底色、未知类型是否瞬切。
- 读档后不得重放淡入；保存菜单停留不消耗过渡时间。

## 7. 已知推迟项（非本里程碑）

video / `title_card` / `screen_effects` / 立绘 motion / 桌面与 Web 后端；
立绘与 CG 的过渡；过渡缓动曲线（本轮线性）。

## 8. 留给实施者的决定（本设计已定案，附代价）

1. 只做背景过渡 — 代价：M7 仍未整体完成。
2. 状态放 header-only 纯逻辑，transition 留 `content()` — 代价：快照不暴露过渡。
3. 支持 crossfade / fade(fadein)，未知瞬切，原始毫秒 — 代价：拼错类型只瞬切。
4. 仅在节点切换且 assetId 变化时触发，首节点从底色淡入 — 代价：同背景无法重播淡入。
5. 独立 `mLastVisualNodeId`，早退前后两次同步 — 代价：多一个基线成员与一次幂等调用。
6. `VnView::onAfterRestore(step)` 单入口内含 Stage 恢复、全显与过渡抑制 — 代价：一个公开方法 + 一处调用合并。
7. 双纹理 alpha + 显式 blend/恢复，raw ms 推进，存档菜单冻结 — 代价：过渡期每帧两次 blend/alpha 设置与恢复。
8. 触发决策纯函数化并补 2 个 host 用例 — 代价：测试数 206→216 而非 214。
