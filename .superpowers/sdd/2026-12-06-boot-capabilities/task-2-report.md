# T2 实施报告：解析、视图与纯函数

- 分支：`feature/boot-presentation-capabilities`
- 提交：`44e99c16f4c606fd07da03acbd558e9c20295d81`（`feat(presentation): parse transition color, map fade and stopSe fields`）

## 改动文件

- `source/presentation/screen_flash.h`（新建，header-only，无 SDL/libnx）：`:13` `RgbColor`；`:79` `ParseColor` 支持 `#RRGGBB` / `rgb(r,g,b)`，分量钳 `[0,255]`，非法输入不改 out；`:123` `FlashAlpha` 线性 0..255、时长非正返回 255；`:138` `ShouldRenderFlash` 仅严格匹配 `"flash"`。
- `source/presentation/content.h`：`:24` `TransitionSpec.color`（`:242` 读 `transition.color`，缺省空串）；`:55` `SceneView.stop_se_on_enter`（`:252` 读 `scene.stopSeOnEnter`，缺省 false）；`:154` `MenuMapView.fade_ms`（`:588-591` 读 `menuMap.fadeMs`，非数字/负数钳 0）。
- `tests/test_screen_flash.cpp`：填 8 个 TDD 用例（`:22-135`），覆盖颜色两种语法/非法回退、alpha 边界、未知 type 与三个字段解析（含缺省与非数字）。
- `tests/test_timed_node.cpp`：T1 审查修正——`:55-60` 图加载失败立即返回；`:80-92` 新增 `timed_resume_suspended_keeps_kind`（NeedAdvance + `node_kind=="timed"` + `Status::Ok`）；`:121` 用例改名 `node_kind_only_set_on_suspend`，与断言一致。

## 测试结果

- 基线：`333 个测试，0 个失败`。
- 红（测试先行）：编译失败 `C1083: 无法打开包括文件: "presentation/screen_flash.h"`，证明新用例依赖尚未实现。
- 绿（实现后）：`342 个测试，0 个失败，0 处断言失败`（333 + 8 新用例 + 1 T1 补例，零回归）。

## 约束核对

- `source/core/` 表现层字面 grep 为空；`tests/CMakeLists.txt`、`tests/test_main.cpp` 均未改动。
- F3 alpha 明确复用 `background_fade.h::BackgroundFade::alpha()`，本任务未新增 alpha 函数；未修改设计稿与计划文档。

T2 结束，未做 T3 及之后任务。
