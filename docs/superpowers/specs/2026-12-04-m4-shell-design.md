# M4 壳层（完整设计）

> 状态：待用户批准。本文件只定义设计与边界，不含实施计划；批准后另行进入计划阶段。
> 写于 2026-12-04。依据：`docs/superpowers/specs/2026-12-04-generic-platform-design.md` §8 的 M4 里程碑、`docs/framework-game-contract.md`、`source/core/manager.h`、`source/presentation/stage.h`、`source/main.cpp` 的当前实现。

## 意图与为什么

通用平台路线图 M4 要把“启动后选哪个包、标题菜单、鉴赏、设置、制作人员、回到标题”这一整圈做成框架自己的一部分，而不是某个游戏的剧本或某个平台的菜单代码。M1 已经让 `manifest.json` 成为游戏包的唯一入口，M2/M3 已经把剧情演出收进平台无关的 `Stage`；但 `main.cpp` 仍然是单一固定包根 `romfs:/` + 直接进入游戏循环，没有壳层。缺这一层时，每个新游戏都要重复实现标题与解锁展示，换平台也要重写菜单，违背“换包不改框架、换平台不改解释逻辑”的总体目标。

当前状态经勘察确认：

- `main.cpp:111` 把包根写死为 `romfs:/`，`LoadGamePack` 成功后立即加载图并进入 `VnView` 的游戏循环；没有标题、菜单或返回路径。
- `IResourceProvider`（`source/platform/iresource_provider.h`）只有 `read`，不能列目录；`FilesystemResourceProvider` 是唯一实现。
- `core/manager.h` 已有完整的 `SaveBackend` / `GlobalState` / `CommitEndingToGlobal` / `LoadGlobalState` API，`GlobalState` 含 `unlocked_endings` / `seen_cgs` / `read_nodes`，但仓库里没有任何 `SaveBackend` 实现，壳层也没消费这些数据。
- `manifest.json` 已有必需的 `title`，没有 credits、gallery 字段；`Manifest` 解析器对未知字段一律忽略，追加字段符合现有兼容规则。
- `Stage` 已提供 `kind()` / `endingId()` / `presentation()` / `content()` / `session()`，足以让 main 在剧情结束时上报结局、CG 与已读节点；不需要改 `Stage` 的语义。
- `State::history[].to_node_id` 已记录每条已消费边的目标节点，配合 `Graph::entry_node_id` 可以推导已读节点，**不必**接 `ReadNodeCollector` 或改 `Stage::load` 重置 `Session.diag` 的行为。

## 目标

- 新增平台无关的壳层状态机：Boot →（PackSelect）→ Title → Gallery / Settings / Credits / Game → Title，全程不依赖具体游戏。
- 支持通过框架级索引文件枚举多个游戏包；包根由索引声明，标题从各包的 `manifest.json` 读取。
- Title 提供新游戏、读取存档、鉴赏、设置、制作人员、退出；读档成功后接上 M3 的 `Stage::onAfterRestore` 静默校准。
- 结局、CG、已读节点落盘到全局状态；设置落盘到框架自己的键；两者通过注入的 `SaveBackend` 持久化，壳层本身不碰文件 API。
- manifest 语义追加可选 `credits` 字段，旧包缺字段时显示兜底内容，`format_version` 保持 `1`。
- 新增平台层文件 `SaveBackend` 实现，让 Switch 上设置与解锁真正持久化。
- host 新增壳层/索引/manifest 单测；既有 150 个单测继续全绿；Switch 默认包与样例包构建都通过。

## 非目标

- 不改 `source/core/`：不碰三 API、四态结果、`SaveBackend` / `GlobalState` 的既有签名，核心仍只透传 `content_raw`。
- 不改 `Stage` 已有 API 的语义、不改 `VnView` 的绘制与按键语义；壳层在它们之上编排，不替换它们。唯一允许的追加是 `Stage::attach(graph)`（只挂图不推进）与 `VnView::stage()` 访问器，用于读档路径，详见“存档、鉴赏与设置”。
- 不做游戏内快速存读档、回放/历史回看界面；核心 `CommitSlotSave` / `RewindToStep` 保持可供后续里程碑调用。
- 不做逐字打字机、角色立绘、video、真实音频；设置值先落盘，实际消费归 M5。
- 不改迁移器 `H:/code/rea/smjre/`、不碰真实游戏包 `F:/ai/game_dev-gamepack/`、不改 2026-12-03 的原始框架设计文档。
- 不改 `tests/CMakeLists.txt` 的 target 结构；新增测试沿用 `test_main.cpp` 直接 `#include` 的约定。

## 反目标（做出来就算失败）

- 壳层里出现 SDL / libnx / `switch.h` 头，或菜单逻辑散进 `main.cpp` → 换平台要重写，M4 白做。
- 标题/鉴赏做成游戏包里的剧本节点 → 菜单语义跑进 `content`，游戏作者被迫实现框架界面。
- 为了找包改 `IResourceProvider` 接口或让框架假设某个目录约定 → 破坏 M1 的边界。
- 设置或解锁写进游戏包自己的目录，或切包时让框架丢失已保存的数据 → 存储归属失控、数据不可迁移（按包隔离的命名空间在框架侧，不是写进包内）。
- 恢复读档时重发历史 SE/BGM → M3 的静默恢复契约被破坏。

## 约束

- C++11；`-fno-exceptions -fno-rtti`；错误用 `Status` 错误码 / bool + 输出参数，不用异常。
- `source/core/` 不 include 平台头、不解析 `content`；`source/presentation/` 零平台头；`source/shell/` 同样零平台头（nlohmann `json.hpp` 不是平台头，可用）。
- 容器用 `std::map` / `std::set`，列表顺序确定；菜单光标循环顺序按声明顺序。
- manifest 字段只追加；未知字段忽略；不支持的 `format_version` 明确报错，不静默降级。
- 新增单测由 `tests/test_main.cpp` 直接 `#include`；不新增 CMake target。

## 方案取舍（用户已确认四点全按 A）

1. **壳的形态**：
   - **A（采纳）**：新增平台无关的 `source/shell/shell.h`，用模式机 + 语义输入 + 快照表达壳层；SDL 菜单在独立适配器里；宿主可单测。
   - B：菜单直接写进 `main` / `VnView`。快，但换平台重写、不可单测，且与 M2 的拆分方向相反。
   - C：标题/鉴赏做成游戏包剧本节点。数据驱动，但菜单语义进 `content`，跨游戏进度归属不清。

2. **多包发现**：
   - **A（采纳）**：框架级索引文件列出包根，用现有 provider 逐个 `LoadGamePack` 取标题。不动契约、不动 provider 接口；代价是加包要改索引/重打 romfs，但框架代码不变。
   - B：给 provider 加目录枚举自动扫描。真自动发现，但改 M1 边界，Web 后端难以实现目录概念。
   - C：main 编译期写死包数组。改包要重新编译框架，直接违背换包初衷。

3. **鉴赏/设置/制作人员的数据来源**：
   - **A（采纳）**：解锁与进度走已有 `GlobalState` + `SaveBackend`；设置存框架独立键；manifest 追加可选 `credits`（语义追加，`format_version` 不变）。
   - B：完全不改契约，credits 只显示 `title` + 框架信息。省事，但游戏无法署名。
   - C：全部塞进 manifest 新字段。契约改动面更大，且设置天然属于框架不属于游戏包。

4. **M4 范围**：
   - **A（采纳）**：Title 含新游戏/读取/鉴赏/设置/制作人员/退出；游戏内快速存读档与回放留后续；同时补平台层文件 `SaveBackend` 让数据真正落盘。
   - B：连回放/历史一起做。范围大，与本里程碑“回到标题”闭环无直接关系。
   - C：只做菜单和设置，不接读档 UI。M3 的 `onAfterRestore` 没有入口，闭环不完整。

## 我的调用（写在这里供审阅，非用户逐项确认）

- `shell.h` 保持 header-only，与 `stage.h` 一致；不改 Makefile 的目录列表，新增适配器 `.cpp` 落在已有 `source/` 与 `source/platform/` 目录内。
- 索引文件放在包容器根的 `packs/index.json`，schema 为 `{"index_version":1,"packs":["packs/a","packs/b"],"font":"ui/font.otf"}`，`font` 可选；这是框架启动配置，不是游戏契约的一部分。包 ID 由包根字符串派生（非字母数字字符折叠为 `_`），用于存档命名空间，不写入索引。
- 文件 `SaveBackend` 用 stdio + 可配置基路径 + 可选键前缀实现；Switch 由 main 传 `sdmc:/switch/galgame/`，初始化失败时退化为内存后端并在 Title 显示非致命警告。
- **存档按包隔离，设置全局共享**：传给 `core/manager.h` 的后端带 `packs/<pack_id>/` 前缀（于是 `global`、`slot_0..2` 都归该包），设置用无前缀后端的 `settings` 键。切包后槽位与鉴赏不串数据，跨游戏共享的只有框架设置。内容为 JSON，字段缺省时用默认值，未知字段忽略。
- 壳层字体来源按顺序取：索引的 `font` → 首个成功加载包的 `manifest.font` → 单包回退路径的 `manifest.font`。全部失败时不新增框架字体资产，`Fatal` 只画纯色背景并写日志，不尝试无字体绘制。
- 制作人员字段形状为 `credits: [{"role":"...","name":"..."}]`；类型不符的条目忽略，缺字段时显示标题 + 框架署名的兜底页。
- 读档 UI 固定 3 个槽位（`slot_0` ~ `slot_2`），只显示“空 / 已保存”，不解析存档内容做预览。
- Gallery 展示结局 ID、CG assetId、已读节点 ID；不为每个游戏做专门的中文标题映射（那属于游戏包后续可追加的展示字段）。
- 设置项：文字速度档位 0–3、BGM 音量 0–100（步长 10）、SE 音量 0–100（步长 10）、自动推进开关；M4 只负责编辑与落盘。
- 菜单绘制复用 `drawText` / `wrapText`，不加载游戏包美术；背景为纯色，标题文本取 `PackDescriptor::title`。
- Plus 键分流：`Game` 模式按“返回标题”处理（提交当前进度、不记结局），标题/子菜单/`Fatal` 中按“退出应用”处理；Title 菜单的“退出”项与 Plus 等价。这是对 README 现有“+ 退出”行为的有意调整，实施时同步改文档。
- 读档不复用 `Stage::load`：`VnView` 暴露 `stage()`，`Stage` 追加 `attach(graph)`（只设置 `mSession.graph` 与清空视图状态，不推进、不触发回调）。读档顺序为 `attach` → `LoadSlotSave(game_backend, slot, session)` → `StepUntilSuspendOrEnd(session, step)` → `onAfterRestore(step)`；新游戏仍走 `load`。这样恢复前不会先响一次新游戏的 cue。

## 架构

### 数据流

```
main ──provider.read(container/packs/index.json)──> PackIndexParser
  │                                                    │ 包根列表
  │                 LoadGamePack(root_i) ──> PackDescriptor{root,title}
  ▼
Shell(Boot) ──> PackSelect / Title ──> 语义输入 -> ShellAction
  │                                      │ StartGame(root) / LoadGame(root,slot)
  │                                      ▼
  │                          main 内层作用域：Graph + VnView + Stage
  │                                      │ 结束/退出时收集 ending/CG/已读节点
  │                                      ▼ CommitEndingToGlobal(SaveBackend)
  └──> ShellView ──> ShellViewRenderer(SDL) ──> 绘制菜单 / 鉴赏 / 设置 / 制作人员
```

依赖方向：`core` ← `presentation` ← `shell` ← `main`；`platform` 只由 `main` 组合。`shell/` 不 include SDL / libnx / `assets.h`，也不持有 `IResourceProvider`——包发现由平台组装层完成，结果以普通数据交给 Shell。

### Shell 状态机（草图，最终命名留给实施者）

模式：`Boot`、`PackSelect`、`Title`、`LoadGame`、`Gallery`、`Settings`、`Credits`、`Game`、`Fatal`。

语义输入：`Up` / `Down` / `Left` / `Right` / `Confirm` / `Cancel`。`Game` 模式把输入交给 `VnView`，Shell 只接收“游戏已结束/退出”的通知；Plus 在 `Game` 中表示返回标题，在其余模式中表示退出应用（见“我的调用”）。

行为规则：

1. `Boot` 不需要计时动画：包列表就绪后立即转到 `PackSelect`（多于 1 包）或 `Title`（恰好 1 包）；0 包或加载失败进 `Fatal`。
2. `PackSelect` / `Title` / 子菜单：`Up`/`Down` 循环移动光标，`Confirm` 执行当前项，`Cancel` 返回上级；`Title` 的 `Cancel` 无操作。
3. `LoadGame` 列出 3 个槽位，`Confirm` 在非空槽发出读取动作，`Cancel` 回 Title。
4. `Settings`：`Left`/`Right`（或 `Confirm`）调整当前项，`Cancel` 保存并返回 Title。
5. `Gallery` / `Credits`：`Up`/`Down` 滚动，`Cancel` 回 Title。
6. `Game` 结束（Ended/Dismiss 或玩家主动退出）后由 main 上报结果，Shell 回 `Title` 并刷新视图。
7. `Fatal`：显示错误串，`Confirm`/`Cancel` 退出应用。

`handle` 返回 `ShellAction`：`None` / `StartGame` / `LoadGame` / `Quit`；动作携带包根与槽位等纯数据。视图通过 `const ShellView&` 暴露：模式、包标题、菜单项与光标、设置值、鉴赏分组、制作人员行、错误串、提示文案。

### 包索引与枚举

- `source/shell/pack_index.h`（header-only）：`LoadPackIndex(raw, roots, font, error)` 解析 `index_version`、`packs` 字符串数组与可选 `font`；缺 `font` 时置空串，由后续字体回退链处理。
- main 先用 provider 读容器根下的 `packs/index.json`：
  - 文件不存在 → 兼容现状，把包容器根本身当成唯一包根（默认包与样例包构建都走这条路）。
  - 文件存在但解析失败或版本不支持 → `Fatal`，不静默回退。
  - 成功 → 逐个 `JoinPath(container_root, relative)` + `LoadGamePack`；任一个失败 → `Fatal` 并显示第一条错误。
- `PackDescriptor` 只含 `root` 与 `title`；provider 与 GamePack 的生命周期由 main 管理，Shell 不持有指针。

### 存档、鉴赏与设置

- 新增 `source/platform/file_save_backend.{h,cpp}`：`SaveBackend` 的 stdio 实现，键直接映射为基路径 + 可选前缀下的文件名（键集合受控：`global` / `settings` / `slot_0..2`，无需通用转义）。基路径与前缀由 main 注入；初始化失败时 main 用内存后端替代并显示警告。
- 选中包后才用该包的带前缀后端 `LoadGlobalState` 得到 `GlobalState`；`Gallery` 展示该包的三组集合，按字符串排序，保证确定性。切换包时重新载入，未选包时 PackSelect 只显示标题。
- 游戏运行时由 main 收集：`seen_cgs` 取每步 `Stage::presentation().cg_asset_id` 与 `content().system_flags.unlock_cg_ids` 的并集；`read_nodes` 取 `Graph::entry_node_id` 加 `StepResult::final_state.history[].to_node_id`；`Ended` 时把 `endingId()` 一并交给 `CommitEndingToGlobal`。主动退出也提交（不含结局），保证中途看到的 CG 不丢。
- `LoadGame` 由 main 按“我的调用”里的顺序执行：`VnView::attach(graph)` → `LoadSlotSave(game_backend, slot, view.stage().session())` → `StepUntilSuspendOrEnd(session, step)` → `view.stage().onAfterRestore(step)`；不调用 `Stage::load`，因此恢复前没有 cue 播放。`Stage::load` 与恢复两条路径都必须让 `Graph` 活得比 `VnView` 久（现有裸指针契约不变）。
- 设置由 Shell 自己序列化到键 `settings`；字段缺省值与边界在 `shell.h` 中固定。`M4` 不把设置值接到任何播放/渲染行为，只落盘与回显。

### 制作人员与 manifest 追加

- `Manifest` 追加 `std::vector<CreditLine>`（`CreditLine{role,name}`）；`manifest.cpp` 只接受数组中的对象且两个字段都是字符串，其余忽略。
- `docs/framework-game-contract.md` §2.1 字段表追加 `credits`（可选），并写明语义追加、`format_version` 保持 `1`、旧包缺字段按空处理。
- `Credits` 页面先显示包标题，再显示 credits 行；空列表时显示框架署名兜底。

### main 接线与生命周期

- 拆成两个循环：壳层循环（Shell + ShellViewRenderer）与游戏循环（VnView + Stage）。游戏循环放进内层作用域，`Graph`、`VnView`、`resolve_ctx` 在其中按现有顺序声明，保证 view 先于 graph、纹理先于 renderer 析构。
- 平台初始化（SDL、hid、assets、字体）保持在 main；字体与 renderer 供两个适配器共用。
- 启动失败（视频/字体/manifest）仍走现有 `renderFatal`；壳层自己的 `Fatal` 用同一个渲染风格。

## 测试策略

新增 `tests/test_shell.cpp`（经 `test_main.cpp` 直接 `#include`），用内存 `SaveBackend` 与合成 `PackDescriptor`，覆盖：

1. Boot 分流：0 包 → Fatal；1 包 → Title；2 包 → PackSelect 并可确认进入 Title。
2. 菜单导航：光标循环、`Cancel` 回上级、Quit 动作。
3. 设置：默认值、边界钳制、保存后再载入的往返。
4. 鉴赏：`GlobalState` 中结局/CG/已读节点显示，排序确定。
5. 制作人员：manifest `credits` 解析与空列表兜底。
6. 动作载荷：`StartGame` / `LoadGame` 携带的包根与槽位正确；上报游戏结束后回到 Title。
7. 隔离与恢复：带不同前缀的后端互不可见（`global` / `slot_0`）；`attach` + `onAfterRestore` 路径不触发 SE/BGM 回调。

`tests/test_manifest.cpp` 追加 credits 解析用例；如索引解析器独立可测，追加 `PackIndex` 解析用例（同样并入 `test_main.cpp`）。文件 `SaveBackend` 加入 host 构建以获得编译覆盖，但功能验证用内存后端；Switch 构建验证真实落盘编译路径。

按现有 TDD 流程：先写测试看 RED，再实现到 GREEN；任务拆分与提交边界在计划阶段决定。

## 验收标准

- `grep -rn "SDL\|switch.h\|libnx\|assets.h" source/shell/` 无结果；core / presentation 不变。
- host 全绿：150 + 约 10 = 约 160 个用例，0 失败 / 0 断言失败。
- 换包不改框架代码：样例包仍可用，索引中换一个包根后标题随之变化。
- 从 Boot 到 Title，进入 Gallery / Settings / Credits 再回 Title 的全流程有单测覆盖；读档动作能接上 M3 静默恢复。
- Switch 默认构建与样例包构建均 EXIT=0；`romfs/` 仅 `.gitkeep`。
- `docs/framework-game-contract.md` 与 `docs/galgame-authoring-guide.md` 补 M4 边界：包索引是框架配置、credits 是可选语义追加、设置与解锁存储归属框架而非游戏包。

## 留给实施者

- `Shell` / `ShellView` / `ShellAction` 的最终命名、访问器形状，以 main 与适配器改动最小为准；本设计只约束语义。
- 菜单布局数值、滚动步长、字体大小按现有 `vnview.cpp` 风格选，不写入契约。
- 文件 `SaveBackend` 的基路径在 Switch 上的挂载细节按实测处理；失败必须可见且可继续运行，不能黑屏或静默丢数据。
- 若 `shell.h` 在实施中超过约 400 行，拆分出 `pack_index.h` 之外的子头并在计划中说明。
- 实施顺序建议：先写壳层状态机与索引解析（RED/GREEN），再接 SDL 适配器与 main 双循环，最后补存档接线与文档；每步都跑 host 单测。
