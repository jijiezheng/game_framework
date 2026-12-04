# Task 3 报告：实机打包入口与文档

分支 `sample-gamepack`，BASE `7c31ab2`。本任务未改框架代码，只做样例包打包验证、工作区清洁与默认构建恢复、文档更新。

## Step 1：验证样例包可打进 nro

命令（devkitPro MSYS2 shell，唯一可靠入口）：

```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make ROMFS=examples/sample_gamepack 2>&1"
```

结果：**退出码 0**，`game_dev.nro` 产出。`ROMFS` 命令行覆盖在本机 libnx 规则下**生效**，无需临时暂存脚本。日志关键行（原始输出）：

```
assets.cpp
...
manifest.cpp
filesystem_provider.cpp
game_pack.cpp
linking game_dev.elf
built ... game_dev.nacp
Visiting directories...
Calculating metadata...
Writing F:/ai/game_dev/examples/sample_gamepack/README.md to RomFS image...
Writing F:/ai/game_dev/examples/sample_gamepack/audio/bgm_sample.wav to RomFS image...
Writing F:/ai/game_dev/examples/sample_gamepack/audio/se_click.wav to RomFS image...
Writing F:/ai/game_dev/examples/sample_gamepack/font/OFL.txt to RomFS image...
Writing F:/ai/game_dev/examples/sample_gamepack/font/sample.otf to RomFS image...
Writing F:/ai/game_dev/examples/sample_gamepack/gfx/bg/sample_bg.png to RomFS image...
Writing F:/ai/game_dev/examples/sample_gamepack/manifest.json to RomFS image...
Writing F:/ai/game_dev/examples/sample_gamepack/script/story.graph.json to RomFS image...
built ... game_dev.nro
EXIT_CODE=0
```

期望的 `examples/sample_gamepack/manifest.json`、`script/story.graph.json`、`font/sample.otf` 等写入记录全部出现（样例包 8 个文件全部进入 RomFS 镜像）。

产物与清洁检查（原始输出）：

```
=== nro ===
-rw-r--r-- 1 Admin 197121 9572013 Dec  4 13:31 game_dev.nro
=== romfs status ===
(empty above = clean)
=== romfs tree ===
romfs/.gitkeep
```

## Step 2：验证工作区干净并恢复默认构建

命令：

```bash
git status --short romfs
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1"
```

`git status --short romfs` 原始结果：**无输出**（仅已跟踪的 `.gitkeep`）。

默认构建退出码 **0**，日志关键行：

```
assets.cpp
...
linking game_dev.elf
built ... game_dev.nacp
Visiting directories...
Calculating metadata...
Writing F:/ai/game_dev/romfs/.gitkeep to RomFS image...
built ... game_dev.nro
EXIT_CODE=0
```

仅 `romfs/.gitkeep` 进入镜像，样例包未进入，默认产物已恢复。构建后复核（原始输出）：

```
=== nro ===
-rw-r--r-- 1 Admin 197121 9501541 Dec  4 13:33 game_dev.nro
=== romfs status (must be empty) ===
=== end ===
```

`game_dev.nro` 从 9,572,013 字节回落到 9,501,541 字节，与默认包内容一致。

## Step 3：更新文档

改动文件：

1. `README.md` —— 在“使用”之后新增 `## 验证样例包` 一节，含 brief 指定的两条命令（host 冒烟、Switch 样例包打包），并说明 `ROMFS` 只覆盖本次构建、`romfs/` 保持干净、恢复默认产物用 `make clean && make`、host 测试需导出 MSVC `INCLUDE`/`LIB` 以及 Switch 打包必须走 devkitPro MSYS2 shell。
2. `docs/galgame-authoring-guide.md` —— §1 末尾加一句指向新节的交叉引用；文末新增 `## 10. 样例资源包（`examples/sample_gamepack/`）`，含：
   - 10.1 包内目录（manifest / script / font+OFL / gfx/bg / audio 两类 WAV，尺寸与来源）；
   - 10.2 覆盖的流程（manifest 加载契约、ResolveAsset、入口→auto→choice（可选/锁定/隐藏）→router→presentation→terminal 结局，effects 覆盖 set_flag/add_item，content 六块声明）；
   - 10.3 边界（M1 不真正渲染 scene、不播放音频，playSe 仅打日志，验证的是契约与流程闭环）；
   - 10.4 两条验证命令与 `romfs/` 清洁要求。
   - 明确“只验证契约与流程、真实剧本由其他项目提供（`F:/ai/game_dev-gamepack/`，转换器在 `H:/code/rea/smjre/`）”。

## Step 4：全量验证

### Host 测试

命令（环境变量显式导出，vcvars 不继承）：

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

原始输出片段：

```
ninja: no work to do.
[PASS] diag_no_subscribers_no_crash
...
[PASS] sample_pack_assets_resolve_and_exist
[PASS] sample_pack_flow_covers_choice_guard_and_ending
[PASS] sample_pack_graph_validates_clean
[PASS] sample_pack_hidden_choice_not_presented
[PASS] sample_pack_manifest_loads
...
[PASS] validator_version_mismatch_error
128 个测试，0 个失败，0 处断言失败
HOST_EXIT=0
```

### Switch 默认构建

命令同 Step 2。原始输出关键行：

```
linking game_dev.elf
built ... game_dev.nacp
Visiting directories...
Calculating metadata...
Writing F:/ai/game_dev/romfs/.gitkeep to RomFS image...
built ... game_dev.nro
SWITCH_EXIT=0
=== romfs status ===
=== nro ===
-rw-r--r-- 1 Admin 197121 9501541 Dec  4 13:35 /f/ai/game_dev/game_dev.nro
```

退出码 0、产出 nro、`git status --short romfs` 无输出。

## Step 5：提交

```bash
git add README.md docs/galgame-authoring-guide.md
git commit -m "docs: document sample game pack verification commands"
```

（提交结果见最终回复。）

## 文件清单

| 文件 | 性质 | 说明 |
| --- | --- | --- |
| `README.md` | 修改 | 新增“验证样例包”一节（2 条命令 + 环境/清洁说明） |
| `docs/galgame-authoring-guide.md` | 修改 | §1 交叉引用 + 新增 §10“样例资源包” |
| `game_dev.nro` | 构建产物（不提交） | Step 1 样例包版 9,572,013 B；Step 2/4 默认版 9,501,541 B |
| `romfs/.gitkeep` | 未改动 | `romfs/` 唯一文件，始终干净 |
| `examples/sample_gamepack/` | 未改动 | Task 1/2 产物，本任务只验证打包 |

## 自审发现

已读 `git diff -- README.md docs/galgame-authoring-guide.md`，逐条核对：

1. **完整性**：brief Step 3 要求的全部要素到位——两条命令逐字一致、示例包只验证契约与流程、真实剧本由其他项目提供、包内目录、覆盖流程、M1 不渲染 scene / 不播放音频的边界。
2. **事实核对**：指南中“5 节点 / 6 边”与 `story.graph.json` 实际内容一致；三类选项（可选 / guard 锁定 / visibility_guard 隐藏）与 `set_flag`/`add_item` effects 均能在图中逐一对应；“playSe 仅打日志”与指南 §4.3 既有表述一致。
3. **修正**：初稿把示例包用途写成“只有两个”（含“给新作者范例”），与“只验证契约与流程”的措辞略冲突，已改为“核心用途是验证；目录结构可作参考”。
4. **不过度构建**：未改框架代码、未重排指南既有章节号、未新增文件（仅本报告）；`romfs/` 与 `.gitkeep` 保持原样。
5. **diff 干净**：仅两处文档改动，无空白/格式异常（git 提示 LF→CRLF 属仓库既有 autocrlf 行为）。

## 问题

无。未使用临时暂存脚本（`ROMFS` 命令行覆盖在本机生效），未产生需要清理的生成物提交。

## 修正（全分支审查 Minor）

分支审查发现 `examples/sample_gamepack/README.md` 与 Task 2 已加入的剧本不符，已修正并单独提交。

- **改动**：仅 `examples/sample_gamepack/README.md`（+3/-2）。用途描述改为「验证 manifest/资源/图加载与完整状态机契约，不是游戏内容、不含真实剧本」，并补上完整状态机冒烟流程；删除「`script/story.graph.json` 由后续任务创建、本包暂不提供」的错误表述，改为「随包提供的极小 v3.1 剧本图（5 节点 / 6 边）」；目录树补入 `script/story.graph.json`。与 `docs/galgame-authoring-guide.md` §10 一致。资源来源、再生成命令、OFL 许可三段未动；未改框架代码、未改其它文档、未重生成资源。
- **核对**：`git diff` 确认仅此一处改动（1 file changed, 3 insertions(+), 2 deletions(-)）。Host 测试按本报告 Step 4 的环境变量导出方式重跑：`ninja: no work to do.`，128 个测试 0 失败 0 断言失败，`HOST_EXIT=0`，无回归。
- **提交**：`b628c8b3dc604abfd1219394f0ceba9e4f1ed31a`（`docs: update sample gamepack README to reflect bundled script`）。
