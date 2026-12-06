# 游戏包校验与用户提示 — 设计稿

日期：2026-12-05
状态：待批准
范围：新增平台无关包校验模块、Shell 按包状态标注、运行时接入图校验、分级提示

## 1. 背景与动机

用户反馈："游戏框架应该有基本的检验机制，如果加载游戏包不符合规范，要提示用户。"

真实诱因是前一轮新包 `boot_gamepack` 黑屏：manifest 未声明字体、assetId 写错（`bg_title` 而框架消费 `title_bg`）。当时框架只在日志写 `G3 NO_FONT`，屏幕上既无菜单文字也无错误说明，玩家无法自行定位。

核实结论（均已在源码确认）：

| 能力 | 现状 | 缺口 |
| --- | --- | --- |
| `ValidateGraph`（`source/core/validator.cpp:544`） | 19 种码、error/warning 两级、纯函数 | 运行时 `main.cpp` 从不调用；只有测试与离线 `graph_check.exe` 使用 |
| `LoadManifest`（`source/manifest/manifest.cpp:71`） | 校验 JSON 对象、`format_version==1`、`title`/`entry` 非空 | 不检查 `entry` 文件是否可读、`font`/`assets` 路径是否存在 |
| `LoadGamePack`（`source/gamepack/game_pack.cpp:7`） | 只读取并解析 `manifest.json` | 上述文件存在性问题不受拦截 |
| `runFatal` + `renderFatalScreen`（`source/shellview.cpp:69`） | 把文案按像素宽折行画到屏幕；`\n` 已被 `wrapText` 支持；无字体时只画纯色 | 不控制行数；无字体分支不写任何可见文字 |
| `ShellView::error/hint`（`source/shell/shell.h:46`） | 底栏单行提示 | `PackSelect` 不区分坏包，也不展示校验原因 |

因此本需求不是"造一个校验器"，而是**把已有校验器接入运行时，并补齐 manifest 层的可玩性检查与用户可见的提示路径**。

## 2. Goals / Non-goals / Anti-goals

**Goals**
1. 启动扫描阶段发现 manifest 层可玩性缺陷（entry 不可读、字体不可读、资源路径不可读）。
2. 进入游戏阶段执行 `ValidateGraph`，阻断 error 级剧本缺陷。
3. 玩家可见：坏包在包选择菜单标注并禁止进入；单包或全坏时 Fatal 屏列出具体原因。
4. 作者可见：warning 级在日志按计数汇总，不用 200+ 条告警淹没玩家。
5. 校验逻辑可 host 单测，遵循既有分层与 C++11 / 无异常约束。

**Non-goals**
- 不新增图结构校验规则；`ValidateGraph` 的 19 种码原样复用。
- 不解析 `content` 语义（§3.2 契约）：不检查 dialogue、menuMap、voice、SE 等字段。
- 不校验具体 assetId 是否注册（如 `title_bg`）：那是 content 层写法，框架层无法在不破坏"core 对 content 一无所知"的前提下判断；且标题背景缺失目前是合法的纯色回退行为。
- 不内置字体，不解决"无字体时屏幕无法画任何文字"这一根本限制（见 §8）。
- 不改变 `format_version`（仍为 1），不改变现有包格式。

**Anti-goals（做了反而算失败）**
- 把告警刷满屏幕，使真正阻断的问题被淹没。
- 让旧包因为新增检查而无法启动（缺省/类型不符字段一律按未声明处理）。
- 因校验动作本身让 Switch 启动时间显著变长。
- 因某个资源文件缺失就阻断整包——资源可能是可选内容，框架不解析 content 无法区分必需与可选，因此一律告警。

## 3. 方案对比与选择

| 方案 | 做法 | 优点 | 代价 |
| --- | --- | --- | --- |
| A（采用） | 新增 `source/gamepack/pack_validation.h/.cpp`；Shell 增加按包状态；main 接线 | 可完整 host 单测；分层清晰；能覆盖黑屏根因 | 多一个模块；`PackDescriptor` 增字段；`IResourceProvider` 增 `exists` |
| B | 校验逻辑写在 `shell.h` + `main.cpp` | 改动文件少 | main.cpp 内函数无法 host 单测；gamepack 层失去独立职责 |
| C | 只做 Fatal 屏 | 最小改动 | 多包场景坏包无法在菜单标注，只能进入后才报错 |

用户已选 A。提示策略用户已选"分类提示"：error 阻断 + 列原因，warning 只日志计数。

## 4. 详细设计

### 4.1 新模块 `source/gamepack/pack_validation.h/.cpp`

平台无关；只依赖 `gamepack/game_pack.h`、`core/validator.h`、`platform/iresource_provider.h`。

```cpp
struct PackValidationIssue {
    std::string code;      // 稳定代码，便于查文档
    std::string subject;   // 问题主体：文件相对路径 / assetId / 节点 id
    std::string detail;    // 补充说明，可为空
    bool error;            // true=阻断，false=告警
};

struct PackValidationReport {
    std::vector<PackValidationIssue> issues;
    bool HasError() const;
    int ErrorCount() const;
    int WarningCount() const;
    void AddError(code, subject, detail = "");
    void AddWarning(code, subject, detail = "");
    void Append(const ValidationReport &graph_report);  // 复用图校验结果
};

// 启动扫描阶段：只做 manifest 层可玩性检查，不读大文件内容
// path_resolver 由调用方注入（见 §4.3），避免 gamepack 依赖 shell 层
typedef std::string (*PackPathResolver)(const std::string &root,
                                        const std::string &relative);
PackValidationReport ValidatePackFiles(const GamePack &pack,
                                       const IResourceProvider &provider,
                                       PackPathResolver resolver);

// 把报告拼成带 \n 的可显示文案：每行 "[E|W] CODE subject detail"
// 最多 max_error_lines 条，超出补一行 "其余 N 条详见日志"
std::string FormatValidationReport(const PackValidationReport &report,
                                   int max_error_lines = 5);
```

`Append` 把 `ValidationIssue` 逐条转成 `PackValidationIssue`，保留原 code/subject/detail/error，不改名、不重分级。

`FormatValidationReport` 的正文只输出 error 行（这是玩家在 Fatal 屏唯一需要看的内容）；warning 计数另由 main 写日志。这样既避免刷屏，也让 Fatal 屏行数可控（5 条 + 1 条省略提示，配合 `wrapText` 的像素折行不会溢出 720p 屏幕）。

### 4.2 检查项清单（分级固定）

**Error（阻断进入游戏）**
| code | 条件 | subject |
| --- | --- | --- |
| `PACK_ENTRY_UNREADABLE` | `manifest.entry` 按包根解析后不可读 | entry 相对路径 |
| `PACK_NO_FONT` | 三级字体回退全空，或选中的字体 `loadFont` 失败（由 main 在选完字体后加入，非单包属性） | `"font"` |

**Warning（只日志计数）**
| code | 条件 | subject |
| --- | --- | --- |
| `PACK_FONT_UNREADABLE` | `manifest.font` 非空但解析后不可读；不阻断，因为索引字体或其他包字体可能兜底 | font 相对路径 |
| `PACK_ASSET_UNREADABLE` | `manifest.assets` 中某个路径不可读 | assetId + 相对路径 |

**图校验（进入游戏时）**：`ValidateGraph` 原样复用。error → Fatal，warning → 日志计数。

裁决说明（来自独立审查）：
- 资源不可读一律 warning。框架不解析 content，无法判断某个资源是否必需；若有朝一日要阻断，必须先引入 content 层的"必需资源"声明，那是另一个里程碑。
- 包字体不可读只有在**没有任何兜底字体**时才升级为阻断，且升级后的 code 是 `PACK_NO_FONT`，由 main 统一判定，避免多包场景误杀。
- `PACK_ASSET_UNREADABLE` 不触发 `[!]` 标注、不禁止进入（见 §4.4）。

明确不做的检查：
- 不因 `assets` 为空报错（纯色/无音效是合法降级）。
- 不因 `font` 字段为空报错（索引字体或单包回退可能来自别处；`PACK_NO_FONT` 由 main 统一判定）。
- 不因某个 assetId 未注册报错（content 层写法，且多数有回退）。
- 不检查 `credits`、`boot`、`bg_dir`、`audio_dir`、`framework_min` 的内容正确性（现有解析已按未声明降级）。

### 4.3 路径解析与资源探测

**路径解析（Critical 修订）**：manifest 的路径字段可能是带 scheme 的绝对 URI（`sdmc:/...` / `romfs:/...`）。`JoinPath`（`source/manifest/manifest.cpp:121`）不识别 scheme，直接用会误杀合法包。因此校验模块**不自行拼路径**，而是接收一个 `PackPathResolver` 回调：

- 生产代码传入与 `shell::ResolvePackFont`（`source/shell/pack_index.h:122`）同语义的实现：带 scheme 原样返回，相对路径按包根拼。
- 该实现放在 main.cpp 已有的 `resolveContainerPath` 旁边，不新增公共 API，也不让 gamepack 反向依赖 shell 层。
- 测试传入简单的 `root + "/" + relative` 替身，并额外测试一次 scheme 透传语义。

**资源探测接口**：`source/platform/iresource_provider.h` 增加：

```cpp
virtual bool exists(const std::string &path) const {
    std::string ignored;
    return read(path, ignored);  // 默认实现兼容第三方 provider
}
```

`FilesystemResourceProvider` 覆盖为 `std::fopen` + `std::fclose` 轻量探测，不读文件内容。

理由：若用 `read` 探测资源，BGM/CG 等大文件会被完整读入内存，Switch 启动会显著变慢。默认实现保证任何未更新的 provider 仍能编译，只是退化为全量读取。

`validate` 模块不自己 `fopen`，只用 provider 抽象与注入的 resolver，保持平台无关。

### 4.4 Shell 按包状态标注

`PackDescriptor`（`source/shell/shell.h:16`）增加两个纯数据字段：

```cpp
bool playable = true;             // false 仅当存在阻断级问题
std::string block_reason;         // 单行摘要，如 "[E] PACK_ENTRY_UNREADABLE script/story.graph.json"
```

`warning_summary` **不加入**（修订：warning 只写日志，不进 ShellView；`hint` 已被存储降级警告占用，见 `main.cpp:109-117`，混用会互相覆盖）。

`Shell` 行为：

1. `boot(packs, error)`：
   - 单包且 `!playable` → `view_.mode = Fatal`，`view_.error = block_reason`，`error` 同步返回 false。不调用 `EnterTitle` / `EnterGame`。
   - 多包：全部不可玩 → 同上 Fatal；否则进入 `PackSelect`。
2. 多包 `PackSelect` 菜单项：对 `!playable` 的包加可见前缀（`"[!] " + title`）。
3. `PackSelect` 下 `OnConfirm` 选中坏包：不切换到 Title，保持 `PackSelect`，写 `view_.error = block_reason`，供底栏显示。
4. 图校验 error 在**进入游戏时**才拦截（性能取舍），不预告、不标注（见 §8）。

Shell 仍不依赖校验模块类型：它只接收格式化好的字符串与布尔。`block_reason` 是**单行摘要**，不包含完整多行报告；完整文案由 main 持有报告并在 Fatal 时格式化（见 §4.5）。

### 4.5 main 运行时接线

**启动扫描**（`main.cpp` 包循环，约 549-559）：
- `LoadGamePack` 成功后调用 `ValidatePackFiles(pack, provider, resolver)`；
- 把 error 汇总写进 `descriptor.playable` / `block_reason`（单行摘要）；
- warning 只累计到全局计数，最后一条 `backend.log("V1 warnings=N")`，不写 descriptor、不写 ShellView；
- 保留每包的报告对象，供 boot 失败时生成完整 Fatal 文案。

**字体选择后**（`main.cpp:581-592`）：
- `chosen_font` 为空或 `loadFont` 失败 → 生成 `PACK_NO_FONT` error，把所有 descriptor 标为 `playable = false`；
- 保留现有 `G3 NO_FONT` / `G3 FONT_FAIL` 日志，不删；
- 这一步在 `shell.boot()` 之前完成，因此单包场景会直接进 Fatal，玩家不必先点菜单才看到失败。

**进入游戏**（`runGame`，`main.cpp:314` 之后）：
- `LoadGraphFromPack` 成功后、`view.load` 之前调用 `ValidateGraph(graph)`；
- 有 error → `fatal_message = FormatValidationReport(...)`，走现有 Fatal 路径；
- warning → `backend.log("V1 warnings=N")`，不阻断、不进 ShellView。

**Fatal 屏**（`source/shellview.cpp:69`）：
- 不改绘制代码：`wrapText`（`source/textutil.cpp:36`）已支持 `\n` 与像素宽折行；
- 行数由 `FormatValidationReport` 控制（默认 5 条 error + 1 条省略提示），避免溢出 720p 屏幕；
- 无字体分支保持现状（只画纯色），不新增任何依赖字体的绘制。

### 4.6 性能约束

- 启动阶段只做**文件存在性**探测（fopen/fclose），不读资源内容；assets 数量为每包几十个量级，可接受。
- `ValidateGraph` 保持仅在进入游戏时执行，避免按包数放大启动时间（文档实测加载+校验 Switch 约 2–3 秒/包）。
- 不改变同步加载模型。

### 4.7 向后兼容

- 任何缺失/类型不符的新字段按"未声明"处理，不报错、不阻断。
- 旧包无 `font` 时：只要索引字体或其他包字体可用，仍正常启动；`PACK_FONT_UNREADABLE` 仅是告警。
- 旧包资源不可读：仅 warning，仍可进入；表现层既有回退行为不变。
- 带 scheme 的资源路径按原样探测，与 `ResolvePackFont` 语义一致，不会被误判为缺失。
- `ValidateGraph` error 之前在运行时未被调用，接入后会让"原本带结构错误但侥幸能跑"的包被阻断——这与 `docs/framework-game-contract.md:196` 的既定契约一致，属于修正而非回归。

## 5. 约束与不变量

- C++11；`-fno-exceptions -fno-rtti`；错误用 bool + 输出参数，不用异常。
- `source/core/` 不改：不新增校验码，不引入 provider 依赖。
- `pack_validation` 不 include `<SDL2/*>`、`<switch.h>`；只经 provider 抽象与注入的 resolver 探测资源。
- `shell/` 保持零平台头、零校验类型依赖，只接收字符串与布尔。
- 报告遍历确定性：issues 按检查顺序追加；`manifest.assets` 是 `std::map`，天然有序。
- 不在 `tests/CMakeLists.txt` 添加 `graph_check` target；新增测试由 `tests/test_main.cpp` 直接 `#include`。

## 6. 测试策略

**新单测 `tests/test_pack_validation.cpp`**（由 `test_main.cpp` include）
- 用内存 provider 替身实现 `read` / `exists`，避免磁盘 IO 与大文件读取；resolver 用测试替身。
- `PACK_ENTRY_UNREADABLE`：entry 不存在 → error。
- `PACK_FONT_UNREADABLE`：font 声明但不存在 → warning；font 未声明 → 无该 issue；被 resolver 保留的 scheme 路径 → 按替身判定，不因 scheme 本身报错。
- `PACK_ASSET_UNREADABLE`：assets 中一项不可读 → warning；全部可读 → 无。
- `Append(ValidationReport)`：code/subject/detail/error 保真，计数正确。
- `FormatValidationReport`：只列 error；按 `[E] CODE subject detail` 分行；超过 5 条时截断并给出"其余 N 条详见日志"；空报告返回空串。

**`IResourceProvider::exists`**
- 默认实现（`read` 探测）与 `FilesystemResourceProvider` 覆盖各一个测试。

**`tests/test_shell.cpp`**
- 单包不可玩 → `boot` 返回 false、`view.mode == Fatal`、`view.error == block_reason`。
- 多包混合 → `PackSelect` items 带 `[!]` 前缀；选中坏包 `OnConfirm` 不进入 Title 且 `view.error` 有原因。
- 多包全坏 → Fatal。
- 旧行为回归：单包可玩 + `boot:"game"` 仍产出 pending StartGame。

**无法 host 单测的部分**
- `renderFatalScreen` 的实际绘制属 SDL 适配层，靠代码审查 + 真机清单验证。本设计不改该文件。

**验证命令**
- host：`cmake --build tests/build` + 从仓库根运行 `tests/build/core_tests.exe`。
- Switch：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make"`，期望 EXIT=0、RomFS 仅 `.gitkeep`。

## 7. 真机清单增补

`docs/switch-verification-checklist.md` 增加：
1. 放入缺 `entry` 的包 → 启动即 Fatal 屏，屏上列出 `PACK_ENTRY_UNREADABLE`。
2. 放入资源缺失的包（assets 中某路径不存在）→ 正常进入游戏，屏幕无告警刷屏，日志有 `V1 warnings=N` 且含 `PACK_ASSET_UNREADABLE`。
3. 多包一好一坏（坏包缺 entry）→ 坏包在列表带 `[!]`，选中后底栏显示原因且无法进入；好包正常进入。
4. 剧本含 error（如断链）→ 进入游戏时 Fatal 屏列出 `INVALID_EDGE_TARGET` 等码。
5. 只有 warning 的旧包 → 正常进入，屏幕无告警刷屏，日志有 `V1 warnings=N`。
6. 字体全空 → 启动即 Fatal（不是进游戏才 Fatal），日志有 `PACK_NO_FONT`；屏幕因无字体仍为纯色（见 §8）。

## 8. 已知限制（需在交付时如实说明）

> 后续修订（2026-12-06）：用户要求缺包文件时必须在加载时可见、不得黑屏。本节的「无字体只能纯色」已由 `source/shell/fatal_display.h` 的 5x7 ASCII 点阵诊断回退取代：Fatal 屏不再纯色，游戏与壳层菜单的字体要求不变。以下原文保留作历史取证。

1. **无字体时无法在屏幕提示任何文字**：`renderFatalScreen` 依赖 TTF 字体；三级字体全空时只能画纯色 + 日志。这是"缺字体导致黑屏"场景的根本限制，本设计不内置位图字体。（已由上述后续修订取代）
2. **assetId 写错不被校验**：框架不解析 `content`，无法判断 `scene.background.assetId` 是否写错；只能检查 manifest 中声明的路径是否存在。这与既有 §3.2 契约一致。
3. **图 error 在进入游戏时才拦截**：为遵守启动性能约束，包选择菜单不会预告图结构错误；玩家需点进游戏才看到。
4. **warning 真机不可见**：按用户选定策略只写日志；真机若不读日志，玩家看不到告警计数。
5. **资源缺失不阻断**：框架无法区分必需/可选资源，一律告警；因此"资源缺失导致画面元素不出现"仍可能发生，需作者查看日志。

## 9. 待用户拍板的取舍（已在对话中确认，列出供审阅时纠正）

- 校验范围：图结构 + 包可玩性，不解析 content — 用户已选。
- 提示策略：error 阻断并标注，warning 只日志计数 — 用户已选。
- 实现方案：A 新模块 — 用户已选。
- 我的决定（非用户逐条确认）：assetId 未注册不报错（保持合法回退）；资源缺失一律告警不阻断；包字体不可读仅在无兜底时升级为 `PACK_NO_FONT`；无字体不内置位图字体；图校验只进游戏时执行；warning 不入 ShellView；路径解析用注入的 resolver 支持 scheme。

## 10. 实施顺序建议

1. `IResourceProvider::exists` + Filesystem 实现（接口先行）
2. `pack_validation` 模块 + 单测
3. `PackDescriptor` 字段 + Shell 状态行为 + 单测
4. main 接线（启动扫描、字体判定、runGame 图校验）
5. 文档与真机清单同步（不改 shellview.cpp）

每任务独立实施 + 独立审查；最终终审后本地合并 `main`，不推送。
