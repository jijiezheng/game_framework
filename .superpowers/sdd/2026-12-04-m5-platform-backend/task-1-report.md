# Task 1 报告：ReadingPace 平台无关纯逻辑

## 实现内容

新增 header-only `source/presentation/reading_pace.h`（无任何 include，无平台头，纯 C++11）：

- `presentation::ReadingSettings`：`text_speed`（默认 1）、`auto_advance`（默认 false），以及默认/带参构造。
- `presentation::ReadingPace(const ReadingSettings&)`：保存 clamp 到 0..3 的 settings 副本，累计毫秒 `elapsed_` 从 0 开始。
- `configure(const ReadingSettings&)`：重新 clamp 并替换 settings，同时清零累计毫秒（避免沿用旧速度下的残留时间）。
- `scaledDeltaMs(int)`：按 `speed 0/1/2/3 → delta/2、delta、delta*3/2、delta*2` 的整数字面公式实现，无浮点状态。
- `observeInput(bool had_input)`：`had_input == true` 时清零累计停留。
- `shouldAutoAdvance(int raw_delta_ms)`：`auto_advance == false` 恒 false 且不累计；否则累加**原始** ms，达到阈值（3000/1500/1000/750）返回 true 并归零，下一轮独立计时。
- 符合 controller ruling：VnView 可用注入的 `ReadingSettings` 构造 pace，游戏中不重配，未添加额外配置 API。

## 测试与结果

新增 5 个用例（`tests/test_reading_pace.cpp`，由 `tests/test_main.cpp` 直接 include，未新增 CMake target）：

- `reading_pace_speed_scales_delta`
- `reading_pace_speed_clamped`
- `reading_pace_auto_advance_threshold`
- `reading_pace_input_resets_timer`
- `reading_pace_disabled_never_advances`

| 阶段 | 命令 | 结果 |
| --- | --- | --- |
| 基线（改动前） | `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`（等价 PowerShell 顺序执行） | 178 个测试，0 失败 |
| RED | `cmake --build tests/build -j 4` | 编译失败 C1083：`tests/test_reading_pace.cpp(6): fatal error C1083: 无法打开包括文件: "presentation/reading_pace.h"` |
| GREEN | `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe` | 5 个新用例 PASS；183 个测试，0 失败，0 处断言失败；退出码 0 |

GREEN 中新用例输出节选：

```
[PASS] reading_pace_auto_advance_threshold
[PASS] reading_pace_disabled_never_advances
[PASS] reading_pace_input_resets_timer
[PASS] reading_pace_speed_clamped
[PASS] reading_pace_speed_scales_delta
183 个测试，0 个失败，0 处断言失败
```

GREEN 使用完整命令（PowerShell 5.1 无 `&&`，顺序执行，语义等价）：

```
. 'C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1'; cmake --build tests/build -j 4; if ($LASTEXITCODE -eq 0) { ./tests/build/core_tests.exe }; "FINAL_EXIT=$LASTEXITCODE"
```

构建中仍出现既有的 C4530 警告（`file_save_backend.cpp` / `test_file_save_backend.cpp` 触发 MSVC STL 内部 try/catch），非本次改动引入。

### 环境说明

裸 bash 中 `INCLUDE`/`LIB` 为空、`cl` 不在 PATH，基线编译报 `<cstdio>` 找不到。沿用 m4-shell task-2-report.md 记录的方式：在 PowerShell 会话内加载 `C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1`，通过 VS DevShell 注入 MSVC 环境并手动补充 Windows SDK 10.0.22621.0 的 include/lib（SDK 初始化时 `reg.exe` 被安全策略拦截，仅为无害警告）。脚本位于系统临时目录，未进入仓库 diff。

## TDD 证据

### RED

命令：`cmake --build tests/build -j 4`（含上述环境初始化）

输出摘要：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
FAILED: [code=2] CMakeFiles/core_tests.dir/test_main.cpp.obj
F:\ai\game_dev\tests\test_reading_pace.cpp(6): fatal error C1083: 无法打开包括文件: "presentation/reading_pace.h": No such file or directory
ninja: build stopped: subcommand failed.
BUILD_EXIT=2
```

为什么预期失败：此时只写入了 5 个测试用例和 `tests/test_main.cpp` 的 include，待实现的头文件尚不存在，测试对 `presentation::ReadingPace` 的引用无法解析，编译期必然失败，证明测试确实驱动着后续实现。

### GREEN

命令：同 RED，构建成功后运行 `./tests/build/core_tests.exe`

输出摘要：CMake 重配置成功，`test_main.cpp` 编译、链接成功；5 个新用例 PASS；`183 个测试，0 个失败，0 处断言失败`；`FINAL_EXIT=0`。

## 变更文件

- `source/presentation/reading_pace.h`（新增，75 行）
- `tests/test_reading_pace.cpp`（新增，48 行）
- `tests/test_main.cpp`（include 区追加 1 行 + 注释）

提交：`ea16ab6 feat: add platform-independent reading pace logic`（3 files changed, 125 insertions(+)），仅包含上述三个文件。

## 自审结论

- 完整性：brief 的接口、clamp、四档倍率、四档阈值、原始 ms 累计、输入清零、禁用不累计全部实现；5 个用例与 include 接线到位。
- 质量/纪律：header-only、零 include、零平台依赖；C++11、禁异常/RTTI 约束保持；状态仅 `settings_` 与 `elapsed_`，行为确定；没有新增 CMake target；未触碰 core/platform 代码。
- 测试 hygiene：每个用例自行构造 pace，不共享状态；阈值用例覆盖“跨多次调用累计”与“命中后归零再独立命中”；禁用用例循环十次验证恒定 false；断言覆盖 clamp 两端。
- 构建证据：基线 178 → GREEN 183（178 + 5），既有测试全绿。

## Concerns

1. brief 的 Interfaces 注释写“四舍五入到整数 ms”，但 Step 3 给出精确公式 `delta/2`、`delta*3/2`。对奇数 delta 两者结果不同（如 delta=101、speed 0：整除法 50，四舍五入 51）。本次按 Step 3 的整数字面公式实现（测试仅用 delta=100，结果一致）。如 controller 希望严格的四舍五入，需明确以哪一处为准并补充奇偶 delta 用例。
2. `configure()` 会清零 `elapsed_`，brief 未明确该语义；controller ruling 下 VnView 不在游戏中调用它，因此不影响使用，仅记录该决定。

## Round 1 修复（plan-mandated 测试盲点，Round 1/5）

### 改动内容

按 controller ruling，仅修改 `tests/test_reading_pace.cpp` 的 `reading_pace_auto_advance_threshold`：保留 brief 指定的全部断言及其顺序，在末句 `shouldAutoAdvance(1500)==true` 之后追加两条断言：

```cpp
CHECK(pace.shouldAutoAdvance(1499) == false);
CHECK(pace.shouldAutoAdvance(1) == true);
```

若 `shouldAutoAdvance` 命中阈值后未归零，则第二轮累计至少为 1500，`1499` 会立即命中而返回 true，新断言必然失败；`1499+1` 再命中验证归零后重新计时。生产代码 `source/presentation/reading_pace.h` 未改动。修复提交：`b52072b test: prove reading pace threshold resets counter`（1 file changed, 3 insertions(+)）。

### 覆盖用例与命令

- 覆盖用例：`reading_pace_auto_advance_threshold`（全量 host suite 一并执行）
- 精确命令（PowerShell 内已注入 MSVC + SDK 环境，5.1 无 `&&`，顺序执行语义等价）：
  ```
  . 'C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1'; cmake --build tests/build -j 4; if ($LASTEXITCODE -eq 0) { ./tests/build/core_tests.exe }
  ```
- 输出摘要：`test_main.cpp` 重编译、链接成功；`[PASS] reading_pace_auto_advance_threshold`（连同其余 4 个 `reading_pace_*` 用例全 PASS）；`183 个测试，0 个失败，0 处断言失败`；退出码 0。构建仍出现既有的 C4530 警告（从 `file_save_backend.cpp` / `test_file_save_backend.cpp` 触发），非本次改动引入。

### 推迟项（本轮明确不修复）

- `elapsed_` 的 `int` 溢出（极端大 delta 累加的行为未定义/未定义语义）：brief 与 controller 均未要求，保持现状。
- 负 `raw_delta_ms` 的语义（累计倒退、是否钳制为 0）未定义：保持现状，留待后续任务明确。
