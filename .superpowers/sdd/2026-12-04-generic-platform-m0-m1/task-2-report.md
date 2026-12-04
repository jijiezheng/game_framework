# Task 2 报告：资源提供者接口与文件实现

- 分支：`platform-m0-m1`
- 起始 HEAD：`7d97224`（`feat: add manifest contract and platform-free parser`）
- 提交：`fe63d83 feat: add resource provider interface and filesystem implementation`
- 状态：DONE_WITH_CONCERNS（详见「担忧」节，仅一处与 brief 预期失败形态的偏差）

## 1. 实现内容

按 brief 的 TDD 顺序执行：先写失败测试 → 确认 RED → 实现 → 确认 GREEN → 提交。

新增文件：
- `source/platform/iresource_provider.h`：`IResourceProvider`，纯虚 `read(const std::string&, std::string&) const`，虚析构。
- `source/platform/filesystem_provider.h`：`FilesystemResourceProvider : public IResourceProvider`，覆写 `read`。
- `source/platform/filesystem_provider.cpp`：`fopen(path.c_str(), "rb")` + `fread` 分块读入 `out`；`fopen` 失败立即清空 `out` 并返回 false；`ferror` 非零时清空 `out` 并返回 false；不 include SDL 或 `switch.h`。
- `tests/test_resource_provider.cpp`：2 个用例，使用仓库约定的 `TEST` / `CHECK` 宏。

修改文件：
- `tests/CMakeLists.txt`：把 `test_resource_provider.cpp` 与 `../source/platform/filesystem_provider.cpp` 作为 `core_tests` 源文件追加；未新增 `graph_check` target。
- `Makefile`：`SOURCES` 追加 `source/platform`。

行为要点：
- `read` 在进入时先 `out.clear()`，保证失败（含读错误）时 `out` 为空，且不残留调用方旧值。
- 仅使用相对路径 `docs/...`（相对仓库根/cwd），未硬编码任何绝对路径，也未依赖 cwd 之外的路径。
- C++11、`-fno-exceptions -fno-rtti`，全程无异常。

## 2. RED：命令与输出

命令（在 `F:/ai/game_dev` 下执行）：

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

输出（退出码 1）：

```
[0/1] Re-running CMake...
-- Configuring done (0.1s)
FAILED: [code=1] build.ninja F:/ai/game_dev/tests/build/cmake_install.cmake
"D:\Program Files\Python314\Lib\site-packages\cmake\data\bin\cmake.exe" --regenerate-during-build -SF:\ai\game_dev\tests -BF:\ai\game_dev\tests\build

CMake Error at CMakeLists.txt:18 (add_executable):
  Cannot find source file:

    F:/ai/game_dev/source/platform/filesystem_provider.cpp

  Tried extensions .c .C .c++ .cc .cpp .cxx .cu .mpp .m .M .mm .ixx .cppm
  .ccm .cxxm .h .hh .h++ .hm .hpp .hxx .in .txx .f .F .for .f77 .f90
  .f95 .f03 .hip .ispc


CMake Error at CMakeLists.txt:18 (add_executable):
  No SOURCES given to target: core_tests


CMake Generate step failed.  Build files cannot be regenerated correctly.
ninja: error: rebuilding 'build.ninja': subcommand failed
```

结论：测试为 RED（构建失败）。注意实际失败点在 CMake 生成阶段（缺失 `filesystem_provider.cpp`），而非 brief 预期的「编译失败：`platform/iresource_provider.h` 不存在」；原因见「担忧」节。

## 3. GREEN：命令与输出

命令：同上（host 测试命令）。

首次 GREEN 输出（实现完成后，退出码 0）——构建阶段出现一条 MSVC 弃用警告：

```
[0/1] Re-running CMake...
-- Configuring done (0.1s)
-- Generating done (0.2s)
-- Build files have been written to: F:/ai/game_dev/tests/build
[1/4] Building CXX object CMakeFiles\core_tests.dir\test_resource_provider.cpp.obj
[2/4] Building CXX object CMakeFiles\core_tests.dir\F_\ai\game_dev\source\platform\filesystem_provider.cpp.obj
F:\ai\game_dev\source\platform\filesystem_provider.cpp(8): warning C4996: 'fopen': This function or variable may be unsafe. Consider using fopen_s instead. To disable deprecation, use _CRT_SECURE_NO_WARNINGS. See online help for details.
[3/4] Linking CXX executable core_tests.exe
...
[PASS] provider_missing_file_returns_false
[PASS] provider_reads_existing_file
...
119 个测试，0 个失败，0 处断言失败
```

为保持输出干净，在 `filesystem_provider.cpp` 顶部（所有 include 之前）加入 `#define _CRT_SECURE_NO_WARNINGS`（对 devkitPro/GCC 无副作用）。最终 GREEN 输出（提交前最后一次完整运行，退出码 0）：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\F_\ai\game_dev\source\platform\filesystem_provider.cpp.obj
[2/2] Linking CXX executable core_tests.exe
[PASS] diag_no_subscribers_no_crash
...
[PASS] manifest_without_assets_still_loads
[PASS] presentation_cue_at_char_triggers_once
...
[PASS] provider_missing_file_returns_false
[PASS] provider_reads_existing_file
[PASS] state_add_remove_item
...
[PASS] validator_version_mismatch_error
119 个测试，0 个失败，0 处断言失败
```

最后一行：`119 个测试，0 个失败，0 处断言失败`。基线为 117 个测试，新增 2 个，符合预期。无 `[FAIL]`、无 `[ASSERT]`、无编译器警告。

## 4. 提交

```bash
git add source/platform tests/test_resource_provider.cpp tests/CMakeLists.txt Makefile
git commit -m "feat: add resource provider interface and filesystem implementation"
```

- 提交：`fe63d83 feat: add resource provider interface and filesystem implementation`
- 暂存清单（仅这 6 个文件，`git diff --cached --name-status`）：
  - `M Makefile`
  - `A source/platform/filesystem_provider.cpp`
  - `A source/platform/filesystem_provider.h`
  - `A source/platform/iresource_provider.h`
  - `M tests/CMakeLists.txt`
  - `A tests/test_resource_provider.cpp`
- 未 stage / 未修改任何 scratch：`*.obj`、`.workbuddy*/`、`galgame_framework_v31_source.zip`、`.superpowers/`（本报告为任务明确要求新建）。
- 未修改 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md`；未触碰 `H:/code/rea/smjre/`。
- 未改动 `source/core/` 与 `source/presentation/`；未触碰 `docs/framework-game-contract.md`（仅作为测试输入读取）。

## 5. 自审发现

- **完整性**：brief 的 4 个文件创建 + 2 个文件修改全部完成；接口签名与 brief 逐字一致；`read` 使用 `fopen`/`fread`，不含 SDL / `switch.h` 头；失败清空 `out`；C++11 且无异常。
- **质量**：`out.clear()` 置于函数开头，覆盖「打开失败」与「读取中错误」两条失败路径，也避免成功路径残留旧值；`fclose` 在所有返回路径前执行，无句柄泄漏；`size_t count` 与 `out.append(buffer, count)` 正确处理二进制字节（含 NUL）。
- **YAGNI**：未引入缓存、线程安全、路径规范化或额外实现类；`ferror` 检查仅 3 行，服务于 brief 的失败语义，不算过度设计。4 KiB 栈缓冲为流式读取所需。
- **测试卫生**：严格 2 个用例、名称与 brief 一致；缺失文件用例把 `out` 预置为 `"stale"`，真正验证「清空」而非仅验证「为空」；路径均为仓库根相对路径，无硬编码绝对路径；复用现有 `TEST`/`CHECK` 宏，未新增测试框架或 target。
- **构建集成**：`tests/CMakeLists.txt` 仅追加源文件，未新增 `graph_check` target；`Makefile` 的 `SOURCES` 追加 `source/platform`，使 Switch 端也能编入该实现。

## 6. 担忧

1. **RED 的形态与 brief 预期不同**：brief 预期「编译失败，`platform/iresource_provider.h` 不存在」，实际是 CMake 生成阶段因 `source/platform/filesystem_provider.cpp` 不存在而失败。这是 TDD .red 的有效失败（构建无法通过），但严格来说没有走到「编译器报缺头文件」那一步。如需严格对齐，可调整为先只添加测试源文件确认编译失败，再补 cpp。当前实现与测试结果不受影响。
2. **`_CRT_SECURE_NO_WARNINGS` 是为消除 MSVC C4996 而新增的一行**：brief 未提及该宏。它不改变行为、对 GCC 无害，但属于 brief 之外的少量补充；若审查方要求「逐字实现」，可移除并接受构建警告。
3. **测试依赖 cwd 为仓库根**：按 brief「从仓库 root 读 `docs/framework-game-contract.md`」实现为相对路径。若从 `tests/build/` 等其它目录直接运行 `core_tests.exe`，`provider_reads_existing_file` 会失败。host 测试命令从 `F:/ai/game_dev` 运行，故当前通过。未用 `__FILE__` 推导绝对路径，以遵守「不得依赖 cwd 以外的绝对路径」。
4. **Switch 端未实机编译验证**：仅验证了 host MSVC 构建；`Makefile` 的 `source/platform` 追加是按约定推断，未运行 `make clean && make`（无 `DEVKITPRO` 环境且本任务未改剧本/RomFS 内容）。
