# 框架平台化收缩实施计划（2026-12-06）

> 依据设计稿：`docs/superpowers/specs/2026-12-06-shell-platform-slimming-design.md`
> 裁决：用户确认全部默认取舍（§6 四项按建议实现）。
> 方法：TDD，逐任务 red → green → review；全部通过后再做终审、合并、推送。

## 0. 实施前锁定的两处工程修正

设计稿 §3.3 描述 `platform_values` 置于 `StagePresentation` 并由宿主填充。经代码复核，该方案不成立，实施时改为下述形状：

1. **注入层改为 VnView**：`StagePresentation` 在每次 `Stage::apply/replaySnapshot` 时被整体重算（`stage.h:160/193/560/574`），宿主写入的 `platform_values` 会被覆盖。`VnView` 新增 `setPlatformBindings(std::map<std::string,std::string>)`，由 main 在 `bindPack()` 后、每次进入游戏前注入；数据生命周期覆盖一次 `runGame`。
2. **替换早于打字配置**：`VnView::load/onAfterRestore` 用 `mStage.displayLines()` 配置打字机（`vnview.cpp:111`），若渲染时才替换占位符，替换后字数变化会导致 `VisiblePrefix` 截断错位。改为在注入时构建一份 `mBoundLines`（替换后的显示行），打字机配置与 `renderBody()` 共用；choice label 在 `renderChoices()` 绘制前替换。

上述修正不改变用户裁决的职责边界：框架仍只提供平台数据与占位符替换纯逻辑，游戏语义全归包。

## 1. TDD 任务序列

### T1 系统动作白名单扩展（设计稿 §3.2）
- 红：`tests/test_choice_render.cpp` 新增用例
  - `SystemActionFor(view, i) == "quit"` 保留
  - `"load:0"` / `"load:2"` → 原样返回；`"save:1"` → 原样返回
  - `"load"` / `"save"`（无参数）、`"load:3"` / `"save:-1"` / `"load:x"` / `"save:10"` → 空串（退化为普通选项）
  - 越界 index 仍返回空串
- 绿：`source/presentation/choice_render.h` 修改 `SystemActionFor` 白名单判定：
  - `quit` 精确匹配
  - `save:` / `load:` 前缀 + 单个数字字符 `0..2`，且字符串长度恰为 6（`N=1`）
  - 其余返回空串
- review：确认旧 `"load"` 不再被识别（设计稿 §4 要求包侧迁移为 `load:N`）；核心不解析该字段。

### T2 platformBindings 解析与替换（设计稿 §3.3 + 修正 0.1/0.2）
- 红：新增 `tests/test_platform_bindings.cpp`，由 `test_main.cpp` 直接 include
  - 纯逻辑 `ApplyBindings(text, bindings)`：`{slot0}` / `{global.endings}` 等占位符按 map 替换；未绑定键保留原文；未知占位符保留原文；空 bindings 原样返回；连续/重复占位符全替换；无闭合括号不误替换
  - `content.h` 解析：`interaction.platformBindings` 对象，键为占位符文本（必须 `{...}` 形式），值为数据源键字符串；非对象/非字符串条目忽略；不声明时 map 为空
- 绿：
  - 新增 `source/presentation/platform_bindings.h`（纯逻辑，零平台头，零 core 依赖）
  - `content.h` `InteractionView` 新增 `std::map<std::string,std::string> platform_bindings`，`parseInteraction()` 解析该对象
  - `vnview.h/.cpp`：`setPlatformBindings()`、`mBoundLines`、`mPlatformBindings`；`load()` / `onAfterRestore()` / 页变化时用 `ApplyBindings` 重建 `mBoundLines` 并据此配置打字机；`renderBody()` 读 `mBoundLines`；`renderChoices()` 对 label 做替换
- review：确认无字段包行为不变（空 map → `mBoundLines == displayLines()`）；choice label 替换不影响 locked_hint 语义；数值/长度安全（仅 std::string 操作）。

### T3 Shell 状态机收缩（设计稿 §3.1）
- 红：`tests/test_shell.cpp` 改造
  - `shell_boot_branches`：标题 3 项，items[0]="新游戏"、items[1]="设置"、items[2]="退出"
  - `shell_title_navigation_and_actions`：Down 三次回游标 0；Up 一次到游标 2；Confirm at 1 = Settings；Confirm at 2 = Quit
  - 删除 Gallery/Credits/LoadGame/SaveGame 相关用例（`shell_submenu_cancel_returns_title` 改为仅设置项；`shell_load_game_action_carries_slot` / `shell_slot_occupancy_display` / `shell_gallery_lists_sorted_global_state` / `shell_boot_resets_gallery_between_packs` / `shell_credits_fallback_and_pack_lines` / `shell_save_*` / `shell_enter_load_game_only_in_game_mode` / `shell_load_game_action_returns_slot` 删除或改写为新语义）
  - `ShellMode` / `ShellActionKind` 形状检查：不再含 Gallery/Credits/LoadGame/SaveGame 枚举名
- 绿：`source/shell/shell.h`
  - `kTitleItems = {"新游戏","设置","退出"}`、`kTitleItemCount = 3`
  - `ShellMode` 保留 `Boot, PackSelect, Title, Settings, Game, Fatal`
  - `ShellActionKind` 保留 `None, StartGame, Quit`
  - 删除 `setGlobalState` / `setSlotOccupancy` / `enterLoadGame` / `enterSaveGame` / `notifySaveDone` / `notifySaveFailed` / `Rebuild*Lines` 及 `slot_occupied_` / `global_` 字段
  - `OnConfirm` 的 Title 分支：0→StartGame / 1→Settings / 2→Quit
  - `OnCancel` 仅处理 Settings
- review：确认 `boot=game` 路径、`PackSelect` 不可玩包阻断、设置持久化等既有测试仍通过；`ShellView` 保留 `gallery_lines` / `credit_lines` 字段（空置，避免牵动 shellview.cpp 形状测试），但不再填充。

### T4 main / shellview 接线重构（设计稿 §3.4/§3.5）
- 红：`tests/test_shellview_contract.cpp`（新增或并入 test_main include）与 `tests/test_main_wiring.cpp`（形状检查）断言：
  - `main.cpp` 不含 `collectProgress` / `CommitEndingToGlobal` / `kInputSave` / `enterSaveGame` / `enterLoadGame` / `ShellMode::Gallery` / `ShellMode::Credits`
  - `main.cpp` 含 `setPlatformBindings` / `save:` / `load:` 系统动作分派
  - `shellview.cpp` 不含 `ShellMode::Gallery` / `ShellMode::Credits` 分支
- 绿：
  - `source/main.cpp`
    - 删除 `collectProgress()` 函数与所有调用；删除 `CommitEndingToGlobal()` 调用及相关 `seen_cgs` / `read_nodes`
    - 删除 X 键存档子循环（原 `kInputSave` 分支 444-511 行）
    - 系统动作分派：`save:N` → `CommitSlotSave(game_backend, N, view.stage().session())`，写日志/警告，不切模式；`load:N` → 带槽 N 重启会话（空槽按既有错误路径处理，留在当前界面）；`quit` → 退出
    - `bindPack()` 删除 `setGlobalState` / `setSlotOccupancy`，改为填充 `platform_values` 数据源（slot.N.status / global.* 空串）并注入 VnView；注入时机在 `runGame()` 构造 view 之后、load 之前
    - 删除 `runGame()` 完成后 `shell.setGlobalState(global)` 调用；保留 `GlobalState` 变量供 `makeGameBackend` 探测损坏（数据收集归零）
  - `source/shellview.cpp`：删除 Gallery / Credits 绘制分支，只画 `view.items`
- review：确认所有退出路径仍显式 `stopBgm`；恢复路径 `attach → LoadSlotSave → Step → onAfterRestore` 未变；单包/多包 boot 未变；`format_version` 仍为 1；core 零改动。

### T5 文档同步与终审验证
- 文档：
  - `docs/galgame-authoring-guide.md`：标题页 3 项、系统动作 `save:N`/`load:N`/`quit`、`platformBindings` 契约、包自绘说明
  - `docs/framework-game-contract.md`：新增 §3.6 平台化收缩契约（职责边界、注入字段），更新核对日期
  - `docs/switch-verification-checklist.md`：更新通用标题页项数、包内自绘存档/读档/鉴赏/制作人员验收步骤
  - `docs/HANDOFF.md`：现状摘要同步
- 验证：
  - host 全量 clean 重编，全部单测通过（基线 406，T1/T2 新增用例后递增）
  - Switch `make clean && make` EXIT=0
  - 架构终审：core 零改动、`format_version` 未变、CMakeLists 未动、纯逻辑零平台头、无临时文件
  - 逐任务 review 记录；全分支终审 diff
- 交付：功能分支 → `main`（--no-ff merge）→ push → 工作区日志追加

## 2. 风险与边界

- **包侧迁移**：启动链包 `choiceActions: ["load","quit"]` 将失效（"load" 退化为普通选项），需包侧改为 `load:N`。设计稿 §4 已明确，属本轮外包侧待办，实施时只记录不改包侧文件。
- **鉴赏数据首版为空**：`global.*` 数据源首版返回空串（设计稿 §6.1），包自绘鉴赏页需自行管理或用静态文本；后续里程碑再定义包侧写入动作。
- **存档格式兼容**：`slot_N` / `global` JSON 与前缀不变，旧存档可读；`SaveBackend` / `CommitSlotSave` / `LoadSlotSave` 保留为平台服务。
- **VnView 单测覆盖**：VnView 需 SDL renderer 无法 host 实例化，`setPlatformBindings` / `mBoundLines` 行为通过形状检查与真机验收覆盖，纯逻辑 `ApplyBindings` 由 host 单测覆盖。
