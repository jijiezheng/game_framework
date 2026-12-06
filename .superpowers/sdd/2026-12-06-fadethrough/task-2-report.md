# T2 实施报告：FadeThrough 渲染层接线

- 分支：`feature/fadethrough`（基线 T1 `63a5905`，前序 `1443b7f`）
- 提交：`fc576f9`（`feat(presentation): render FadeThrough via color background`）

## 改动文件

| 文件 | 改动 |
|---|---|
| `source/vnview.cpp` | 仅在 `renderBackground()` 的 `if (mFade.active())` 内、`const int a = mFade.alpha();` 之前新增 FadeThrough 早返回分支（16 行）：`a = mFade.throughAlpha()`；`isThroughOutPhase()` 为真时只画 `mFadeFromAssetId` 旧图，否则只画 `asset_id` 新图；两路均经 `drawWithAlpha` 绘制后 `return` |

未改清屏逻辑、`syncNodeVisuals`/装配/推进/恢复路径、`source/core/`、测试、CMakeLists、设计稿与计划；未新增成员。

## 验证结果

| 阶段 | 命令 | 结果 |
|---|---|---|
| host 全量 | `cmake --build tests/build -j 4` + `./tests/build/core_tests.exe` | 构建 `BUILD_EXIT=0`（`vnview.cpp` 不在 host core 测试目标内）；**382 个测试，0 个失败，0 处断言失败**，T1 用例零回归 |
| Switch 构建 | `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"` | `SWITCH_BUILD_EXIT=0`，`vnview.cpp` 参与编译；RomFS 仅写入 `romfs/.gitkeep` |

## 审查要点核对

- 淡出段只画旧图、淡入段只画新图：早返回阻断原 FadeIn 的新图绘制，两段互斥。
- blend/alpha 恢复：两路均调用 `drawWithAlpha(tex, alpha)`，其内部保存并恢复 `SDL_BLENDMODE` 与 `SDL_TEXTUREMODULATE_ALPHA`（`vnview.cpp:443-455` 未改）；新增分支位于 `vnview.cpp:462-477`，`renderBackground()` 现为 `:457-496`。
- 与 CrossFade/FadeIn/None 互斥无冲突：FadeThrough 分支先判定并 `return`，其余类型仍走原逻辑；静态背景路径未动。
- 清屏底色：`render()` 仍由 `FadeClearColor(transition.type, transition.color)` 设定（`vnview.cpp:383-388`），FadeThrough 走 else 分支返回配置色，渐隐后露出纯色。
- 纹理缺失时 `from`/`tex` 空指针跳过绘制，沿用既有负缓存与日志路径。

## 问题

无阻塞问题。SDL 实际叠加效果无法 host 测，按计划由 T3 真机清单覆盖。T2 到此结束，未做 T3。
