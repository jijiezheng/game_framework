# Task 1 报告：样例包骨架与占位资源

Status: DONE

提交：`fe13d0e feat: add minimal sample game pack with assets`

## 控制器预检裁定的执行说明（重要）

按控制器预检裁定，brief Step 1 写 `tests/test_sample_pack.cpp` 的同时，**已提前**在
`tests/test_main.cpp` 的 `#include "test_presentation.cpp"` 之后追加
`#include "test_sample_pack.cpp"`。否则两个新用例不会参与编译，Step 2 的 RED 不可观测。
因此 brief Step 5 的 include 改动被提前到 Step 1，Step 5 退化为**只确认 GREEN**。
这一偏离已在代码中以注释说明，测试入口不新增 CMake 源文件，与仓库既有约定一致。

## 验证命令

每个 shell 均显式导出环境变量（vcvars 不自动继承）：

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cd /f/ai/game_dev
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

基线（修改前）：`ninja: no work to do.` + `123 个测试，0 个失败，0 处断言失败`。

## Step 2 RED 原始输出片段

构建成功重编 `test_main.cpp`（包此时尚未创建）：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
[2/2] Linking CXX executable core_tests.exe
```

两个新用例均失败，其余用例通过：

```
  [ASSERT] F:\ai\game_dev\tests\test_sample_pack.cpp:25: LoadGamePack("examples/sample_gamepack", provider, pack, error)
  [ASSERT] F:\ai\game_dev\tests\test_sample_pack.cpp:29: ResolveAsset(pack.manifest, ids[i], path)
  [ASSERT] F:\ai\game_dev\tests\test_sample_pack.cpp:31: provider.read(JoinPath(pack.root, path), bytes)
  [ASSERT] F:\ai\game_dev\tests\test_sample_pack.cpp:32: !bytes.empty()
  ...
[FAIL] sample_pack_assets_resolve_and_exist (12 处断言失败)
  [ASSERT] F:\ai\game_dev\tests\test_sample_pack.cpp:14: LoadGamePack("examples/sample_gamepack", provider, pack, error)
  [ASSERT] F:\ai\game_dev\tests\test_sample_pack.cpp:15: pack.manifest.format_version == 1
  [ASSERT] F:\ai\game_dev\tests\test_sample_pack.cpp:16: pack.manifest.title == "sample"
  [ASSERT] F:\ai\game_dev\tests\test_sample_pack.cpp:17: pack.manifest.entry == "script/story.graph.json"
  [ASSERT] F:\ai\game_dev\tests\test_sample_pack.cpp:18: pack.manifest.font == "font/sample.otf"
[FAIL] sample_pack_manifest_loads (5 处断言失败)
125 个测试，2 个失败，17 处断言失败
```

RED 命令退出码 1（预期：测试失败）。

## Step 5 GREEN 原始输出片段

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
[2/2] Linking CXX executable core_tests.exe
[PASS] sample_pack_assets_resolve_and_exist
[PASS] sample_pack_manifest_loads
125 个测试，0 个失败，0 处断言失败
```

最终校验（去掉注释后再跑一次）：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
[2/2] Linking CXX executable core_tests.exe
[PASS] sample_pack_assets_resolve_and_exist
[PASS] sample_pack_manifest_loads
125 个测试，0 个失败，0 处断言失败
```

总数由 123 增至 125（+2），最后一行 `0 个失败`。

## 资源生成与校验

- `tools/make_sample_assets.py` 仅用标准库：`zlib` + `struct` 生成 64×36 RGB 纯色 PNG，`wave` 生成两个 8-bit 单声道正弦占位音。首次运行因 `audio/` 目录不存在报 `FileNotFoundError`，已在 `make_wav` 中补 `os.makedirs` 后重跑成功（已修复，非遗留问题）。
- 字体：`pyftsubset` 对独立包的 `NotoSansSC.otf` 只读子集化，输出 56,828 字节 `OTTO` 字体；源字体未改动。
- 许可：`curl` 从 brief 指定 URL 取得 OFL 1.1 全文（HTTP 200，4,301 字节），另从源字体 name 表读取版权声明 `© 2014-2021 Adobe (http://www.adobe.com/).` 与 `Noto is a trademark of Google Inc.`，置于文件顶部。网络可用，许可文件未省略。
- 二进制校验：PNG 头部/尺寸/IDAT 解压长度、两个 WAV 的帧数/采样率/位深/时长、OTF 魔数、OFL 关键字均通过。

## 文件清单

提交包含（10 个文件）：

| 文件 | 说明 |
| --- | --- |
| `tests/test_sample_pack.cpp` | 两个新用例（由 test_main.cpp 直接包含） |
| `tests/test_main.cpp` | 在 `test_presentation.cpp` include 后追加 `test_sample_pack.cpp` include |
| `tools/make_sample_assets.py` | 标准库资源生成脚本 |
| `examples/sample_gamepack/manifest.json` | brief 固定内容 |
| `examples/sample_gamepack/README.md` | 用途、资源来源、再生成命令 |
| `examples/sample_gamepack/font/sample.otf` | 字体子集（56,828 字节） |
| `examples/sample_gamepack/font/OFL.txt` | OFL 1.1 全文 + 版权声明（4,494 字节） |
| `examples/sample_gamepack/gfx/bg/sample_bg.png` | 64×36 纯色 PNG（117 字节） |
| `examples/sample_gamepack/audio/se_click.wav` | 0.05 s / 8-bit（444 字节） |
| `examples/sample_gamepack/audio/bgm_sample.wav` | 0.2 s / 8-bit（1,644 字节） |

未创建 `script/story.graph.json`：按 brief 与上下文，该脚本由任务 2 创建，本任务无需它；本任务的测试只调用 `LoadGamePack`，不调用 `LoadGraphFromPack`。

## 自审发现

1. 完整性：brief 列出的全部文件均已创建；manifest 与测试代码逐字采用 brief 给定值。
2. 测试有效性：`sample_pack_manifest_loads` 校验 `LoadGamePack` 成功及 4 个 manifest 字段精确值；`sample_pack_assets_resolve_and_exist` 校验 3 个 asset id 可解析、对应文件可读取且非空、字体文件 >1024 字节。确实验证行为，非占位断言。
3. 不过度构建：未新增 CMake 源文件、未改框架代码、未改独立字体包；生成脚本保持单文件、标准库。
4. 质量清理：提交前将 `test_main.cpp` 中带流程说明的注释简化为与既有风格一致的一行注释，并重跑 GREEN 确认。
5. 提交范围：`git add` 仅包含上述 10 个文件；仓库中既有的 `.obj`、`.superpowers/` 等未跟踪文件未被纳入提交。

## 问题

- 无阻塞问题。网络可用，`OFL.txt` 按 URL 获取并补充版权声明，未省略。
- 环境观察：Step 2 的 RED 命令输出末尾被附加一条沙箱提示文本，但命令实际已完整执行并输出预期的 RED 结果与退出码 1，不影响判定。
