# T4 报告：文档对齐

## 改动文件

- `docs/galgame-authoring-guide.md`：新增 §13.8「焦点移动音 `interaction.cursorSe`」，含完整 JSON 示例（强调必须写在 `interaction` 内）、字段说明（assetId 只认 camelCase、volume 0..1 钳制）、触发时机（焦点实际变化才播、锁定项也播）、与节点级 SE 的区别、恢复静默、鼠标边界声明（框架无鼠标输入，是方向键焦点音而非真悬停）、缺省兼容与 format_version 不变。
- `docs/framework-game-contract.md`：§3.3 表现层字段列举补 `interaction.cursorSe`，注明核心不解析、不提升 format_version。
- `docs/switch-verification-checklist.md`：7a 段补 7a.8 焦点移动音真机验证项（每次焦点变化播一次、边界回绕、锁定项、单选项不播、恢复后首次按键才播、无鼠标悬停声明）。

## 终审修正

全分支终审发现两处语义冲突并已修正：

1. 作者指南「与节点级 SE 的区别」原写「不受恢复静默影响」，与下一条「恢复时不播放」冲突。改为「不经过 cue 的 triggered 标记与快进补播，但恢复静默仍适用」。
2. 真机清单 7a.8 原写「单按到边界不重复播」，与设计稿不变量 3「边界回绕播放一次」矛盾。改为明确「首项按↑到末项、末项按↓到首项各播一次；单选项或索引不变不播」。

## 验证

文档审查通过：字段形状与 content.h 实现一致；示例含 interaction 包装（parseInteraction 前提）；边界声明诚实（无鼠标输入）。无代码改动。
