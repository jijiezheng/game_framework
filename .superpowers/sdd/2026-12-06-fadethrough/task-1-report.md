# T1 实施报告：FadeThrough 纯逻辑与单测

- 分支：`feature/fadethrough`（基线 `8fa3720`）
- 提交：`1443b7fce9a3c327e7f996c72dee893902e55a66`（`feat(presentation): add FadeThrough transition kind with two-phase alpha`）

## 改动文件

| 文件 | 改动 |
|---|---|
| `source/presentation/background_fade.h` | `FadeKind` 增 `FadeThrough`；`parseFadeKind` 加严格小写 `"fadethrough"`；抽私有 `static int clampAlpha(long long)`，`alpha()` 改为复用；新增 `isThroughOutPhase()` 与 `throughAlpha()`（后者直接调用 `isThroughOutPhase()` 选段，全程 `long long`，先判 phase 再除，`duration==1` 独立分支） |
| `tests/test_background_fade.cpp` | 新增 9 个用例：`fade_through_kind_parsed`、`fade_through_phase_split`、`fade_through_monotonic`、`fade_through_odd_duration`、`fade_through_tiny_duration`（1/2/3 各一条）、`fade_through_large_duration`（INT_MAX）、`fade_through_reset_instant`、`fade_through_zero_duration_instant`、`fade_through_negative_excess_clamp`；顶部加 `#include <climits>` |
| `tests/test_screen_flash.cpp` | 在 `fade_clear_color_crossfade_ignores_transition_color` 追加 3 条 `FadeClearColor("fadethrough", ...)` 断言（回归锁，改前即为绿） |

未改 `source/core/`、`tests/CMakeLists.txt`、`tests/test_main.cpp`、设计稿与计划。

## 测试结果

| 阶段 | 命令 | 结果 |
|---|---|---|
| 基线 | `cmake --build tests/build -j 4` + `./tests/build/core_tests.exe` | 373 个测试，0 失败 |
| 红阶段（先写测试、未实现） | 同上 | 构建失败（`BUILD_EXIT=2`）：`FadeThrough` 未声明、`isThroughOutPhase`/`throughAlpha` 不是 `BackgroundFade` 成员，符号缺失符合预期。3 条 FadeClearColor 断言按设计为回归锁，不计入红阶段 |
| 绿阶段（实现后） | 同上 | **382 个测试，0 失败，0 处断言失败**（373 + 9 新增），9 条 `fade_through_*` 全部 `[PASS]` |

## 中点与边界核对

- duration=400：`advance(200)` 后 `isThroughOutPhase()==false` 且 `throughAlpha()==0`（中点画新图 alpha=0，纯色衔接帧）。
- duration=401：前半 200ms、后半 201ms，两段分母均 ≥1，终点 alpha=255。
- duration=1/2/3、INT_MAX、负 elapsed、超长 advance：无除零，`throughAlpha()` 全程落在 `[0,255]`。
- `clampAlpha` 抽出后既有 `FadeIn`/`CrossFade`/`None` 用例零回归。

## 问题

无阻塞问题。构建时 MSVC 对 `file_save_backend.cpp` 的 `C4530`（未启用展开语义）为存量警告，与本任务无关。

## 审查修复
- 审查发现 fade_through_large_duration 仅断言 [0,255]，属假绿（若乘积窄化为 int 仍落区间）。
- 改为精确断言：elapsed=INT_MAX/4 时 alpha==128；再进 INT_MAX/2 后 phase=false 且 alpha==127。
- 修正 duration==1 分支注释误导（原文误称"分母"，该分支无除法）。
- 修复后 host 382/382 EXIT=0。
