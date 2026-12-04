# Task 1 报告：manifest 语义追加 credits

## 实现内容

在平台无关的 manifest 契约上做语义追加，新增可选 `credits` 数组（不触碰 shell/core/Stage）：

- `source/manifest/manifest.h`：新增 `<vector>`、`struct CreditLine { std::string role; std::string name; };`，以及 `Manifest::credits`（`std::vector<CreditLine>`）。
- `source/manifest/manifest.cpp`：新增 `ReadCredits`，复用现有 `FindMember`，遍历 `credits` 数组；仅接受 `is_object()` 且 `role`/`name` 皆为 string 的条目，按数组顺序 `push_back`；非对象、缺字段、类型不符一律跳过且不写 error；`credits` 缺失时 `parsed` 默认构造的 vector 天然为空。在 `LoadManifest` 中调用。
- `docs/framework-game-contract.md` §2.1：字段表新增可选 `credits` 行，规则区新增语义追加说明（`format_version` 保持 `1`、旧包缺字段按空数组处理、不报错）。
- `tests/test_manifest.cpp`：追加两个用例。

严格遵守约束：C++11；`-fno-exceptions -fno-rtti` 下无异常/无 RTTI 依赖；错误仍走 Status/bool + 输出参数；`format_version` 未改；未知字段仍忽略；测试写入既有文件，未新建 CMake target。

## 测试与结果

| 阶段 | 命令 | 结果 |
| --- | --- | --- |
| 基线（改动前） | 构建 + `core_tests.exe` | 150 个测试，0 失败，0 断言失败 |
| RED | 见下 | 编译失败（4× C2039 `"credits": 不是 "Manifest" 的成员`） |
| GREEN | 见下 | 152 个测试，0 失败，0 断言失败；两个新用例均 PASS |

GREEN 中新增用例输出：
```
[PASS] manifest_credits_parse_and_ignore_bad_entries
[PASS] manifest_without_credits_defaults_empty
152 个测试，0 个失败，0 处断言失败
```

既有 150 用例全部保持绿色。

### 环境说明
裸 bash shell 中 `INCLUDE`/`LIB` 为空、`cl` 不在 PATH，直接用 brief 的裸命令会因找不到标准头而失败。因此所有构建/测试命令都包裹在同一会话的 MSVC 环境初始化中：移除大小写重复的 proxy 环境变量 → `Import-Module Microsoft.VisualStudio.DevShell.dll` → `Enter-VsDevShell -arch=x64` → 因 `reg.exe` 被安全策略拦截导致 DevShell 未自动探测到 Windows SDK，手动把 SDK 10.0.22621.0 的 `ucrt/shared/um/winrt/cppwinrt` include 与 `ucrt\x64`、`um\x64` lib 追加到 `INCLUDE`/`LIB`，随后执行与 brief 等价的 `cmake --build tests/build -j 4 && core_tests.exe`。`reg.exe` 被拦截仅为无害警告，不影响构建与测试。

## TDD 证据

### RED
命令（等价于 brief Step 2，含上述 MSVC 环境初始化）：
```
cmake --build tests/build -j 4
```
输出摘要：
```
F:\ai\game_dev\tests\test_manifest.cpp(105): error C2039: "credits": 不是 "Manifest" 的成员
F:\ai\game_dev\tests\test_manifest.cpp(106): error C2039: "credits": 不是 "Manifest" 的成员
F:\ai\game_dev\tests\test_manifest.cpp(107): error C2039: "credits": 不是 "Manifest" 的成员
F:\ai\game_dev\tests\test_manifest.cpp(114): error C2039: "credits": 不是 "Manifest" 的成员
ninja: build stopped: subcommand failed.
BUILD_EXIT=2
```
为什么预期失败：此时测试引用了尚不存在的 `CreditLine`/`Manifest::credits`，编译期必然失败，证明测试确实在驱动待实现的行为。

### GREEN
命令（等价 brief Step 4，含上述 MSVC 环境初始化）：
```
cmake --build tests/build -j 4 && ./tests/build/core_tests.exe
```
输出摘要：6/6 编译链接步骤全部成功；两个新用例 PASS；总计 152 个测试，0 失败，0 断言失败。

## 变更文件

- `source/manifest/manifest.h`
- `source/manifest/manifest.cpp`
- `docs/framework-game-contract.md`
- `tests/test_manifest.cpp`

提交：`6fb1b14 feat: append optional credits to manifest contract`（4 files changed, 60 insertions(+)），仅包含上述四个文件。

## 自审结论

- 完整性：`CreditLine`、`Manifest::credits`、解析、语义忽略规则、文档字段表与规则、两个测试全部到位，与 brief 逐条对应。
- 质量/纪律：实现沿用既有 `FindMember` 与迭代器风格；无异常、无 RTTI、无新依赖；未改 `format_version`；未触碰 shell/core/Stage；未在错误路径写 error，符合约定。
- 测试卫生：用例追加到既有 `tests/test_manifest.cpp`，无新 CMake target；断言覆盖成功条目、被忽略的两种坏条目（role 非 string、缺 name）、缺失字段时为空、format_version 不变。
- 边界一致性：`credits` 顶层非数组、非对象条目、缺字段条目均安全跳过；空字符串按“是 string”接受，与 brief 只要求类型相符的语义一致。

## Concerns

- 无功能性疑虑。
- 构建环境方面：本会话需要手工注入 MSVC/Windows SDK 环境才能运行 brief 给出的命令（详见“环境说明”）；这是会话环境问题，不属于代码变更，也未修改任何构建配置。
