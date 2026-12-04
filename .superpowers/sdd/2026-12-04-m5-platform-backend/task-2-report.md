# Task 2 报告：PlatformBackend 接口与 semantic input

## 状态
DONE

## 实现内容
创建了 `source/platform/platform_backend.h`（header-only 接口），逐字实现了 brief 中给出的契约：
- `namespace platform` 下的 `enum InputBit`（kInputNone ~ kInputPlus）、`typedef unsigned InputMask`。
- `class AudioSink`：虚析构、`playBgm`、`playSe`、`setVolumes`、const 成员函数 `activeBgmPath()`。
- `class PlatformBackend`：虚析构、`init`、`shutdown`、`running`、`pollInput`、`nowMs`、`present`、`rendererHandle`（返回 `void*`）、`loadFont`（返回 `void*`）、`audio`、`readFile`、`saveFilePath`、`logPath`、`log(const char*)`。

风格约束全部满足：
- 仅 `#include <string>`，不含 SDL / libnx / `<switch.h>`。
- 所有平台对象以 `void*` 句柄暴露（`rendererHandle`、`loadFont`）。
- `AudioSink::activeBgmPath()` 为 const 成员函数。
- `log(const char*)` 独立声明，不依赖 init 状态，便于 Task 3 的 SwitchBackend 在 init 前调用。
- 未新增任何默认实现、未重命名、未改动签名；所有方法（除析构外）保持纯虚。
- 按项目惯例加了 `#pragma once` 与中文文件头注释（不改变契约内容）。
- 按计划未新增行为测试，未触碰 core / presentation / shell / build 文件。

## 测试与结果
| 验证命令 | 结果 |
| --- | --- |
| `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe` | 构建成功（`ninja: no work to do.`）；183 个测试全绿，0 失败，0 断言失败 |
| `grep -REn "SDL2/|switch.h" source/platform/platform_backend.h` | 无输出，退出码 1（无匹配，符合预期） |

关键输出行：
```
ninja: no work to do.
...
183 个测试，0 个失败，0 处断言失败
```

grep 输出为空，`grep exit code: 1`（表示无匹配）。

## 变更文件
- `source/platform/platform_backend.h`（新增，36 行，含注释与 `#pragma once`）

## 提交
- `cf76594 feat: define platform backend interface`

## 自审结论
- 完整性：枚举、typedef、两个抽象类的每个签名均与 brief 逐字一致；const 与纯虚属性正确。
- 质量：头文件自包含，仅依赖 `<string>`；无平台头泄漏；无异常/RTTI 依赖。
- 纪律：仅新增一个头文件，未混入无关改动；提交只包含该文件（工作区其余 untracked 文件为既存状态，未触碰）。
- 测试卫生：未新增测试（按计划），既有 183 项测试保持全绿；grep 门禁通过。
- 无发现问题。

## 关注点 / 风险
无。
