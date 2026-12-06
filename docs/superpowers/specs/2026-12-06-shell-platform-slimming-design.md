# 框架平台化收缩设计稿（2026-12-06）

## 1. 背景与裁决

用户确认：**框架层不应涉及游戏内部逻辑与数据**，游戏包应自绘自己的菜单。三项裁决：

1. 通用标题页保留 **新游戏 / 设置 / 退出** 三项，移除"读取 / 鉴赏 / 制作人员"。
2. 存储机制（`SaveBackend` / `CommitSlotSave` / `LoadSlotSave` / `GlobalState`）**保留为平台服务**，由游戏包触发；当前催眠术游戏自带存档功能，属此类。
3. 包内标题页**完全自绘**读取 / 鉴赏 / 制作人员，框架不再提供这些 UI，也不主动收集游戏数据。

这是一次契约级收缩。核心原则：**框架只做平台能力（选包、启动、设置、存储、字体、音频），游戏内容（菜单文案、画面、进度语义）全部归包**。

## 2. 职责边界

| 能力 | 现状 | 收缩后 |
|---|---|---|
| 通用标题菜单 | 6 项固定 | 3 项固定：新游戏 / 设置 / 退出 |
| 包标题文字 | 框架绘制 `pack_title` | 保留（平台级包标识） |
| 读取页（选槽 UI） | 框架 `ShellMode::LoadGame` | 移除；包自绘，系统动作触发 |
| 存档页（选槽 UI） | 框架 `ShellMode::SaveGame`，X 键进入 | 移除；包自绘，系统动作触发 |
| 鉴赏页 | 框架 `ShellMode::Gallery` | 移除；包自绘 |
| 制作人员页 | 框架 `ShellMode::Credits` | 移除；包自绘 |
| 存档读写 / 按包隔离 | core + `FileSaveBackend` | 保留，由系统动作调用 |
| 结局 / CG / 已读收集 | main 主动 `collectProgress` + `CommitEndingToGlobal` | 移除主动收集（★见 §6） |
| 设置（音量 / 文字速度 / 自动翻页） | 框架全局 `settings` | 保留（平台级偏好） |
| `boot=game` 跳过标题 | 保留 | 保留 |

## 3. 契约变更

### 3.1 通用标题页（`source/shell/shell.h`）

- `kTitleItems` 改为 `{"新游戏", "设置", "退出"}`；`kTitleItemCount` 改为 3。
- `ShellMode` 枚举移除 `Gallery` / `Credits` / `LoadGame` / `SaveGame`；保留 `Boot` / `PackSelect` / `Title` / `Settings` / `Game` / `Fatal`。
- 删除 `enterLoadGame` / `enterSaveGame` / `notifySaveDone` / `notifySaveFailed` / `setSlotOccupancy` / `setGlobalState` / `RebuildLoadItems` / `RebuildGalleryLines` / `RebuildCreditLines` 及其状态字段 `slot_occupied_` / `global_`。
- `OnConfirm()` 的 `Title` 分支改为：case 0 新游戏、case 1 设置、case 2 退出；删除 case 1 读取 / case 2 鉴赏 / case 4 制作人员。
- `ShellActionKind` 保留 `StartGame` / `Quit`；`LoadGame` / `SaveGame` 不再由 Shell 产出，存档动作改走系统动作（§3.3）。

### 3.2 系统动作扩展（`interaction.choiceActions`）

白名单由 `load` / `quit` 改为：

| 动作 | 语义 |
|---|---|
| `quit` | 退出应用（保留） |
| `save:N` | 把当前会话提交到槽 N（N=0..2），无 UI；成功 / 失败由日志与 `hint` 反馈，不弹框架页 |
| `load:N` | 以槽 N 重新启动会话（N=0..2），无 UI；空槽 / 损坏按既有错误路径处理 |

- `N` 必须是 `0`..`2` 的单字符数字；越界 / 非数字 / 无参数形式按未知动作处理 → 退化为普通选项（走 `SubmitPlayerChoice`），不 Fatal。
- 有动作的选项**不提交 core、不推进状态**；`save:N` 提交当前 `session`（与 X 键存档等价），`load:N` 结束当前会话并按槽重启。
- 不改变 `format_version`（仍为 1）；`content` 内字段，核心不解析。

### 3.3 包侧数据查询接口（自绘页的数据来源）

包自绘存档 / 鉴赏页需要运行时数据（哪些槽有存档、解锁了哪些结局 / CG）。新增**平台数据注入**契约：

`content.interaction.platformBindings`（可选对象）：占位符 → 平台数据源键。

```json
"interaction": {
  "choiceStyle": "map",
  "choiceActions": ["load:0", "load:1", "load:2", "quit"],
  "platformBindings": {
    "{slot0}": "slot.0.status",
    "{slot1}": "slot.1.status",
    "{slot2}": "slot.2.status"
  }
}
```

数据源键白名单：

| 键 | 值 |
|---|---|
| `slot.<N>.status` | `"空"` / `"已保存"`（N=0..2） |
| `global.endings` | 已解锁结局，逗号连接 |
| `global.cgs` | 已见 CG，逗号连接 |
| `global.readNodes` | 已读节点，逗号连接 |

- `presentation::StagePresentation` 新增 `platform_values`（`std::map<std::string,std::string>`），由宿主在绑定包 / 读档后填充。
- `VnView` 绘制 `dialogue.text` 与 choice label 时，将 `{占位符}` 替换为对应值；未绑定 / 未知键保留原文。
- 不声明 `platformBindings` 时无替换，行为与现状一致。
- 该字段属表现层版本约定，核心不解析、`content` 原样透传，不提升 `format_version`。

### 3.4 main 主循环（`source/main.cpp`）

- 删除 `bindPack()` 中的 `setGlobalState` / `setSlotOccupancy`；改为填充 `StagePresentation.platform_values`。
- 删除 `runGame()` 中的 `collectProgress` 调用与 `CommitEndingToGlobal`（★见 §6）。
- 系统动作分派改为：`save:N` → `CommitSlotSave`；`load:N` → 带槽号重启；`quit` → 退出。
- 移除 X 键存档入口（`kInputSave` / `kInputSave` 映射可保留枚举但不再用于存档）—— 存档改由包菜单触发。
- 删除 `gallery` / `credits` 的 Shell 模式分派。

### 3.5 绘制层（`source/shellview.cpp`）

- 删除 `ShellMode::Gallery` / `Credits` 的 `drawLines` 分支；通用标题页只绘制三项文字菜单。

## 4. 兼容与迁移

- **既有包**：未声明新字段的包行为变化仅有一处——通用标题页从 6 项变 3 项，读取 / 鉴赏 / 制作人员入口消失。若包未自绘这些菜单，玩家将无法从通用标题页进入它们。启动链包已有包内 STITLE 贴图菜单（`choiceActions` 含 `load` / `quit`），需迁移为 `load:N` 语义；序章包无包内标题页，需包侧补入口或接受功能降级。
- **存档格式**：`slot_N` / `global` JSON 结构与键前缀不变，旧存档可直接读取。
- **设置**：仍用无前缀 `settings` 键，跨包共享。

## 5. 验证计划

- host 单测：更新 `test_shell.cpp`（移除 Gallery / Credits / LoadGame / SaveGame 相关用例，新增标题三项与系统动作分派用例）；新增 `platformBindings` 解析与占位符替换用例。全量通过。
- Switch clean build：`make clean && make` EXIT=0。
- 真机清单：更新通用标题页项数、包内自绘存档 / 读档 / 鉴赏 / 制作人员的验收步骤。
- 架构终审：core 零平台头、`format_version` 仍为 1、CMakeLists 未动。

## 6. ★ 需用户过目的默认取舍

1. **结局 / CG / 已读的主动收集**：我建议**同时移除** main 的 `collectProgress` + `CommitEndingToGlobal`。理由：用户明确"框架不涉及游戏数据"，继续后台收集会产生无人消费的死数据；`platformBindings` 的 `global.*` 键由包自行写入（待后续里程碑定义写入动作），首版这些键返回空串。若你希望保留后台收集供包读取，我改为保留。
2. **X 键存档**：建议移除，存档统一走包内菜单。若你希望 X 键保留为"快速存档到槽 0"的兜底，我保留它。
3. **通用标题页包标题文字**：建议保留（平台级包标识，非游戏数据）。若你要求连包标题也归包自绘，我移除。
4. **空槽读取**：建议 `load:N` 遇空槽返回明确错误并停留在当前界面，不进入游戏。若你希望静默忽略，我改。

> 上述四项按建议实现；若有不同裁决，标记对应项即可，我据以调整后再实施。
