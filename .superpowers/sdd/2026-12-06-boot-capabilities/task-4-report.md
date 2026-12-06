# T4 实施报告：渲染层（flash / 底色 / map fade / 定时推进）

- 分支：`feature/boot-presentation-capabilities`
- 提交：本提交 `feat(presentation): render flash, fade color and map fade with timed advance`
- 前置：T1 `7550c1f`、T2 `44e99c1`、T3 `1fbf8f5` + 修复 `527845b`

## 改动文件

- `source/presentation/screen_flash.h`：平台无关演出逻辑下沉（T4 新增，需随代码一并提交）。
  - `:15` `RgbColor::operator==` 便于 host 断言；`:149` `FlashCue`（颜色、原始 ms、shown 一帧标记）；
  - `:156-170` `MakeFlashCue`/`EnqueueFlashCue`：仅 `flash` 入队，颜色用 `ParseColor`，非法回退白；
  - `:174` `FlashCueAlpha`（线性衰减、非正时长全亮）、`:183` `AdvanceFlashQueue`（原始 ms 串行推进、一次最多出队一项、非正时长渲染一帧后清）；
  - `:208` `FadeBackgroundColor`：空/非法回退 `14,16,26`；`:219` `AdvanceTimedElapsed`：timed 节点阈值累计与清零。
- `source/vnview.h`：
  - `:83-84` 只读查询 `flashQueueSize()`/`mapFadeActive()`；
  - `:114-119` `mMapFade`/`mMapFadeAssetId`/`mFlashQueue`/`mTimedElapsed`；
  - `:130` 带 src/dst 的 `drawWithAlpha` 重载；`renderFlash()` 私有方法。
- `source/vnview.cpp`：
  - `:128-131` `load` 重置全部新状态；
  - `:154-156` 原始 ms 推进 `mMapFade` 与闪光队列；
  - `:205-224` timed 分支：优先于 `mPace.shouldAutoAdvance`，命中一次 `Advance` 并清零，非末页下一帧继续累计；手动确认仍可用并清零；
  - `:288-292` `onAfterRestore` 显式静默：清队列、reset mapFade、清零计时、`mLastVisualNodeId = mStage.nodeId()`；
  - `:312-331` **装配点严格位于 `mLastVisualNodeId = node;` 之后、`if (!scene.background.present) {` 之前**，独立于背景过渡；从 `mStage.presentation().screen_effects` 装配，同时启动 map fade；
  - `:358-361` 清屏底色改由 `FadeBackgroundColor(transition.color)` 决定，`FadeIn` 共用该底色，`CrossFade` 不消费；
  - `:374` `renderFlash()` 在 `renderChoices()` 之后、`renderHud()` 之前；`:644-669` 全屏色块叠加并保存/恢复 blend mode 与 draw color；
  - `:550,573` map 底图与焦点图共用 `mMapFade.alpha()`，label 不受影响。
- `tests/test_screen_flash.cpp`：新增 9 个 host 用例（`:197-348`）：无 background 节点也能从 Stage 装配闪光、队列类型过滤/颜色回退/串行、非正时长一帧、FlashAlpha 渲染决策、timed 原始 ms 累计逐页、底色解析、装配点/渲染顺序/恢复静默/接线源码形状断言。

## 验证

- 红灯：测试先写，构建报 `FlashCue`/`FlashCueAlpha`/`AdvanceTimedElapsed`/`FadeBackgroundColor` 等符号缺失。
- host 全量：`363 个测试，0 个失败，0 处断言失败`（基线 354 → +9，零回归）。
- Switch clean build：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"` EXIT=0，产出 `game_dev.nro`。
- RomFS 仅 `.gitkeep`；`source/core/` 表现层字面 grep 为空；`tests/CMakeLists.txt`、`tests/test_main.cpp` 未改；`format_version` 保持 1。
- 约束：C++11、无异常/RTTI；未改设计稿/计划；未做 T5。

## 备注

- host 构建不链接 `vnview.cpp`（SDL 依赖），VnView 行为采用与既有 `test_vnview_contract.cpp` 同形的源码形状断言 + 下沉纯函数的运行时断言组合覆盖；SDL 像素表现留待 Switch 验收清单。
- 计划中 `git add` 示例仅列 3 个文件；因 T4 按"平台无关逻辑下沉"要求扩展了 `source/presentation/screen_flash.h`，本次提交实际包含该文件，否则 Switch/host 均无法编译。
