# 仓库内极简样例资源包 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 在仓库内建立一个自包含的极简合规游戏包，并用 host 冒烟测试与 Switch 打包验证证明框架按契约运行。

**Architecture:** 样例包与测试 fixture 分离，独立放在 `examples/sample_gamepack/`；核心通过现有 `GamePack` / manifest 契约加载它，不新增框架接口。验证分两层：host 单测驱动完整状态机到结局，Switch 构建用 `ROMFS` 覆盖把样例包打进 nro 做实机入口检查。

**Tech Stack:** C++11 host 单测（自研 harness）、Python 标准库生成占位 PNG/WAV、`pyftsubset` 生成 OFL 字体子集、devkitA64 `make`。

**Spec:** `docs/superpowers/specs/2026-12-04-sample-gamepack-design.md`

## Global Constraints

- C++11；`-fno-exceptions -fno-rtti`；错误不用异常。
- `source/core/` 不 include 平台头、不解析 `content`，只透传 `content_raw`。
- `source/presentation/` 不得 include `assets.h`、`switch.h` 或 SDL 头。
- `format_version` 当前为 `1`；语义只追加；旧包缺 `assets` 字段必须忽略而不报错。
- manifest 可选 `assets` 字段：`assetId` → 相对包根目录的资源路径。
- 不修改 `H:/code/rea/smjre/`；不修改真实游戏包 `F:/ai/game_dev-gamepack/`（只读字体来源）。
- 不修改 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md`。
- `tests/CMakeLists.txt` 不得添加 `graph_check` target；本计划新增单测由 `tests/test_main.cpp` 直接 `#include`，不改 CMake 源文件列表。
- 剧本或 RomFS 内容变化后必须 `make clean && make`；增量 make 会打包旧数据。
- 样例包总量控制在几十 KB 级；文本用 ASCII；不引入新运行依赖。

## Review Focus

- 旧包缺 `assets` 仍应加载：Task 1 复跑既有 `manifest_without_assets_is_accepted`，样例包不得让解析变严格。
- 锁定选项被提交时必须报错且会话仍停在选项态：Task 2 的 `SubmitPlayerChoice("e_sample_lock")` 断言。
- `visibility_guard` 为假的选项不应出现在玩家可见列表：Task 2 断言 `choices.size() == 2`，隐藏边不呈现。
- `content_raw` 必须原样透传六模块字段：Task 2 断言原始串含 `seList` / `dialogue` 且 `parseContent` 解析出背景、BGM、`at_char` cue。
- 实机打包后 `romfs/` 不得留下生成物：Task 3 在样例构建后检查 `git status --short romfs` 为空（仅 `.gitkeep`）。

---

### Task 1: 样例包骨架与占位资源

**Files:**
- Create: `tests/test_sample_pack.cpp`
- Modify: `tests/test_main.cpp`（在 `test_presentation.cpp` 之后追加 `#include "test_sample_pack.cpp"`）
- Create: `examples/sample_gamepack/manifest.json`
- Create: `examples/sample_gamepack/README.md`
- Create: `tools/make_sample_assets.py`
- Create (generated): `examples/sample_gamepack/font/sample.otf`、`examples/sample_gamepack/font/OFL.txt`、`examples/sample_gamepack/gfx/bg/sample_bg.png`、`examples/sample_gamepack/audio/se_click.wav`、`examples/sample_gamepack/audio/bgm_sample.wav`

**Interfaces:**
- Consumes: `GamePack` / `LoadGamePack(root, provider, out, error)`、`Manifest` / `ResolveAsset(manifest, asset_id, path)`、`JoinPath(root, relative)`、`FilesystemResourceProvider::read(path, out)`。
- Produces: 包根 `examples/sample_gamepack`；manifest 固定值 `title="sample"`、`format_version=1`、`entry="script/story.graph.json"`、`font="font/sample.otf"`、`assets` 键 `bg_sample` / `bgm_sample` / `se_click`，分别指向 `gfx/bg/sample_bg.png` / `audio/bgm_sample.wav` / `audio/se_click.wav`。

- [ ] **Step 1: 写失败测试**

在 `tests/test_sample_pack.cpp` 写两个用例（文件由 `test_main.cpp` 直接包含，不加入 CMake）：

```cpp
TEST(sample_pack_manifest_loads) {
    FilesystemResourceProvider provider;
    GamePack pack;
    std::string error;
    CHECK(LoadGamePack("examples/sample_gamepack", provider, pack, error));
    CHECK(pack.manifest.format_version == 1);
    CHECK(pack.manifest.title == "sample");
    CHECK(pack.manifest.entry == "script/story.graph.json");
    CHECK(pack.manifest.font == "font/sample.otf");
}

TEST(sample_pack_assets_resolve_and_exist) {
    FilesystemResourceProvider provider;
    GamePack pack;
    std::string error;
    CHECK(LoadGamePack("examples/sample_gamepack", provider, pack, error));
    const char *ids[] = {"bg_sample", "bgm_sample", "se_click"};
    for (int i = 0; i < 3; ++i) {
        std::string path;
        CHECK(ResolveAsset(pack.manifest, ids[i], path));
        std::string bytes;
        CHECK(provider.read(JoinPath(pack.root, path), bytes));
        CHECK(!bytes.empty());
    }
    std::string font_bytes;
    CHECK(provider.read(JoinPath(pack.root, pack.manifest.font), font_bytes));
    CHECK(font_bytes.size() > 1024);
}
```

- [ ] **Step 2: 确认 RED**

Run: host 测试命令（见下方“验证命令”）。
Expected: `sample_pack_manifest_loads` 与 `sample_pack_assets_resolve_and_exist` 均为 `[FAIL]`，其余用例通过。缺包时 `LoadGamePack` 返回 false，不要先建包。

- [ ] **Step 3: 生成占位资源**

写 `tools/make_sample_assets.py`（只用 Python 标准库，`zlib` + `struct` 写 64×36 纯色 PNG，`wave` 写 0.05 s 8-bit SE 与 0.2 s BGM），运行它生成两个 WAV 与一个 PNG。

字体从独立包只读取源，执行：

```bash
"/d/Program Files/Python314/Scripts/pyftsubset" \
  "F:/ai/game_dev-gamepack/font/NotoSansSC.otf" \
  --unicodes=U+0020-007E --layout-features='*' \
  --output-file="F:/ai/game_dev/examples/sample_gamepack/font/sample.otf"
```

把 Noto CJK 的 OFL 1.1 许可全文与版权声明写入 `examples/sample_gamepack/font/OFL.txt`（来源：`https://raw.githubusercontent.com/notofonts/noto-cjk/main/Sans/LICENSE`）。不得修改独立包里的源字体。

- [ ] **Step 4: 写 manifest 与说明**

`examples/sample_gamepack/manifest.json` 固定为：

```json
{"format_version":1,"title":"sample","entry":"script/story.graph.json","font":"font/sample.otf","bg_dir":"gfx/bg/","audio_dir":"audio/","assets":{"bg_sample":"gfx/bg/sample_bg.png","bgm_sample":"audio/bgm_sample.wav","se_click":"audio/se_click.wav"},"framework_min":"3.1.0"}
```

`examples/sample_gamepack/README.md` 写明：此包只用于验证框架，不是游戏内容；含资源来源与再生成命令。

- [ ] **Step 5: 接入测试入口并确认 GREEN**

在 `tests/test_main.cpp` 的 `#include "test_presentation.cpp"` 后追加 `#include "test_sample_pack.cpp"`；运行 host 测试。
Expected: 两个新用例 `[PASS]`，总数比原来多 2，最后一行 `0 个失败`。

- [ ] **Step 6: 提交**

```bash
git add examples/sample_gamepack tests/test_sample_pack.cpp tests/test_main.cpp tools/make_sample_assets.py
git commit -m "feat: add minimal sample game pack with assets"
```

---

### Task 2: 样例剧本与完整流程冒烟测试

**Files:**
- Create: `examples/sample_gamepack/script/story.graph.json`
- Modify: `tests/test_sample_pack.cpp`

**Interfaces:**
- Consumes: `LoadGraphFromPack(pack, provider, graph, error)`、`ValidateGraph(graph)`、`Session`、`StepUntilSuspendOrEnd` / `SubmitAdvance` / `SubmitPlayerChoice`、`presentation::parseContent`。
- Produces: 固定节点 `SMP_01`（presentation，入口）、`SMP_CHOICE`（presentation）、`SMP_ROUTER`（router，带 `fallback_target_id`）、`SMP_02`（presentation）、`SMP_END`（terminal，`ending_id="END_SAMPLE"`）；固定边 `e_sample_1`（auto）、`e_sample_take`（choice，priority 2）、`e_sample_lock`（choice，priority 1）、`e_sample_hidden`（choice，`visibility_guard` 为假）、`e_sample_route`（auto，带 guard）、`e_sample_2`（auto）。

- [ ] **Step 1: 写失败测试**

在 `tests/test_sample_pack.cpp` 追加三个用例；断言值如下：

```cpp
TEST(sample_pack_graph_validates_clean) {
    // LoadGamePack + LoadGraphFromPack 成功后：
    const ValidationReport report = ValidateGraph(graph);
    CHECK(!report.HasError());
    CHECK(report.issues.empty());
}

TEST(sample_pack_flow_covers_choice_guard_and_ending) {
    // 初始 step：Kind::NeedAdvance、node_id=="SMP_01"
    // parseContent(step.content_raw) 断言：
    //   valid；dialogue.text=="SAMPLE line one"；
    //   scene.background.asset_id=="bg_sample"；audio.bgm.asset_id=="bgm_sample"；
    //   audio.se_list.size()==1；se_list[0].asset_id=="se_click"；
    //   se_list[0].mode==SeTriggerMode::AtChar；se_list[0].char_index==3
    //   media.title_card.present；interaction.choice_style=="list"；system_flags.save_enabled
    // SubmitAdvance -> NeedChoice，node_id=="SMP_CHOICE"，choices.size()==2
    //   choices[0].edge_id=="e_sample_take"，selectable
    //   choices[1].edge_id=="e_sample_lock"，!selectable，locked_hint=="LOCKED"
    // SubmitPlayerChoice("e_sample_lock") -> Kind::Error，且再次 StepUntilSuspendOrEnd 仍 NeedChoice
    // SubmitPlayerChoice("e_sample_take") -> NeedAdvance，node_id=="SMP_02"
    //   session.state.flags["took_path"]==true；collections["items"].count("sample_item")==1
    // SubmitAdvance -> Ended，ending_id=="END_SAMPLE"
}
```

第三个用例 `sample_pack_hidden_choice_not_presented` 复用同步流程，断言 `e_sample_hidden` 不在 `choices` 中（`choices.size()==2`）。实现时把测试写成实际 `CHECK` 语句，不要留下注释式断言。

- [ ] **Step 2: 确认 RED**

Run: host 测试命令。Expected: 三个新用例 `[FAIL]`（缺剧本文件）。

- [ ] **Step 3: 实现样例图**

创建 `examples/sample_gamepack/script/story.graph.json`，`version="3.1"`、`entry_node_id="SMP_01"`、`global_fallback_target_id="SMP_END"`。结构与关键字段：

| 节点 | kind | content | fallback_target_id |
| --- | --- | --- | --- |
| `SMP_01` | presentation | 六模块齐全的样例 content（见下） | `SMP_END` |
| `SMP_CHOICE` | presentation | `dialogue.text="SAMPLE choose"` | `SMP_END` |
| `SMP_ROUTER` | router | 无 content | `SMP_END` |
| `SMP_02` | presentation | `dialogue.text="SAMPLE final line"` | `SMP_END` |
| `SMP_END` | terminal | 无 content，`ending_id="END_SAMPLE"` | — |

`SMP_01.content` 用 v3.1 字段名：`dialogue.speaker="SAMPLE"`、`dialogue.text="SAMPLE line one"`、`scene.background.assetId="bg_sample"`（含 `transition`）、`audio.bgm.assetId="bgm_sample"`（含 `policy`/`fadeMs`/`loop`）、`audio.seList[0].assetId="se_click"` 且 `trigger.mode="at_char"` / `charIndex=3` / `onSkipPolicy="play_all"`、`media.titleCard`、`interaction.choiceStyle="list"`、`systemFlags.saveEnabled=true`。不写任何旧式字段。

`declarations` 写 `flags:["took_path"]`、`vars:{"affinity":0}`、`collections:["items"]`。边字段：

- `e_sample_1`: auto `SMP_01 → SMP_CHOICE`。
- `e_sample_take`: choice `SMP_CHOICE → SMP_ROUTER`，`label="Take the path"`、`priority=2`、`locked_hint="OPEN"`，`guard` 用 `flag took_path == false`（缺省值 false），`effects` 为 `set_flag took_path=true` 与 `add_item items="sample_item"`。`locked_hint` 必填：校验器对任何非字面真 guard 的选项都要求锁定提示，即使它当前可选。
- `e_sample_lock`: choice `SMP_CHOICE → SMP_END`，`label="Locked path"`、`priority=1`、`locked_hint="LOCKED"`，`guard` 用 `var affinity >= 5`。
- `e_sample_hidden`: choice `SMP_CHOICE → SMP_END`，`label="Hidden path"`，`visibility_guard` 用 `flag took_path == true`（初始为假）。
- `e_sample_route`: auto `SMP_ROUTER → SMP_02`，`guard` 用 `flag took_path == true`。
- `e_sample_2`: auto `SMP_02 → SMP_END`。

guard 写法沿用仓库既有格式，例如：

```json
{"id":"g_take","kind":"cmp","left":{"ns":"flag","key":"took_path","default_value":false},"op":"eq","right":{"is_ref":false,"value":false}}
```

effect 写法：`{"op":"set_flag","key":"took_path","value":true}`、`{"op":"add_item","key":"items","value":"sample_item"}`。比较符只用 `eq` / `ge`。

- [ ] **Step 4: 确认 GREEN**

Run: host 测试命令。Expected: 三个新用例 `[PASS]`；`sample_pack_graph_validates_clean` 的 `issues.empty()` 成立（不能有 `LOCKED_WITHOUT_HINT`、`ROUTER_WITHOUT_FALLBACK`、`MULTIPLE_UNCONDITIONAL_AUTO` 等告警）。

- [ ] **Step 5: 提交**

```bash
git add examples/sample_gamepack/script/story.graph.json tests/test_sample_pack.cpp
git commit -m "feat: add sample story graph and end-to-end smoke tests"
```

---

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
