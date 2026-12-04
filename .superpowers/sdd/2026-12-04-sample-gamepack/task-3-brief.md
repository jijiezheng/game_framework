### Task 3: 实机打包入口与文档

**Files:**
- Modify: `README.md`
- Modify: `docs/galgame-authoring-guide.md`

**Interfaces:**
- Consumes: Makefile 的 `ROMFS` 变量、`make clean` 与 `game_dev.nro` 构建产物；样例包根 `examples/sample_gamepack`。
- Produces: 文档中的两条验证命令与 M1 边界说明。

- [ ] **Step 1: 验证样例包可打进 nro**

Run:

```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make ROMFS=examples/sample_gamepack 2>&1"
```

Expected: 退出码 0，`game_dev.nro` 产出；构建日志出现 `examples/sample_gamepack/manifest.json`、`script/story.graph.json`、`font/sample.otf` 等写入记录。若本机 libnx 规则不接受命令行 `ROMFS` 覆盖，改用临时暂存脚本（复制样例包到 `romfs/`，构建后在 `trap` 中删除暂存文件并保留 `.gitkeep`），并在报告中说明；不得把生成物提交。

- [ ] **Step 2: 验证工作区干净并恢复默认构建**

Run: `git status --short romfs`
Expected: 无输出（仅已跟踪的 `.gitkeep`）。
随后运行默认构建：

```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1"
```

Expected: 退出码 0，`game_dev.nro` 恢复为不含样例包的默认产物。

- [ ] **Step 3: 更新文档**

在 `README.md` 的“使用”后追加一节，写明：

```bash
# host 冒烟验证（仓库根目录）
cmake --build tests/build -j 4 && ./tests/build/core_tests.exe
# Switch 样例包打包
make clean && make ROMFS=examples/sample_gamepack
```

在 `docs/galgame-authoring-guide.md` 增加“样例资源包”一节：说明它只验证契约与流程，真实剧本由其他项目提供；列出包内目录、覆盖的流程、以及“M1 阶段不真正渲染 scene / 播放音频”的边界。

- [ ] **Step 4: 全量验证**

Run: host 测试命令，随后 Switch 默认构建命令。
Expected: host 最后一行 `0 个失败`；Switch 退出码 0 且产出 nro。

- [ ] **Step 5: 提交**

```bash
git add README.md docs/galgame-authoring-guide.md
git commit -m "docs: document sample game pack verification commands"
```

## 验证命令（所有任务共用）

Host（从 `F:/ai/game_dev` 运行，测试使用仓库相对路径）：

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

Pass criterion: 最后一行 `N 个测试，0 个失败，0 处断言失败`。
