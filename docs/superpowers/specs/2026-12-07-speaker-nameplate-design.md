# 说话人名牌显示能力设计（2026-12-07）

## 1. 背景与归属

序章包 `story.graph.json` 中 675 个对白节点带 `dialogue.speaker`，共 9 种取值，
保留原作完整显示形式（如 `【青木　直人】`、`【青木　ゆかり】`）。

取证结论：

| 环节 | 状态 | 证据 |
|---|---|---|
| 图表数据 | 已就绪 | 675 节点 / 9 取值；`sample_zh.ttf` 覆盖全部 36 个相关字符 |
| 内容解析 | 已就绪 | `content.h:153-154` 定义 `speaker`/`speaker_id`，`:621-622` 解析 |
| 渲染 | 缺失 | `vnview.cpp:654-677` 的 `renderBody()` 只消费 `boundDisplayLines()` |
| 布局配置 | 缺失 | `dialogue_box.h` 无名牌矩形 / 文字起点字段 |
| 设计范围 | 已排除 | `2026-12-06-dialogue-box-design.md:57`「不渲染说话人姓名」 |

**归属：框架能力缺失，非包侧配置问题。** 配置层没有可写字段，包侧无法通过改配置解决。
本轮补齐该能力；不改变上一轮「对话框全局配置」的结论。

## 2. 范围与裁决

用户选定方案 2：**独立名牌框**（与正文区分，不挤压正文分页）。

已作出的裁决（及理由）：

1. **配置位置**：`manifest.dialogue_box.nameplate`，作为对话框对象的子对象。
   理由：名牌语义依附对话框；与原作「名牌贴在对话框上方」一致；避免顶层散落两个布局对象。
2. **字符串原样绘制**：保留 `【】` 与全角空格，不在框架内剥离或改写。
   理由：延续「框架不承载游戏内部数据与展示逻辑」的平台化裁决；清洗属于包侧职责。
3. **字号沿用全局 `mFont`**：不新增逐次字号切换。
   理由：现有绘制链只有一个字体句柄，字号切换需每帧 save/restore，复杂度与收益不匹配；
   如有字号差异需求，后续单独立项。
4. **文字左对齐**：从 `text_rect` 起点绘制，不做居中。
   理由：与 `renderBody()` 一致，位置完全由包侧通过 `text_rect` 控制，可预测。
5. **缺省不画**：未配置 `nameplate` 时行为与当前完全一致（675 个 speaker 仍不可见）。
   理由：与对话框「未配置走旧布局」的一致性；不强制改变现有包观感。
6. **不变项**：`format_version=1`、`content` 契约、core、存档格式、既有对话框行为均不改。

## 3. 配置契约

在 `manifest.dialogue_box` 下新增 `nameplate` 对象。以下数值为**占位示例**，
非原作实测坐标（原作名牌位置尚无一手证据，需真机调参）：

```json
"dialogue_box": {
  "...": "...(既有字段不变)",
  "nameplate": {
    "rect": [0.12, 0.72, 0.30, 0.043],
    "text_rect": [0.145, 0.723, 0.27, 0.035],
    "color": "rgb(18,26,74)",
    "opacity": 0.667,
    "text_color": "rgb(234,238,248)"
  }
}
```

| 字段 | 类型 | 必填 | 语义 |
|---|---|---|---|
| `rect` | `[x,y,w,h]` 归一化 0..1 | 是 | 名牌框体屏幕矩形；相对 1280×720 |
| `text_rect` | `[x,y,w,h]` 归一化 0..1 | 否 | 文字起点与可用区；缺失时从 `rect` 内缩 12×6 像素推导 |
| `color` | 颜色字符串 | 否 | 框体填充色；缺省沿用 `dialogue_box.color` |
| `opacity` | number 0..1 | 否 | 框体透明度；缺省沿用 `dialogue_box.opacity` |
| `text_color` | 颜色字符串 | 否 | 文字色；缺省 `{234,238,248}`（与正文同色） |

坐标一律归一化 0..1 且四项有限；`w`/`h` 必须为正。

## 4. 数据模型与换算

`manifest/manifest.h` 新增：

```cpp
struct NameplateManifest {
    bool present = false;
    double x = 0.0, y = 0.0, w = 0.0, h = 0.0;
    double text_x = 0.0, text_y = 0.0, text_w = 0.0, text_h = 0.0;
    bool text_rect_present = false;
    std::string color;         // 空串表示沿用对话框色
    std::string text_color;    // 空串表示用正文色
    double opacity = -1.0;     // 负数表示未声明，沿用对话框 opacity
};
```

`DialogueBoxManifest` 增加 `NameplateManifest nameplate;`。

`source/presentation/dialogue_box.h` 新增：

```cpp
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

换算规则全部复用 `dialogue_box_detail` 的 `validQuad` / `mapToScreen` / `clampToInt`：

- `rect` 缺失或非法（含越界 0..1、非有限、非正宽高）→ 返回全 0 布局，`enabled=false`。
- `text_rect` 声明后非法 → **只禁用名牌**（不影响对话框）。
- 映射后 `text_w<=0 || text_h<=0` → 禁用名牌。
- `color` / `text_color` 解析失败或空串 → 回退到父对话框色 / 正文色，不禁用。
- `opacity` 非有限或越界 → 钳到 0..1；未声明时取父对话框 `alpha/255.0`。

## 5. 渲染

`VnView` 新增成员 `presentation::NameplateLayout mNameplate;`，构造时与 `mDialogueBox`
一同从所选包 manifest 换算；所有重建路径（`load` / `onAfterRestore` / `load:N` 重启）
沿用现有对话框布局的持有方式，不重新从 Stage 快照取值。

`render()` 绘制顺序调整为：

```
背景 → CG → 立绘 → renderDialogueBox() → renderNameplate() → renderBody() → renderChoices() → ...
```

`renderNameplate()` 行为：

1. 早退条件（按顺序，早于任何绘制状态改动）：
   - `!mNameplate.enabled`；
   - `mStage.content().dialogue.speaker.empty()`（旁白节点不画空名牌）；
   - `mStage.kind()` 为 `Error` / `Ended`（与 `renderDialogueBox()` 的 gate 口径对齐）。
2. 保存 / 恢复 `SDL_RenderDrawBlendMode` 与 `SDL_RenderDrawColor`，与
   `renderDialogueBox()` 相同的状态 hygiene；用 `SDL_BLENDMODE_BLEND` 画半透明框。
3. `SDL_RenderFillRect` 画框；`drawText(mRen, mFont, speaker.c_str(), text_x, text_y, text_color)` 画名字。
4. 不做折行、不裁剪：9 种取值最长 6 个字符，且字体全覆盖；若未来超长由包侧调整 `text_rect`。

## 6. 测试计划

host 单测（由 `tests/test_main.cpp` 直接 `#include`，不改 `tests/CMakeLists.txt`）：

- `test_nameplate.cpp`：
  - manifest 解析：合法配置各字段、缺省字段、`nameplate` 缺失、rect/text_rect 非法、
    越界 0..1、`opacity` 越界 / 非有限、`color` 非法字符串回退。
  - `BuildNameplateLayout`：精确像素换算（含原作坐标示例）、`text_rect` 缺失内缩推导、
    `text_rect` 非法只禁用名牌且不影响父布局、映射后零尺寸禁用、颜色/opacity 继承父布局。
- `test_vnview_contract.cpp` 增源码形状断言：
  - `render()` 中 `renderNameplate()` 调用位于 `renderDialogueBox()` 与 `renderBody()` 之间；
  - `renderNameplate()` 中读取 `dialogue.speaker`，且在绘制前有 speaker 非空 gate；
  - 保存 / 恢复 blend 与 draw color；
  - `main.cpp` 构造 VnView 时传入 manifest 的 `dialogue_box.nameplate`。

TDD：先写失败用例（RED），再实现至 GREEN；记录命令与输出。

## 7. 验证

- host 全量（预期在现有 438 基础上增加）。
- Switch `make clean && make` EXIT=0。
- `git diff --check` 无输出。
- 真机验收清单新增 §7b 项：配置 `nameplate` 后，带 speaker 的节点在名牌框内显示角色名，
  旁白节点不出现空名牌；名牌不遮挡正文；NeedChoice 节点名牌与选项面板不互相遮挡。

## 8. 已知限制

- 字号固定为全局字体，名牌与正文同字号；如需差异化字号须另立需求。
- 名牌文字不做折行/省略；超长名字会溢出 `text_rect`，须由包侧控制数据或放大矩形。
- 原作名牌的精确屏幕坐标尚未取得一手证据；本设计只开放可调字段，具体数值由包侧按真机调参。
