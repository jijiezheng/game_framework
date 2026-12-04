# Task 1 报告：Manifest 契约与解析器

- 分支：`platform-m0-m1`（基线 HEAD `d5c1e28`）
- 状态：DONE
- 提交：`7d97224 feat: add manifest contract and platform-free parser`

## TDD 过程与命令

### 基线（实现前）
命令：host 测试命令（同下，仅运行 exe）。
输出末行：`110 个测试，0 个失败，0 处断言失败`。

### RED（Step 3）
先写 `tests/test_manifest.cpp` 的 7 个用例，并把 `test_manifest.cpp` 加入 `core_tests` 源文件（此时尚未加入 `manifest.cpp` 实现，也未创建头文件）。

命令（从 `F:/ai/game_dev` 运行）：
```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```
关键输出：
```
[1/3] Building CXX object CMakeFiles\core_tests.dir\test_manifest.cpp.obj
FAILED: [code=2] CMakeFiles/core_tests.dir/test_manifest.cpp.obj
F:\ai\game_dev\tests\test_manifest.cpp(3): fatal error C1083: 无法打开包括文件: “manifest/manifest.h”: No such file or directory
ninja: build stopped: subcommand failed.
```
符合预期：新用例因 `manifest/manifest.h` 不存在而编译失败。

### GREEN（Step 5）
创建 `source/manifest/manifest.h` / `manifest.cpp`，补齐 `tests/CMakeLists.txt` 的实现源文件与 `Makefile` 的 `SOURCES`，然后运行同一 host 测试命令。
关键输出：
```
[1/4] Building CXX object CMakeFiles\core_tests.dir\test_manifest.cpp.obj
[2/4] Building CXX object CMakeFiles\core_tests.dir\F_\ai\game_dev\source\manifest\manifest.cpp.obj
[3/4] Linking CXX executable core_tests.exe
...
[PASS] manifest_ignores_unknown_fields
[PASS] manifest_missing_asset_returns_false
[PASS] manifest_missing_entry_returns_error
[PASS] manifest_parses_required_fields
[PASS] manifest_resolves_asset
[PASS] manifest_unsupported_version_returns_error
[PASS] manifest_without_assets_still_loads
...
117 个测试，0 个失败，0 处断言失败
```
末行符合判据：`117 个测试，0 个失败，0 处断言失败`（原 110 个用例全部保留，新增 7 个全部通过；输出无来自本次代码的警告）。

## 改动文件（提交 7d97224，共 6 个）

| 文件 | 改动 |
| --- | --- |
| `docs/framework-game-contract.md` | §2.1 字段表追加 `assets`；§2.2 追加语义追加/缺字段按空映射处理说明 |
| `source/manifest/manifest.h` | 新增 `ManifestStatus`、`Manifest`、`LoadManifest`、`ResolveAsset`、`JoinPath` |
| `source/manifest/manifest.cpp` | 平台无关解析器实现（JSON 解析、字段校验、assets 映射、路径拼接） |
| `tests/test_manifest.cpp` | 7 个 brief 指定用例 |
| `tests/CMakeLists.txt` | `core_tests` 追加测试与实现源文件 |
| `Makefile` | `SOURCES` 追加 `source/manifest` |

## 实现要点

- C++11、无异常、无 RTTI；`json::parse(raw, nullptr, false)` 避免异常路径，错误通过 `ManifestStatus` + `error` 字符串返回。
- `format_version` 必须为整数且为 `1`，否则 `UnsupportedVersion`；`title`/`entry` 缺失、非字符串或空串 → `MissingField`；解析失败或非 object → `ParseError`。
- 未知字段一律忽略；可选字段仅在类型正确时读取；`assets` 只收字符串→字符串项，旧包缺字段得到空映射。
- 失败时 `out` 保持不变、成功时清空 `error`（沿用 `core/graph.cpp` 的“失败不污染 out”约定）。
- `source/manifest/` 只包含 `<json.hpp>`、标准库，不 include 平台头，不解析 `content`。

## 自审发现

- 完整性：brief 的 6 个文件、4 个导出接口、7 个用例、状态语义与文档改动均已落地；`format_version` 保持 `1`；未触碰 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md`、`H:/code/rea/smjre/`、RomFS 或剧本内容，因此无需 `make clean && make`。
- 约束：`tests/CMakeLists.txt` 未新增 `graph_check` target；`source/presentation/` 未改动。
- 质量：解析先落入局部 `Manifest`，成功才赋给 `out`；`JoinPath` 去除 root 尾部与 relative 前导 `/`，避免重复斜杠；错误文案为固定字符串，无泄漏输入内容。
- YAGNI：未增加 brief 之外的字段、配置项或抽象；`JoinPath` 按 brief 导出的契约实现，留给 Tasks 2-3 消费。
- 测试卫生：每个用例独立构造输入与输出变量；断言失败时不会因空指针/空容器产生额外崩溃；失败用例检查了 `error` 非空。
- 工作区：仅暂存并提交上述 6 个文件；`*.obj`、`.workbuddy*/`、`galgame_framework_v31_source.zip`、`.superpowers/` 等无关文件均未 stage、未修改。

## 关注项

- 代码层面无遗留关注项。
- 环境备注：RED 阶段工具在返回编译失败输出的同时附带了一条“命令被安全策略拦截”的提示，但该命令实际已执行并产生了预期的 C1083 编译错误；GREEN 阶段同一命令正常退出码 0。此提示不影响 RED/GREEN 判据。
- 观察（非问题）：`JoinPath` 按 brief 未配独立用例，由后续 Tasks 2-3 的消费侧测试覆盖。
