# T3 实施报告：FadeThrough 文档与计数同步

- 分支：`feature/fadethrough`（基线 T2 `fc576f9`，前序 `63a5905` / `1443b7f`）
- 提交：`f9b43810494bcadf7c185cd586d76c257e99042d`（短 `f9b4381`，`docs: document fadethrough transition and sync test counts`）

## 文档改动

| 文件 | 改动 |
|---|---|
| `docs/galgame-authoring-guide.md` | §359 背景 transition 说明补 `fadethrough` 示例与「本轮新增」标注；§361 `transition.type` 取值补 `fadethrough`（旧图淡出到 `color` 纯色、再淡入新图，两段各 `half = durationMs/2`）；§862 能力总表补 `fadethrough`；§873 计数同步；§13.9 标题与 §13.9.2 补 fadethrough 的 color 消费；新增 §13.9.6（示例 `{ "type": "fadethrough", "durationMs": 800, "color": "#FFFFFF" }`、两段各半、color 缺省/非法回退 `RGB(14,16,26)`、背景层边界「上层正文/CG/立绘/选项/HUD 不受影响」、`durationMs<=0` 瞬切、`==1` 前半为空、奇数取整、duration≤autoDelayMs 时序约束、恢复静默、移除同节点 flash）；§13.9 收尾注与 §7a 引用改为 §7a.9–7a.15 |
| `docs/framework-game-contract.md` | §3.4 解析契约表新增 `scene.background.transition.type` 行：严格小写 `fade`/`fadein`/`crossfade`/`fadethrough`，未知/缺省/大小写不符（如 `fadeIn`/`FadeThrough`）→ `None` 瞬切，不 Fatal、不提升 `format_version`（仍为 `1`）、存档字段不变，恢复不重放；`transition.color` 行补 FadeThrough 用该色（含回退）作纯色衔接色 |
| `docs/switch-verification-checklist.md` | 顶部说明与附 C 计数同步；§7a 导语补 fadethrough 与 §7a.15；7a.12 补 `fadethrough` 的 color 断言（含非法/缺省回退、大小写容错）；新增 7a.15（LOGO→TITLE01 先平滑渐白、再平滑渐出 TITLE01、无瞬切帧；纯色期间上层正文/HUD 仍可见属预期；`durationMs<=autoDelayMs(500)` 否则过渡被打断；读档恢复不重放；人工视觉验收）；附 C host 覆盖条目补 fadethrough 两段切分 |
| `source/vnview.cpp` | 仅修 T2 审查 Minor：`:462` 注释「底色同为 transition.color」→「底色同为 FadeClearColor 解析色（含回退）」 |

未改测试文件、CMakeLists/test_main、设计稿与计划；未改 core、`format_version` 与存档。

## 计数实测值

- 命令：`./tests/build/core_tests.exe 2>&1 | tail -5`
- 输出：`382 个测试，0 个失败，0 处断言失败`
- 三处历史值统一：`galgame-authoring-guide.md:873`（`247 个用例`→`382`）、`switch-verification-checklist.md:4` 与附 C（`:181`，`247/247`→`382/382`）。全文 grep 确认三份目标文档无残留 `247`。

## 验证结果

| 阶段 | 命令 | 结果 |
|---|---|---|
| 构建 | `cmake --build tests/build -j 4` | 成功（`ninja: no work to do.`，源码改动仅为注释） |
| host 全量 | `./tests/build/core_tests.exe` | **382 个测试，0 个失败，0 处断言失败** |
| 计数核对 | `grep -n "247" <三份 docs>` | 无匹配（无过期数字） |

## 诚实性核对

- 明确背景层边界：上层正文/CG/HUD 不受影响，启动链上层为空故接近全屏纯色（§13.9.6、7a.15）。
- 明确恢复静默：读档/回溯不重放过渡（§13.9.6、契约表、7a.15）。
- 明确时序约束：`durationMs<=autoDelayMs(500)` 否则被 timed 自动推进打断，属包侧配置约束（§13.9.6、7a.15）。
- 真机视觉需人工验收：7a.15 与 §13.9 收尾注均标注 host 只覆盖 alpha 纯函数、观感须真机确认。

T3 到此结束。
