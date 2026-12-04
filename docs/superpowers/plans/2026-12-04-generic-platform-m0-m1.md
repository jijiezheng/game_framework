# Generic Galgame Platform M0-M1 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 把当前仓库从“绑定一款游戏的演示工程”改造成平台边界清晰的通用 Galgame 平台：契约支持 manifest 资源映射，框架通过 manifest + `IResourceProvider` 加载游戏包，真实游戏数据迁出，测试改用 fixture 包。

**Architecture:** 先扩展 manifest 契约并实现平台无关的 manifest 解析器与资源提供者接口，再建立最小 fixture 游戏包验证“换包不改框架代码”，最后把真实数据迁到独立游戏包目录并让 `main.cpp` 从 manifest 读取入口。核心六模块保持不变；表现层平台化解耦与 M2-M5 另立计划。

**Tech Stack:** C++11、nlohmann/json（header-only）、SDL2/libnx（仅平台组装层）、CMake+Ninja+MSVC（host 测试）、devkitPro MSYS2（Switch 构建）。

**Spec:** `docs/superpowers/specs/2026-12-04-generic-platform-design.md`

**Scope:** 本计划只覆盖设计文档的 M0（契约固化）与 M1（资源边界）。M2-M5 在本文验收后另立计划。

## Global Constraints

- C++11；`-fno-exceptions -fno-rtti`；错误不用异常。
- `source/core/` 不 include 平台头、不解析 `content`，只透传 `content_raw`。
- `source/presentation/` 不得 include `assets.h`、`switch.h` 或 SDL 头（本计划先建立接口，M2 再完成剥离）。
- `format_version` 当前为 `1`；语义只追加；旧包缺 `assets` 字段必须忽略而不报错。
- manifest 新增可选 `assets` 字段：`assetId` → 相对包根目录的资源路径。
- 不修改 `H:/code/rea/smjre/`；不修改 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md`。
- 真实游戏数据迁出目标：`F:/ai/game_dev-gamepack/`，不删除迁移器项目中的任何文件。
- `tests/CMakeLists.txt` 不得添加 `graph_check` target；新增测试直接作为 `core_tests` 源文件加入。
- 剧本或 RomFS 内容变化后必须 `make clean && make`，增量 make 会打包旧数据。

Host 测试命令（在 `F:/ai/game_dev` 根目录执行，沿用本机 MSVC 环境）：

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

通过标准：末行 `N 个测试，0 个失败，0 处断言失败`。

Switch 构建命令：

```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1"
```

通过标准：退出码 0，`game_dev.nro` 产出；本计划不要求 nro 内含游戏包数据。

## Review Focus

以下五类输入最容易在契约边界被猜错，每项都绑定到具体测试：

1. `format_version` 不受支持时必须明确报错，不得静默降级 → Task 1 `manifest_unsupported_version_returns_error`。
2. 旧游戏包没有 `assets` 字段时必须照常加载 → Task 1 `manifest_without_assets_still_loads`。
3. `assetId` 不存在时返回 false，不得崩溃或返回空路径当作成功 → Task 1 `manifest_missing_asset_returns_false`。
4. 核心不得解析 `content`；游戏包加载后 `content_raw` 必须原样保留 → Task 3 `gamepack_preserves_content_raw`。
5. manifest 指向的剧本文件缺失时必须由 `LoadGamePack` 报错，不得静默生成空图 → Task 3 `gamepack_missing_script_reports_error`。

---

### Task 1: Manifest 契约与解析器

**Files:**
- Modify: `docs/framework-game-contract.md`（§2.1 字段表追加 `assets`，§2.2 规则追加语义追加说明）
- Create: `source/manifest/manifest.h`
- Create: `source/manifest/manifest.cpp`
- Create: `tests/test_manifest.cpp`
- Modify: `tests/CMakeLists.txt`（`core_tests` 源文件追加 `test_manifest.cpp` 与 `../source/manifest/manifest.cpp`）
- Modify: `Makefile`（`SOURCES` 追加 `source/manifest`）

**Interfaces:**
- Consumes: `json.hpp`（header-only）、`std::map` / `std::string`。
- Produces:
  - `enum class ManifestStatus { Ok, ParseError, MissingField, UnsupportedVersion };`
  - `struct Manifest { int format_version; std::string title; std::string entry; std::string font; std::string bg_dir; std::string audio_dir; std::string framework_min; std::map<std::string, std::string> assets; };`（数值默认 0，字符串默认空，容器默认空）
  - `ManifestStatus LoadManifest(const std::string &raw, Manifest &out, std::string &error);`
  - `bool ResolveAsset(const Manifest &manifest, const std::string &asset_id, std::string &path);`
  - `std::string JoinPath(const std::string &root, const std::string &relative);`（去除 root 末尾 `/` 后拼接单个 `/`；relative 前导 `/` 不额外保留）

- [ ] **Step 1: 写契约文档中的 `assets` 字段**

在 `docs/framework-game-contract.md` §2.1 字段表追加一行：`assets` | object | 否 | `assetId` → 相对游戏包根目录的资源路径；未声明时框架不解析资源路径。§2.2 追加：该字段为语义追加，`format_version` 保持 `1`，旧包缺字段时按空映射处理。

- [ ] **Step 2: 写失败测试**

在 `tests/test_manifest.cpp` 写 7 个用例，断言如下（均用 `TEST(name)` + `CHECK`）：
- `manifest_parses_required_fields`：`{"format_version":1,"title":"fixture","entry":"script/story.graph.json"}` → `Ok`，`title=="fixture"`，`entry=="script/story.graph.json"`。
- `manifest_unsupported_version_returns_error`：`format_version:2` → `UnsupportedVersion` 且 `error` 非空。
- `manifest_missing_entry_returns_error`：缺 `entry` → `MissingField` 且 `error` 非空。
- `manifest_ignores_unknown_fields`：多一个 `"future_field":123` → `Ok`。
- `manifest_resolves_asset`：`assets` 含 `{"bg_room":"gfx/bg/room.png"}` → `ResolveAsset` 返回 true，`path=="gfx/bg/room.png"`。
- `manifest_missing_asset_returns_false`：查 `"not_there"` → false，`path.empty()`。
- `manifest_without_assets_still_loads`：无 `assets` 字段 → `Ok` 且 `assets.empty()`。

- [ ] **Step 3: 运行测试确认失败**

Run: 本文 Global Constraints 的 host 测试命令。
Expected: 新用例因 `manifest/manifest.h` 不存在而编译失败。

- [ ] **Step 4: 实现解析器**

实现 `LoadManifest`：用 `nlohmann::json::parse(raw, nullptr, false)`，discarded/非 object → `ParseError`；`format_version` 非整数或不等于 1 → `UnsupportedVersion`；`title`/`entry` 缺失、非字符串或空串 → `MissingField`；其余字段仅在类型正确时读取，未知字段忽略。实现 `ResolveAsset` 为 `std::map::find`；实现 `JoinPath` 为末尾斜杠规范化拼接。

- [ ] **Step 5: 运行测试确认通过**

Run: host 测试命令。
Expected: 末行 `0 个失败`；原有 110 个用例仍全过。

- [ ] **Step 6: Commit**

```bash
git add docs/framework-game-contract.md source/manifest tests/test_manifest.cpp tests/CMakeLists.txt Makefile
git commit -m "feat: add manifest contract and platform-free parser"
```

---

### Task 2: 资源提供者接口与文件实现

**Files:**
- Create: `source/platform/iresource_provider.h`
- Create: `source/platform/filesystem_provider.h`
- Create: `source/platform/filesystem_provider.cpp`
- Create: `tests/test_resource_provider.cpp`
- Modify: `tests/CMakeLists.txt`（追加 `test_resource_provider.cpp` 与 `../source/platform/filesystem_provider.cpp`）
- Modify: `Makefile`（`SOURCES` 追加 `source/platform`）

**Interfaces:**
- Consumes: `<string>`、C `fopen`/`fread`（不 include SDL 或 `switch.h`）。
- Produces:
  - `class IResourceProvider { public: virtual ~IResourceProvider() {} virtual bool read(const std::string &path, std::string &out) const = 0; };`
  - `class FilesystemResourceProvider : public IResourceProvider { public: bool read(const std::string &path, std::string &out) const override; };`

- [ ] **Step 1: 写失败测试**

在 `tests/test_resource_provider.cpp` 写 2 个用例：
- `provider_reads_existing_file`：从仓库 root 读 `docs/framework-game-contract.md`，返回 true，结果包含 `"format_version"`。
- `provider_missing_file_returns_false`：读 `docs/does_not_exist.md` → false，`out.empty()`。

- [ ] **Step 2: 运行测试确认失败**

Run: host 测试命令。
Expected: 编译失败，`platform/iresource_provider.h` 不存在。

- [ ] **Step 3: 实现接口与文件提供者**

`FilesystemResourceProvider::read` 用 `fopen(path.c_str(), "rb")` 读取全部字节到 `out`；失败返回 false 且清空 `out`。不得依赖当前工作目录以外的绝对路径。

- [ ] **Step 4: 运行测试确认通过**

Run: host 测试命令。
Expected: `0 个失败`。

- [ ] **Step 5: Commit**

```bash
git add source/platform tests/test_resource_provider.cpp tests/CMakeLists.txt Makefile
git commit -m "feat: add resource provider interface and filesystem implementation"
```

---

### Task 3: Fixture 游戏包与 GamePack 加载器

**Files:**
- Create: `tests/fixture_game/manifest.json`
- Create: `tests/fixture_game_bad/manifest.json`（`entry` 指向不存在的 `script/missing.graph.json`）
- Create: `tests/fixture_game/script/story.graph.json`
- Create: `tests/fixture_game/audio/se_click.wav`（1 字节占位文件，仅验证路径解析，不解码）
- Create: `source/gamepack/game_pack.h`
- Create: `source/gamepack/game_pack.cpp`
- Create: `tests/test_gamepack.cpp`
- Modify: `tests/CMakeLists.txt`（追加 `test_gamepack.cpp` 与 `../source/gamepack/game_pack.cpp`）
- Modify: `Makefile`（`SOURCES` 追加 `source/gamepack`）

**Interfaces:**
- Consumes: `Manifest` / `LoadManifest` / `ResolveAsset` / `JoinPath`（Task 1）；`IResourceProvider::read`（Task 2）；`LoadGraph(const std::string&, Graph&)`。
- Produces:
  - `struct GamePack { std::string root; Manifest manifest; };`
  - `bool LoadGamePack(const std::string &root, const IResourceProvider &provider, GamePack &out, std::string &error);`
  - `bool LoadGraphFromPack(const GamePack &pack, const IResourceProvider &provider, Graph &out, std::string &error);`

- [ ] **Step 1: 创建 fixture 游戏包**

`tests/fixture_game/manifest.json` 内容固定为：
```json
{"format_version":1,"title":"fixture","entry":"script/story.graph.json","font":"font/test.ttf","bg_dir":"gfx/bg/","audio_dir":"audio/","assets":{"se_click":"audio/se_click.wav"},"framework_min":"3.1.0"}
```

`tests/fixture_game_bad/manifest.json` 内容固定为：
```json
{"format_version":1,"title":"bad-fixture","entry":"script/missing.graph.json"}
```

`tests/fixture_game/script/story.graph.json` 固定为最小图：`version="3.1"`；`entry_node_id="FIX_01"`；`global_fallback_target_id="FIX_END"`；节点 `FIX_01`（`presentation`，`content` 含 `dialogue.text` 为 `"第一行\n第二行"`，`fallback_target_id="FIX_END"`）与 `FIX_END`（`terminal`，`ending_id="END_FIXTURE"`）；一条 `mode="auto"` 边 `e_fix_auto` 从 `FIX_01` 到 `FIX_END`；`declarations` 三个空集合；`endings` 空数组。

- [ ] **Step 2: 写失败测试**

在 `tests/test_gamepack.cpp` 写 4 个用例：
- `gamepack_loads_fixture`：`LoadGamePack("tests/fixture_game", provider, out, err)` → true，`out.manifest.title=="fixture"`，`out.root=="tests/fixture_game"`。
- `gamepack_graph_preserves_content_raw`：`LoadGraphFromPack` → true；`step = StepUntilSuspendOrEnd(session)` 为 `NeedAdvance`；`step.node_id=="FIX_01"`；`step.content_raw` 包含 `"speaker"` 与 `"第一行"`（验证核心透传，不验证语义）。
- `gamepack_missing_script_reports_error`：`root="tests/fixture_game_bad"` → `LoadGamePack` 返回 true，`LoadGraphFromPack` 返回 false 且 `error` 非空。
- `gamepack_advances_to_ending`：`SubmitAdvance(session)` → `Ended`，`ending_id=="END_FIXTURE"`。

- [ ] **Step 3: 运行测试确认失败**

Run: host 测试命令。
Expected: 编译失败，`gamepack/game_pack.h` 不存在。

- [ ] **Step 4: 实现 GamePack 加载器**

`LoadGamePack`：读 `JoinPath(root, "manifest.json")` → `LoadManifest`；成功则填 `root` 与 `manifest`。`LoadGraphFromPack`：读 `JoinPath(pack.root, pack.manifest.entry)` → `LoadGraph`；任一失败填 `error` 并 false。不得解析 `content`。

- [ ] **Step 5: 运行测试确认通过**

Run: host 测试命令（必须从仓库 root 执行，fixture 路径为相对路径）。
Expected: `0 个失败`。

- [ ] **Step 6: Commit**

```bash
git add tests/fixture_game source/gamepack tests/test_gamepack.cpp tests/CMakeLists.txt Makefile
git commit -m "feat: add fixture game pack and manifest-driven loader"
```

---

### Task 4: 真实游戏数据迁出与入口接线

**Files:**
- Create: `F:/ai/game_dev-gamepack/manifest.json`（目标目录新建）
- Move: `romfs/script/story.graph.json`、`romfs/script/story.json`、`romfs/script/story.v31.graph.json`、`romfs/gfx/bg/*.png`、`romfs/gfx/char/*.png`、`romfs/font/NotoSansSC.otf` → 同名相对路径位于 `F:/ai/game_dev-gamepack/`
- Modify: `source/main.cpp`
- Modify: `docs/galgame-authoring-guide.md`

**Interfaces:**
- Consumes: `LoadGamePack` / `LoadGraphFromPack`（Task 3）、`FilesystemResourceProvider`（Task 2）。
- Produces: `main.cpp` 不再出现 `story.v31.graph.json` 字面量；剧本路径只来自 manifest。

- [ ] **Step 1: 先复制并核对，再迁出**

复制到 `F:/ai/game_dev-gamepack/` 后核对文件数一致，再删除 `romfs/` 下对应文件，保留 `romfs/.gitkeep`。不得触碰 `H:/code/rea/smjre/`。

- [ ] **Step 2: 为迁出的游戏包写 manifest**

`F:/ai/game_dev-gamepack/manifest.json` 使用：`format_version=1`、`title="催眠術ＲＥ"`、`entry="script/story.v31.graph.json"`、`font="font/NotoSansSC.otf"`、`bg_dir="gfx/bg/"`、`audio_dir="audio/"`、`framework_min="3.1.0"`、`assets` 为空对象。

- [ ] **Step 3: 写失败验证**

在 `source/main.cpp` 用文本检索确认 `kScriptPath` 与 `story.v31.graph.json` 已不存在（grep 无匹配）。若仍存在则视为失败。

- [ ] **Step 4: 接线 main.cpp**

删除 `kScriptPath`；构造 `FilesystemResourceProvider`；用 `LoadGamePack("romfs:/", provider, pack, err)` 加载清单（平台组装层指定 root，核心与表现层不含该常量）；用 `pack.manifest.font` 经 `JoinPath` 解析字体路径；用 `LoadGraphFromPack` 取得图后传给 `VnView`（`VnView::load` 签名本计划不变，改为接受已加载 `Graph` 的重载留到 M2）。若 `VnView` 仍需文件路径，则保留当前 `load(path)` 调用但路径来自 manifest，不出现硬编码剧本名。

- [ ] **Step 5: 验证 host 与 Switch 构建**

Run: host 测试命令；随后运行 Switch 构建命令。
Expected: host `0 个失败`；Switch 退出码 0，`game_dev.nro` 产出。此时 nro 不含游戏包数据，实机会在 manifest 加载处停止——这是 M1 的预期边界，真实包加载留到 M5 平台后端实现后验证。

- [ ] **Step 6: 同步开发指南**

修改 `docs/galgame-authoring-guide.md`：把“唯一入口写死在 main.cpp”改为“入口由游戏包 manifest 指定”；删除已不存在的 `vn.cpp`/`vn.h` 描述；把 §7/§8 中关于重复行剔除的过期说明删除；注明真实游戏数据已迁至独立游戏包目录。

- [ ] **Step 7: Commit**

`F:/ai/game_dev-gamepack/` 位于本仓库之外，不纳入 git；只提交仓库内改动：

```bash
git add -A romfs source/main.cpp docs/galgame-authoring-guide.md
git commit -m "refactor: move game data out and load entry from manifest"
```

---

### Task 5: 边界验收

**Files:**
- 无新增文件；只读检查。

**Interfaces:**
- Consumes: Task 1-4 的产物。

- [ ] **Step 1: grep 边界检查**

在 `F:/ai/game_dev` 执行：
```bash
grep -rn "story.v31.graph.json\|kScriptPath" source/ || echo CLEAN
grep -rn "lines\[\]\|legacy_lines\|joinLegacyLines" source/presentation/ || echo CLEAN
grep -rn "#include <SDL2\|#include <switch.h" source/core/ source/presentation/ || echo CLEAN
```
Expected: 三条均输出 `CLEAN`（`source/main.cpp` 与平台组装层允许出现 SDL/Switch 头，但不在 core/presentation）。

- [ ] **Step 2: 换包验证**

用 `tests/fixture_game` 与迁出的 `F:/ai/game_dev-gamepack` 分别作为 root 调用 `LoadGamePack`，两次均为 true 且框架源码无改动。把结果记入提交信息或验证日志。

- [ ] **Step 3: 全量测试与构建**

Run: host 测试命令 + Switch 构建命令。
Expected: `0 个失败`；Switch 构建退出码 0。

- [ ] **Step 4: Commit（仅记录验证结果）**

```bash
git add docs/galgame-authoring-guide.md
git commit -m "test: verify game-agnostic platform boundary" --allow-empty
```

---

## Self-Review Notes

- 设计 M0 的契约更新、数据迁出、文档拆分分别落在 Task 1、Task 4、Task 4 Step 6。
- 设计 M1 的 manifest 加载、`IResourceProvider`、assetId 解析、版本明确报错落在 Task 1-3。
- 设计 §2.1「框架仓库零真实游戏数据」由 Task 4 实现；§9 验收项「换包零修改」由 Task 5 Step 2 验证。
- M2 表现层平台解耦、M3 演出闭环、M4 壳层、M5 平台后端不在本计划，需另立计划。
- 所有函数签名在 Interfaces 块中只定义一次，后续任务按名引用。
