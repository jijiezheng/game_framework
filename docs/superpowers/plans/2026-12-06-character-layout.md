# 立绘分层定位与缩放实施计划

> 对应设计稿：`docs/superpowers/specs/2026-12-06-character-layout-design.md`。
> 策略：TDD，每任务先写测试（红）→ 最小实现（绿）→ review；逐任务提交，
> 全部分支终审后 host 全量 + Switch clean build，再 merge / push。

## T1 纯逻辑 `character_layout.h`（无 SDL 依赖）
- 先写 `tests/test_character_layout.cpp`：
  - anchor 9 值精确分数、未知/大小写回退；
  - `layerRect` 各锚点精确坐标、scale 钳位、非法输入返回 0 矩形、
    `long long` 大数不溢出、负坐标保留；
  - `characterLess` 先 z 后 slot 的确定性。
- 实现 `source/presentation/character_layout.h`：`Rect`、`anchorPoint`、
  `layerRect`、`characterLess`；零平台头。
- `test_main.cpp` include 新测试文件（仅此一处接线）。
- Review 点：几何公式与设计稿 §3.4 一致；无 `static_cast<int>(double)` 裸转。

## T2 解析器扩展 `content.h`
- 先写 `tests/test_character_content.cpp`：
  - 新字段完整解析；缺省/非法/NaN/超大数；`layers` 非数组跳过；
  - `transform_present` 只在有效声明时置 true；旧结构包解析结果不变。
- 实现：`Anchor` 枚举 + `parseAnchor` + `CharacterLayerSpec` +
  `CharacterSpec` 七字段 + `detail::normalized/positiveScale` 安全 helper +
  `parseScene` 填充。
- Review 点：未知字段忽略、不回退旧结构；数值先有限后 64 位判范围。

## T3 Stage 快照携带 layers
- 在 `tests/test_character_content.cpp` 追加：按 slot 覆盖时 layers 完整替换、
  新字段随快照保留；无新字段时快照字段为默认值。
- 实现：`stage.h` 无需改代码，仅 review 确认按 slot 覆盖逻辑自动携带新字段。
- Review 点：不破坏"持续字段声明即更新、未声明即保持"语义。

## T4 VnView 渲染器
- 追加 `tests/test_vnview_contract.cpp` 形状断言：`renderCharacters` 调用
  `characterLess`、`layerRect`，层级 assetId 优先，旧路径保留居中逻辑。
- 实现 `renderCharacters()`：按 `characterLess` 排序 → 逐角色逐层 → 解析
  assetId → `textureForAsset` → `SDL_QueryTexture` → `layerRect` → 绘制，
  `dimmed` 沿用 alpha mod 128 并恢复。
- Review 点：负缓存/日志节流不退化；不新增成员状态；零平台头不变。

## T5 文档同步
- `docs/galgame-authoring-guide.md`：新增立绘 §字段说明、分层 JSON 示例、
  scale 语义、anchor 枚举、兼容回退。
- `docs/framework-game-contract.md`：CharacterSpec 契约字段表更新。
- `docs/switch-verification-checklist.md`：新增分层立绘真机验收项。
- Review 点：文档示例与解析器接受的字面严格一致（小写 anchor）。

## T6 全量验证与收尾
1. host 全部单测（目标 ≥ 382 + 新增条目），零失败。
2. Switch clean build：
   `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make"` EXIT=0。
3. 全分支终审：diff 覆盖设计稿 §4 各层，无越界改动、无 `format_version` 变更。
4. 提交 merge commit 并 push，确认 `ahead=0 behind=0`。

## 不在本计划内
- 包侧 `build_*.py` 改造（用户自行处理，设计稿 §5 已说明职责边界）。
- `media.titleCard` 渲染（报告 §6.1 第 2 条，用户未裁决是否要，另立任务）。
- motion 动画、layer_show/offset 指令映射（待取证）。
