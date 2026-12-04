# Task 3 报告：Fixture 游戏包与 GamePack 加载器

## 结果

- 状态：DONE_WITH_CONCERNS（唯一疑虑：brief Step 6 的 `git add` 命令遗漏 `tests/fixture_game_bad`，已由 controller 裁定补加）
- 分支：`platform-m0-m1`
- 起点 HEAD：`fe63d83`
- 提交：`6f454cb feat: add fixture game pack and manifest-driven loader`
- 测试：123 个测试，0 个失败，0 处断言失败（含新增 4 个 gamepack 用例）

## 基线（改动前）

```bash
cd /f/ai/game_dev
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe" | tail -3
```

```
ninja: no work to do.
[PASS] validator_unreachable_node_warning
[PASS] validator_version_mismatch_error
119 个测试，0 个失败，0 处断言失败
```

## Step 1：fixture 游戏包

已创建（路径均相对仓库 root `F:/ai/game_dev`）：

- `tests/fixture_game/manifest.json` —— 按 brief 固定内容逐字写入
- `tests/fixture_game_bad/manifest.json` —— 按 brief 固定内容逐字写入，`entry` 指向不存在的 `script/missing.graph.json`
- `tests/fixture_game/script/story.graph.json` —— 最小图：`version="3.1"`、`entry_node_id="FIX_01"`、`global_fallback_target_id="FIX_END"`；节点 `FIX_01`（presentation，`content={"speaker":"fixture","dialogue":{"text":"第一行\n第二行"}}`，`fallback_target_id="FIX_END"`）与 `FIX_END`（terminal，`ending_id="END_FIXTURE"`）；一条 `mode="auto"` 边 `e_fix_auto`；`declarations` 为 `flags/vars/collections` 三个空集合；`endings=[]`
- `tests/fixture_game/audio/se_click.wav` —— 占位文件，`wc -c` 校验为 **1 字节**，不解码

`content` 中的 `"speaker":"fixture"` 按 controller 裁定加入（fixture 专用合成值，非真实游戏名）。JSON 文件里换行写为单个 `\n` 转义，经 `LoadGraph` 解码为真实换行，`content_raw` 的 `dump()` 再转义回 `第一行\n第二行`，`"第一行"` 子串保持不变。

该图满足 `LoadGraph` 的全部结构要求，且按 `validator.cpp` 逐条核对无错误：入口/兜底目标/边两端均存在，两节点均可达，非终结节点有唯一恒真 auto 出边，无重复边、无结局规则引用。

## Step 2/3：RED

新增 `tests/test_gamepack.cpp` 四个用例（`gamepack_loads_fixture`、`gamepack_graph_preserves_content_raw`、`gamepack_missing_script_reports_error`、`gamepack_advances_to_ending`），并在 `tests/CMakeLists.txt` 追加 `test_gamepack.cpp` 与 `../source/gamepack/game_pack.cpp`。

命令（同上 host 命令，`cmake --build ... -j 4`）：

```
[0/1] Re-running CMake...
-- Configuring done (0.1s)
FAILED: [code=1] build.ninja F:/ai/game_dev/tests/build/cmake_install.cmake 
"D:\Program Files\Python314\Lib\site-packages\cmake\data\bin\cmake.exe" --regenerate-during-build -SF:\ai\game_dev\tests -BF:\ai\game_dev\tests\build
BUILD_EXIT=1
```

stderr：

```
CMake Error at CMakeLists.txt:18 (add_executable):
  Cannot find source file:

    F:/ai/game_dev/source/gamepack/game_pack.cpp

  Tried extensions .c .C .c++ .cc .cpp .cxx .cu .mpp .m .M .mm .ixx .cppm
  .ccm .cxxm .h .hh .h++ .hm .hpp .hxx .in .txx .f .F .for .f77 .f90
  .f95 .f03 .hip .ispc


CMake Error at CMakeLists.txt:18 (add_executable):
  No SOURCES given to target: core_tests

CMake Generate step failed.  Build files cannot be regenerated correctly.
ninja: error: rebuilding 'build.ninja': subcommand failed
```

RED 成立。注意：brief Step 3 预期「编译失败，`gamepack/game_pack.h` 不存在」，实际在更早的 CMake generate 阶段因 `game_pack.cpp` 不存在而失败；根因相同（加载器尚未实现），仍为有效 RED。

## Step 4/5：实现与 GREEN

新增 `source/gamepack/game_pack.h` / `source/gamepack/game_pack.cpp`，签名与 brief 完全一致：

- `bool LoadGamePack(const std::string &root, const IResourceProvider &provider, GamePack &out, std::string &error)`
- `bool LoadGraphFromPack(const GamePack &pack, const IResourceProvider &provider, Graph &out, std::string &error)`

实现要点：
- `LoadGamePack`：`provider.read(JoinPath(root, "manifest.json"))` → `LoadManifest`；成功后填 `root` / `manifest`
- `LoadGraphFromPack`：`provider.read(JoinPath(pack.root, pack.manifest.entry))` → `LoadGraph`；把 `Status` 映射为 `bool` + `error`
- 所有失败路径写入非空 `error` 并返回 false；成功时清空 `error`；失败时 `out` 保持不变
- **从未解析或改写 `content`**；`source/core/` 未做任何修改
- `Makefile` 的 `SOURCES` 追加 `source/gamepack`

GREEN 命令（host 命令，含 `| grep -E 'gamepack|个测试'` 仅作输出过滤）：

```
[0/1] Re-running CMake...
-- Configuring done (0.1s)
-- Generating done (0.2s)
-- Build files have been written to: F:/ai/game_dev/tests/build
[1/4] Building CXX object CMakeFiles\core_tests.dir\test_gamepack.cpp.obj
[2/4] Building CXX object CMakeFiles\core_tests.dir\F_\ai\game_dev\source\gamepack\game_pack.cpp.obj
[3/4] Linking CXX executable core_tests.exe
[PASS] gamepack_advances_to_ending
[PASS] gamepack_graph_preserves_content_raw
[PASS] gamepack_loads_fixture
[PASS] gamepack_missing_script_reports_error
123 个测试，0 个失败，0 处断言失败
TEST_EXIT=0
```

提交前完整套件（未过滤输出，最后 6 行）：

```
ninja: no work to do.
[PASS] validator_single_unconditional_auto_is_fine
[PASS] validator_undeclared_flag_ref_error
[PASS] validator_undeclared_symbol_ns_variants
[PASS] validator_unreachable_node_warning
[PASS] validator_version_mismatch_error
123 个测试，0 个失败，0 处断言失败
```

## 改动文件（共 9 个）

| 文件 | 动作 |
| --- | --- |
| `tests/fixture_game/manifest.json` | 新增 |
| `tests/fixture_game_bad/manifest.json` | 新增 |
| `tests/fixture_game/script/story.graph.json` | 新增 |
| `tests/fixture_game/audio/se_click.wav` | 新增（1 字节） |
| `source/gamepack/game_pack.h` | 新增 |
| `source/gamepack/game_pack.cpp` | 新增 |
| `tests/test_gamepack.cpp` | 新增（4 个用例） |
| `tests/CMakeLists.txt` | 修改：追加 1 个测试源 + 1 个实现源 |
| `Makefile` | 修改：`SOURCES` 追加 `source/gamepack` |

提交清单（`git diff --cached --name-status`）与上表一致；未暂存任何 scratch（`*.obj`、`.workbuddy*/`、`galgame_framework_v31_source.zip`、`.superpowers/`）。提交后 `git status --short` 仅显示上述未跟踪 scratch。

## 自查

- **完整性**：brief 的 4 个用例逐字覆盖（`NeedAdvance`/`FIX_01`/`speaker`/`第一行`、`Ended`/`END_FIXTURE`、`LoadGamePack` true + `LoadGraphFromPack` false + 非空 error、title/root 断言）；fixture 文件与固定 JSON 逐字一致；WAV 为 1 字节。
- **质量**：加载器只做读取 + 委托 `LoadManifest`/`LoadGraph`，不解析 `content`；`Status` 正确映射为 `bool`；失败时 `out` 不变、`error` 非空。
- **YAGNI**：无额外抽象、无冗余字段、无投机性错误码映射；测试不引入多余辅助函数（Session 的 `diag` 为 null-safe，省略了诊断总线样板）。
- **测试卫生**：测试使用仓库 root 下的相对路径（与 host 命令工作目录匹配）；未添加 `graph_check` target；未修改 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md` 或 `H:/code/rea/smjre/`；未迁出真实游戏数据。
- **约束核对**：C++11 / `-fno-exceptions -fno-rtti` 由现有 CMake/MSVC 配置保证；`source/core/` 零改动；`source/presentation/` 零改动；`format_version` 仍为 1，`assets` 缺失容忍由 Task 1 的 `LoadManifest` 提供，本任务未触碰。

## 疑虑 / 备注

1. **提交命令遗漏 bad fixture（已裁定并处理）**：brief Step 6 的 `git add` 只列出 `tests/fixture_game`，不含 `tests/fixture_game_bad`，但后者在 Files 清单中要求创建且被 `gamepack_missing_script_reports_error` 依赖。已向 controller 确认并补加 `tests/fixture_game_bad`，提交为 9 个文件而非命令字面的 8 个。这是对 Step 6 命令的**有意偏离**，目的是保证干净检出下测试可通过。
2. **RED 阶段表现与 brief 预测不同**：实际在 CMake generate 阶段失败（缺 `game_pack.cpp`），而非编译阶段报缺 `game_pack.h`；根因一致，不影响 TDD 结论。
3. **fixture manifest 中的 `font`/`bg_dir` 路径对应的文件/目录并不存在**：按 brief 固定内容保留，本任务 4 个用例均不读取这些路径。
4. **仅运行 host 测试**：未执行 Switch 侧 `make clean && make`；本任务新增剧本位于 `tests/fixture_game/` 而非 `romfs/`，该约束不适用。未修改任何 RomFS 数据。
