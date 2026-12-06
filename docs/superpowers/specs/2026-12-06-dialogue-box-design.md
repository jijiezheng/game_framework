# 对话框布局配置（全局 manifest）设计

日期：2026-12-06
状态：待用户确认

## 意图

当前框架把正文起点写死在 `y=96`，且没有对话框框体渲染，导致游戏文本出现在画面顶部、没有底框。用户要求先开放框架能力，再由包侧填配置复刻原作。

原作依据（`H:/code/rea/smjre/render.py:143-169`）：画布 1024×768；框体 `(125,585)-(890,755)`，填充 `RGBA(18,26,74,170)`；文字起点 `(148,606)`；行高 37。换算到框架 1280×720 后，框体与文字区均用归一化坐标表达。

## 决策

用户选择**全局 manifest 配置**：整包一套对话框布局，不引入逐节点覆盖。理由：原作全篇使用同一框体；改动范围最小，能立即调参。逐节点覆盖会要求 Stage 在每次 step 后重排分页，复杂度显著上升，本轮不做。

## 方案比较

1. **全局 manifest（选中）**：`manifest.dialogue_box` 一次声明框体、填充、文字区、行高。VnView 构造 Stage 时直接采用。优点：改动小、行为确定、无动态重排；缺点：不能逐节点关闭或覆盖。
2. **逐节点 content**：`content.dialogue.box` 按节点控制。优点灵活；缺点需要 Stage 动态 `setLayout()` 并在恢复路径保持行游标一致，工作量和回归面明显更大。
3. **贴图叠加层**：通用任意 UI 图层。超出当前需求，不采用。

## 配置形状

新增 manifest 可选对象 `dialogue_box`：

```json
"dialogue_box": {
  "rect": [0.1220703125, 0.76171875, 0.74609375, 0.2213541667],
  "color": "rgb(18,26,74)",
  "opacity": 0.667,
  "text_rect": [0.14453125, 0.7890625, 0.724609375, 0.1940104167],
  "line_height": 35,
  "choice_lines": 2
}
```

- `rect`：`[x,y,w,h]`，归一化 0..1，相对 1280×720；四项必须有限且落在 0..1，`w`/`h` 必须为正。缺失或非法 → `dialogue_box` 整项视为未声明。
- `color`：字符串，复用 `presentation::ParseColor` 支持的 `#RRGGBB` / `rgb(r,g,b)`；非法或缺失 → 使用框架固定深蓝 `(14,16,26)`。
- `opacity`：0..1，越界钳位；缺失默认 `1.0`。
- `text_rect`：同上格式；缺失时由 `rect` 内缩 24×16 像素推导。非法时 `dialogue_box` 整项视为未声明。
- `line_height`：像素，整数 8..96；缺失默认 `40`。
- `choice_lines`：NeedChoice 节点正文行数，整数 1..14；缺失默认 `min(body_lines, 2)`。

`format_version` 保持 `1`；未知字段继续忽略。`dialogue_box` 属于 manifest（包级展示配置），不进入 `content` 契约。

## 行为

- `VnView` 启动时按 `dialogue_box` 生成 `StageLayout(text_width, body_lines, choice_body_lines)`；`body_lines = max(1, floor(text_rect.h * 720 / line_height))`。
- 绘制顺序维持：背景 → CG → 立绘 → **对话框填充** → 正文 → 选项。框体覆盖立绘底部，符合原作。
- 仅当当前节点 `dialogue.text` 非空时绘制框体；LOGO / 菜单等无正文节点不出现框。
- 正文起点改为 `text_rect` 左上圆整坐标，行距为 `line_height`；页大小仍由 Stage 唯一提供。
- 未声明或配置非法时完全走旧路径：起点 `(70,96)`、宽 1140、行高 40、14 行 / 选项 5 行，保证既有包逐像素不变。

## 非目标

- 不做逐节点开关/覆盖。
- 不渲染说话人姓名（本轮只解决正文与底框）。
- 不新增贴图框资源字段（原作是纯色填充）。
- 不改 core / 内容契约 / 存档 / format_version。

## 验证计划

- manifest 解析单测：合法配置落字段；缺失/非法时禁用；opacity 钳位；行高范围。
- 纯逻辑单测：归一化矩形 → 1280×720 屏幕矩形；`body_lines` / `choice_lines` 推导；缺省推导。
- Stage 单测：自定义 `StageLayout` 下折行与分页正确。
- host 全量测试 + Switch clean build。
- 文档同步：framework-game-contract、galgame-authoring-guide、switch-verification-checklist、HANDOFF。

## builder 已定调用

- 颜色解析若直接复用 `presentation::ParseColor` 会令 manifest 反向依赖表现层；因此 manifest 只保存颜色字符串与数值，VnView 侧转换为 SDL 颜色。
- 框体不提供 `assetId`：原作实测为纯色填充，贴图框属于另一里程碑。
