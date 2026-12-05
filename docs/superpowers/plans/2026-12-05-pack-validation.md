# 游戏包校验与用户提示 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 在游戏包加载链路加入可单测的校验与分级提示：启动扫描检查 manifest 层可玩性问题、进游戏时执行图校验，坏包在 Shell 标注并禁止进入，告警只写日志。

**Architecture:** 新增平台无关的 `source/gamepack/pack_validation` 模块产出结构化报告；`IResourceProvider` 增加轻量 `exists` 探测；main 注入 resolver、汇总报告并把阻断状态传给 `PackDescriptor`；Shell 只消费字符串与布尔，不依赖校验类型。核心状态机与 content 解析保持不动。

**Tech Stack:** C++11，`-fno-exceptions -fno-rtti`，MSVC host 测试 + devkitPro Switch 构建，JSON 经 `json.hpp`。

**Spec:** `docs/superpowers/specs/2026-12-05-pack-validation-design.md`

## Global Constraints

- C++11；`-fno-exceptions -fno-rtti`；错误用 bool + 输出参数，不用异常、不用 RTTI。
- `source/core/` 不改：不新增校验码，不引入 provider 依赖，`boot`/`menuMap`/`choiceActions`/校验报告类型均不得出现在 core。
- `pack_validation` 不 include `<SDL2/*>`、`<switch.h>`；只经 provider 抽象与注入的 resolver 探测资源。
- `source/shell/` 保持零平台头、零校验类型依赖，只接收字符串与布尔。
- 报告遍历确定性：issues 按检查顺序追加；`manifest.assets` 是 `std::map`，天然有序。
- `format_version` 保持 1；缺失/类型不符字段按"未声明"处理，不报错、不阻断。
- **不得**在 `tests/CMakeLists.txt` 添加 `graph_check` target（用户曾回滚）。新增**源文件** `source/gamepack/pack_validation.cpp` 加入 `tests/CMakeLists.txt` 是允许的且必须做；新增**测试文件**由 `tests/test_main.cpp` 直接 `#include`，不加入 CMake 源文件列表。
- Makefile 的 `SOURCES` 已包含 `source/gamepack`，新增 `.cpp` 会被 Switch 构建自动收集，不改 Makefile。
- 不改 `source/shellview.cpp`：`wrapText` 已支持 `\n` 与像素折行。

## Review Focus

以下输入/失败模式不在任何单测的行为覆盖内，但按规范不应破坏程序；对应测试已挂到拥有该代码的任务上：

1. 带 scheme 的绝对资源路径（`sdmc:/...`、`romfs:/...`）— 不得因 `JoinPath` 不识别 scheme 而误判为缺失 → T2 `pack_validation_scheme_path_preserved` + T4 接线断言。
2. 多包场景下某包声明了不可读的字体但索引字体可用 — 不得误杀整包 → T2 `pack_validation_missing_font_is_warning` + T3 单包/多包可玩性测试。
3. 资源文件缺失但整体仍可运行 — 不阻断 → T2 `pack_validation_asset_unreadable_is_warning`。
4. 无字体（三级回退全空）— 必须在 `shell.boot()` 之前升级为全局阻断，而不是进游戏后才 Fatal → T4 接线断言 + §7 真机清单。
5. Fatal 屏行数过多导致溢出 720p — `FormatValidationReport` 必须限 5 条 error + 1 条省略提示 → T2 `pack_validation_format_caps_error_lines`。

---

### Task 1: 资源存在性探测接口

**Files:**
- Modify: `source/platform/iresource_provider.h`
- Modify: `source/platform/filesystem_provider.h`
- Modify: `source/platform/filesystem_provider.cpp`
- Test: `tests/test_resource_provider.cpp`（已在 CMake 源文件列表，无需改 CMake）

**Interfaces:**
- Consumes: 现有 `IResourceProvider::read(path, out)`、`FilesystemResourceProvider::read`
- Produces: `virtual bool IResourceProvider::exists(const std::string &path) const`（带默认实现，内部用 `read` 探测）；`bool FilesystemResourceProvider::exists(const std::string &path) const override`（fopen/fclose 探测，不读内容）

- [ ] **Step 1: 写失败测试**

在 `tests/test_resource_provider.cpp` 增加两个测试：

```cpp
struct ReadOnlyProvider : IResourceProvider {
    bool read(const std::string &path, std::string &out) const override {
        if (path == "known") { out = "data"; return true; }
        out.clear();
        return false;
    }
};

TEST(provider_default_exists_falls_back_to_read) {
    ReadOnlyProvider provider;
    CHECK(provider.exists("known"));
    CHECK(!provider.exists("unknown"));
}

TEST(provider_filesystem_exists_detects_presence) {
    FilesystemResourceProvider provider;
    CHECK(provider.exists("docs/framework-game-contract.md"));
    CHECK(!provider.exists("docs/does_not_exist.md"));
}
```

- [ ] **Step 2: 确认 RED**

构建：`cmake --build F:\ai\game_dev\tests\build`（MSVC 环境见下方命令）
运行：`tests/build/core_tests.exe`（从仓库根）
Expected: 编译失败，`exists` 不是 `IResourceProvider` 成员。

- [ ] **Step 3: 实现接口**

`iresource_provider.h`：在 `read` 之后加 `virtual bool exists(const std::string &path) const { std::string ignored; return read(path, ignored); }`
`filesystem_provider.h`：声明 `bool exists(const std::string &path) const override;`
`filesystem_provider.cpp`：用 `std::fopen(path.c_str(), "rb")` 成功即返回 true，`std::fclose` 后返回；失败返回 false。不读入任何字节。

- [ ] **Step 4: 确认 GREEN**

重编译并运行全量测试。Expected: 285 个测试，0 失败（283 基线 + 2 新增）。

- [ ] **Step 5: 提交**

```bash
git add source/platform/iresource_provider.h source/platform/filesystem_provider.h source/platform/filesystem_provider.cpp tests/test_resource_provider.cpp
git commit -m "feat: add lightweight resource exists probe"
```

---

### Task 2: 包校验模块

**Files:**
- Create: `source/gamepack/pack_validation.h`
- Create: `source/gamepack/pack_validation.cpp`
- Create: `tests/test_pack_validation.cpp`
- Modify: `tests/CMakeLists.txt`（仅加 `pack_validation.cpp` 到 `add_executable`，**禁止加 graph_check target**）
- Modify: `tests/test_main.cpp`（`#include "test_pack_validation.cpp"`）

**Interfaces:**
- Consumes: `GamePack` / `Manifest`（`gamepack/game_pack.h`、`manifest/manifest.h`）、`IResourceProvider::exists`（T1）、`ValidationReport` / `ValidationIssue`（`core/validator.h`）
- Produces:
  - `struct PackValidationIssue { std::string code; std::string subject; std::string detail; bool error; }`
  - `struct PackValidationReport { std::vector<PackValidationIssue> issues; bool HasError() const; int ErrorCount() const; int WarningCount() const; void AddError(const std::string&, const std::string&, const std::string& = ""); void AddWarning(...); void Append(const ValidationReport&); }`
  - `typedef std::string (*PackPathResolver)(const std::string &root, const std::string &relative);`
  - `PackValidationReport ValidatePackFiles(const GamePack &pack, const IResourceProvider &provider, PackPathResolver resolver);`
  - `std::string FormatValidationReport(const PackValidationReport &report, int max_error_lines = 5);`

- [ ] **Step 1: 写失败测试**

新建 `tests/test_pack_validation.cpp`，定义内存 provider（实现 `read` 与 `exists`，用 `std::set<std::string>` 判定；`exists` 直接查集合）与 resolver 替身（`return root + "/" + relative;`，带 `sdmc:`/`romfs:` 前缀则原样返回）。构造 `GamePack` 时直接填 `pack.root` 与 `pack.manifest.*`，不写磁盘文件。

测试名与断言：
- `pack_validation_entry_unreadable_is_error`：`entry="script/missing.json"`、provider 无该文件 → `HasError()`、`ErrorCount()==1`、首条 code == `PACK_ENTRY_UNREADABLE`。
- `pack_validation_missing_font_is_warning`：`font="font/missing.ttf"` 不可读 → 无 error、`WarningCount()==1`、code == `PACK_FONT_UNREADABLE`；再构造 `font=""` → 无任何 issue。
- `pack_validation_asset_unreadable_is_warning`：`assets` 含一项可读、一项不可读 → `WarningCount()==1`、code == `PACK_ASSET_UNREADABLE`、subject 含 assetId；全部可读 → 0 issue。
- `pack_validation_scheme_path_preserved`：resolver 替身保留 `sdmc:/packs/x/script.json` 原样，provider 集合含该完整路径 → `ErrorCount()==0`（证明校验不自行改 scheme 路径）。
- `pack_validation_reports_clean_pack`：`entry`/`font`/`assets` 全部可读 → `issues.empty()`。
- `pack_validation_append_preserves_graph_issue`：构造 `ValidationReport`，`AddError("INVALID_EDGE_TARGET","edge_x","node_y")`、`AddWarning("UNREACHABLE_NODE","node_z","")`，调用 `Append` → 两条 issue 的 code/subject/detail/error 与来源一致，`ErrorCount()==1`、`WarningCount()==1`。
- `pack_validation_format_lists_errors_only`：含 1 error + 2 warning → 文案含 `[E] PACK_ENTRY_UNREADABLE`，不含 `PACK_ASSET_UNREADABLE`，含 `\n`。
- `pack_validation_format_caps_error_lines`：7 条 error → 恰有 5 行以 `[E]` 开头，且含"其余 2 条详见日志"（措辞由实现决定，测试断言含"其余"与"2"）。
- `pack_validation_format_empty_report_is_empty`：空报告 → 返回空串。

- [ ] **Step 2: 确认 RED**

按 T1 的构建/运行命令。Expected: 编译失败，缺 `pack_validation.h`。

- [ ] **Step 3: 实现模块**

按 Interfaces 的签名实现。
- `ValidatePackFiles`：依次检查 entry（error）、font（warning）、assets 逐项（warning）；每个路径先经 `resolver(pack.root, relative)`，再用 `provider.exists(path)`；空路径跳过；resolver 返回空串按不可读处理。检查顺序固定为 entry → font → assets（assets 按 map 顺序）。
- `FormatValidationReport`：只遍历 `error==true` 的 issue，超出 `max_error_lines` 的停止并追加省略行；每行格式 `"[E] " + code + " " + subject + (detail.empty() ? "" : " " + detail)`，行间 `\n`；无 error 但有 warning 时返回空串（warning 只写日志）。
- `Append`：逐条转 `PackValidationIssue`，`error` 字段原样保留。

- [ ] **Step 4: 确认 GREEN**

重编译并运行全量。Expected: 294 个测试（285 + 9），0 失败。

- [ ] **Step 5: 提交**

```bash
git add source/gamepack/pack_validation.h source/gamepack/pack_validation.cpp tests/test_pack_validation.cpp tests/CMakeLists.txt tests/test_main.cpp
git commit -m "feat: add platform-independent pack validation"
```

---

### Task 3: Shell 按包阻断状态

**Files:**
- Modify: `source/shell/shell.h`（`PackDescriptor` 定义、`boot`、`PackSelect` items 构建、`OnConfirm`）
- Test: `tests/test_shell.cpp`（由 `test_main.cpp` 间接 include，无需改 CMake）

**Interfaces:**
- Consumes: T2 产出的格式化单行摘要字符串（本任务只消费 `std::string`，不 include 校验头）
- Produces: `PackDescriptor::playable`（`bool`，默认 true）、`PackDescriptor::block_reason`（`std::string`，默认空）；`Shell::boot` 在不可玩时返回 false 并写 `view_.error`

- [ ] **Step 1: 写失败测试**

在 `tests/test_shell.cpp` 增加：
- `shell_boot_single_unplayable_enters_fatal`：构造 1 个 descriptor，`playable=false`、`block_reason="[E] PACK_ENTRY_UNREADABLE script/x.json"`；`MemorySaveBackend backend; Shell shell(backend); std::string err; CHECK(!shell.boot(packs, err)); CHECK(shell.view().mode == ShellMode::Fatal); CHECK(shell.view().error == block_reason); CHECK(err == block_reason);`
- `shell_boot_all_unplayable_enters_fatal`：2 个 descriptor 均不可玩 → 同上。
- `shell_packselect_marks_unplayable`：2 个 descriptor，第一个不可玩 → `boot` 返回 true、`mode==PackSelect`、`items[0]` 以 `[!] ` 开头、`items[1]` 不含该前缀。
- `shell_confirm_on_unplayable_pack_is_blocked`：`boot` 多包后 `handle(ShellInput::Confirm)` → `mode` 仍为 `PackSelect`、`view.error == block_reason`、返回 action 的 `kind == None`。
- `shell_confirm_on_playable_pack_still_works`：把 cursor 移到可玩包（一次 `Down`）后 Confirm → 正常进入 Title（或 `boot=="game"` 时返回 StartGame）；断言既有行为不回归。

- [ ] **Step 2: 确认 RED**

Expected: 编译失败，字段不存在 / 断言失败。

- [ ] **Step 3: 实现 Shell 行为**

- `PackDescriptor` 末尾加 `bool playable = true; std::string block_reason;`
- `boot`：在 `packs.empty()` 分支之后、单包分支之前插入"所有包均不可玩"判断 → 设 `view_.mode=Fatal`、`view_.error` 取第一个包的 `block_reason`（为空时用兜底文案）、`error` 同步、返回 false。单包分支内在 `SelectPack(0)` 之前加 `if (!packs[0].playable)` 走同样 Fatal 返回。
- `PackSelect` items：构建时对 `!packs_[i].playable` 加前缀 `"[!] " + title`。
- `OnConfirm` 的 `PackSelect` 分支：在 `SelectPack` 之前检查 `packs_[view_.cursor].playable`，不可玩则写 `view_.error = block_reason` 并 break（返回空 action），保持 `PackSelect` 模式。

- [ ] **Step 4: 确认 GREEN**

Expected: 299 个测试（294 + 5），0 失败。

- [ ] **Step 5: 提交**

```bash
git add source/shell/shell.h tests/test_shell.cpp
git commit -m "feat: block unplayable packs in shell"
```

---

### Task 4: main 运行时接线

**Files:**
- Modify: `source/main.cpp`（包循环、字体选择、`runGame`）
- Test: `tests/test_vnview_contract.cpp`（追加源码形状契约测试；该文件已被 `test_main.cpp` include）

**Interfaces:**
- Consumes: `ValidatePackFiles(pack, provider, resolver)`、`FormatValidationReport(report)`（T2）；`PackDescriptor::playable/block_reason`（T3）；`ValidateGraph(graph)`（core，已存在）
- Produces: 无新公共 API；运行时行为由契约测试 + 真机清单覆盖

- [ ] **Step 1: 写失败契约测试**

在 `tests/test_vnview_contract.cpp` 增加，复用文件内已有的 `readSource("source/main.cpp")` 与 `contains()` 辅助（从仓库根运行）：
- `main_wires_validate_pack_files`：源码含 `ValidatePackFiles(` 调用。
- `main_wires_validate_graph_at_game_entry`：源码含 `ValidateGraph(graph)` 调用，且该调用位置晚于 `LoadGraphFromPack(`、早于 `view.load(`（用 `find()` 返回的位置比较）。
- `main_marks_all_packs_unplayable_on_no_font`：源码含 `PACK_NO_FONT` 与 `playable = false`，且两者位置早于 `shell.boot(`（位置比较）。

- [ ] **Step 2: 确认 RED**

Expected: 3 个新测试失败（源码尚无这些调用）。

- [ ] **Step 3: 实现接线**

在 `main.cpp` 中：
1. 在 `resolveContainerPath` 附近加一个无捕获函数 `std::string resolvePackResourcePath(const std::string &root, const std::string &relative) { return shell::ResolveContainerPath(root, relative); }`（`pack_index.h` 已被 main include，带 scheme 原样返回、相对按包根拼）。
2. 包循环内 `LoadGamePack` 成功后调用 `ValidatePackFiles(pack, provider, resolvePackResourcePath)`：有 error 则把 `descriptor.playable = false`，`descriptor.block_reason = FormatValidationReport(report)` 的第一行（单行摘要）；warning 累计到局部变量 `int validation_warnings`。
3. 字体选择后（`ChooseShellFont` + `loadFont` 结果已知时）：若 `font_handle == nullptr`，生成 `PACK_NO_FONT` error 并把所有 descriptor 标为 `playable=false`，`block_reason="[E] PACK_NO_FONT font"`；保留 `G3 NO_FONT` / `G3 FONT_FAIL` 日志。此步必须在 `shell.boot()` 之前。
4. `warning` 汇总：在 `shell.boot()` 之前若 `validation_warnings > 0`，`backend.log("V1 warnings=" + std::to_string(validation_warnings))`。
5. `runGame` 中 `LoadGraphFromPack` 成功后、`view.load` 之前调用 `ValidateGraph(graph)`；`HasError()` 时以 `PackValidationReport converted; converted.Append(report); fatal_message = FormatValidationReport(converted);` 生成文案并返回 false；warning 只累计计数，用 `backend.log("V1 warnings=N")` 记录（与启动计数分开两条）。
6. 不改 `source/shellview.cpp`。

- [ ] **Step 4: 确认 GREEN 与双平台**

运行 host 全量（Expected: 302 个测试，0 失败）与 Switch 构建：
`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make"` → EXIT=0，RomFS 仅 `.gitkeep`。

- [ ] **Step 5: 提交**

```bash
git add source/main.cpp tests/test_vnview_contract.cpp
git commit -m "feat: wire pack validation into runtime boot and game entry"
```

---

### Task 5: 文档与真机清单同步

**Files:**
- Modify: `docs/framework-game-contract.md`
- Modify: `docs/galgame-authoring-guide.md`
- Modify: `docs/switch-verification-checklist.md`
- Regenerate: `project-analysis-bundle.md`（未跟踪，不 `git add`）

**Interfaces:**
- Consumes: 设计稿 §4、§7、§8 的全部行为与限制
- Produces: 无新代码接口

- [ ] **Step 1: 更新契约文档**

`docs/framework-game-contract.md` 的 §5.3 校验边界：追加"运行时校验"小节，写明 `PACK_ENTRY_UNREADABLE` / `PACK_NO_FONT`（error，阻断）、`PACK_FONT_UNREADABLE` / `PACK_ASSET_UNREADABLE`（warning，只日志）、图校验在进游戏时执行、warning 只日志计数、资源路径按注入 resolver 支持 scheme。明确 `format_version` 仍为 1。

- [ ] **Step 2: 更新作者指南**

`docs/galgame-authoring-guide.md` 的校验章节：增加"启动时的包检查"段落，说明坏包在列表显示 `[!]` 且不能进入、Fatal 屏显示 `[E] CODE subject`、告警去哪看（game_dev.log 的 `V1 warnings=N`）。如实记录 §8 的五项限制，特别是"assetId 写错不会被校验"与"无字体时屏幕仍为纯色"。

- [ ] **Step 3: 更新真机清单**

按设计稿 §7 的 6 条逐条加入 `docs/switch-verification-checklist.md`，编号接续现有清单。

- [ ] **Step 4: 重新生成分析包**

运行 `python tools/bundle_for_analysis.py`，确认无缺失文件报错；bundle 文件数应因新增 `pack_validation.h/.cpp` 与 `test_pack_validation.cpp` 增加。

- [ ] **Step 5: 提交并自查**

```bash
git add docs/framework-game-contract.md docs/galgame-authoring-guide.md docs/switch-verification-checklist.md
git commit -m "docs: pack validation contract and verification checklist"
```

自查：`git status --short` 应只剩未跟踪的 `project-analysis-bundle.md` 与 `tools/bundle_for_analysis.py`。

---

## 构建与测试命令（所有任务通用）

MSVC 环境不继承到新 shell，用 PowerShell 手工设置：

```powershell
$vc = 'H:\Program Files (x86)\VStudio\2022\VC\Tools\MSVC\14.44.35207'; $sdk = 'C:\Program Files (x86)\Windows Kits\10'; $ver = '10.0.26100.0'; $env:PATH = "$vc\bin\Hostx64\x64;$env:PATH"; $env:INCLUDE = "$vc\include;$sdk\Include\$ver\ucrt;$sdk\Include\$ver\um;$sdk\Include\$ver\shared;$sdk\Include\$ver\winrt"; $env:LIB = "$vc\lib\x64;$sdk\Lib\$ver\ucrt\x64;$sdk\Lib\$ver\um\x64"; cmake --build 'F:\ai\game_dev\tests\build'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8; & 'F:\ai\game_dev\tests\build\core_tests.exe' | Select-Object -Last 12; "EXIT=$LASTEXITCODE"
```

Switch 构建：

```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make"
```

Expected: EXIT=0，RomFS 仅 `.gitkeep`。

## 完成后

全分支终审 → 本地合并 `main` → 合并后 host + Switch 复验 → 删除功能分支与 SDD 工作区。不推送，除非用户要求。
