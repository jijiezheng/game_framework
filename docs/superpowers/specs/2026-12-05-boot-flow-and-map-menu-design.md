# 启动流程与贴图菜单设计（2026-12-05）

> 状态：设计稿已按独立审查与用户拍板回写，待最终批准。
> 只描述契约与框架行为，不含具体游戏内容。
> 目标包：`H:/code/rea/smjre/port_manifest/boot_gamepack`（外部项目，本轮由助手修改）。

## 1. 背景与已核实事实

用户在该包真机运行中发现三个问题。逐条核实代码后，结论如下：

| 现象 | 直接原因 | 代码位置 |
| --- | --- | --- |
| 开机直接进主菜单，无开发商 LOGO | `_START` / `LOGO` / `STITLE_INIT` / `STITLE_READY` 均为 `action`，`StepSilentNode` 连续自动流转、不挂起、不渲染 | `source/core/machine.cpp:444-467,502` |
| 两重菜单 | `kTitleItems[]` 六项通用菜单硬编码；`main.cpp` 流程为 PackSelect → Title → StartGame → `runGame` | `source/shell/shell.h:60,167-170,405-420`；`source/main.cpp:657-679` |
| 选项为黑框文字列表 | `renderChoices()` 固定画半透明矩形；`choiceStyle` / `mapAssetId` 解析后无人消费 | `source/vnview.cpp:439-477`；`source/presentation/content.h:466-470` |

核实时另发现五项诊断未覆盖的事实，均影响方案：

1. **菜单映射在 `content` 根，不在 `interaction` 内**。新包 `STITLE.content` 键为 `title / source_node_type / ending_code / original_out_targets / _source / interaction / scene / systemFlags / menuMap`，`menuMap` 与 `interaction` 同级。框架对 `menuMap` 完全没有解析。
2. **闪光演出有三重断点**。新包写 `scene.screen_effects`，框架解析 `scene.screenEffects`（`content.h:248`）；即便对齐，`stage.h:476-477` 只保存不渲染，`vnview.cpp` 无任何调用。
3. **`choiceStyle` 取值不统一**。新包写 `"map"`，框架测试写 `"hotspot_map"`（`tests/test_presentation.cpp:69-70`），实现须兼容两者。
4. **跳过 Title 会断开 Shell 的两条隐含依赖**。`shell.h:233-243` 的 `notifyGameReturned()` / `enterSaveGame()` 只在 `ShellMode::Game` 有效；`main.cpp:604` 的 `bindPack` 只在 `mode == Title` 时执行。skip 路径若不补 `SelectPack` + `EnterGame` + `bindPack`，保存/返回/存档后端都会失效。
5. **包内"读取/设置"按钮当前是空壳**。`TITLE_LOAD` / `TITLE_SETUP` 是无 `entry_effects` 的 `action`；core 没有 load/save 类 effect op，框架唯一读档入口在通用 Title。要让包内按钮真正可用，必须新增一条表现层到宿主的 system action 桥。

新包 `manifest.assets` 已注册 `menu_map` / `menu_map_focus` / `title_bg`；两张菜单贴图 `MENU01_N.png` / `MENU01_F.png` 均为 **1024×768**，包内 `items[].rect` 使用该源图坐标系。

## 2. 目标 / 非目标 / 反目标

**目标**

- 单包游戏可声明"启动后直接进入游戏"，使包内 LOGO 成为第一帧。
- 包内菜单用贴图按钮呈现，位置由包内 `rect` 给出，焦点随手柄光标移动。
- **包内菜单承担读档入口**：启动阶段即可读档，不必先返回框架通用菜单。
- 保留框架通用菜单供多包选择、设置与返回路径使用。
- 所有能力**按包声明**，框架不持有具体游戏知识。

**非目标**

- 不实现通用 screenEffects 渲染管线（闪光/震动等）。
- 不实现鼠标/触摸 hit-test。
- 不改核心状态机；`action` 静默流转，`presentation` 挂起。
- 不把 LOGO 资源、菜单文案、按钮坐标写进框架仓库或可执行文件。

**反目标（这样改就算失败）**

- 把 `shell.h` 六项菜单改成具体游戏菜单。
- 让 shell 读取或解释 `content` / `script`。
- 跳过 Title 时省略 `EnterGame()` 或 `bindPack()`。
- 让贴图按钮成为唯一渲染方式，导致老包无法选项。
- 把 load/save 塞进 core effect（core 不得依赖 SaveBackend）。
- 提升 `format_version`。

## 3. 约束

- C++11；`-fno-exceptions -fno-rtti`；`Status`/bool + 输出参数。
- `source/core/` 不解析 `content`、不含平台头；`menuMap` / `choiceActions` 属表现层版本约定。
- 容器用 `std::map` / `std::set`，遍历确定性；出边排序 `(-priority, decl_index)`。
- 资源解析统一走 `VnView::textureForAsset()` 回调 + 负缓存；失败静默跳过并写日志，不 Fatal。
- 输出逻辑分辨率 `kScreenW` / `kScreenH`（1280×720）；菜单贴图 1024×768，`rect` 为源图坐标，渲染做 src→dst 映射与缩放。
- manifest / content 字段缺失或类型错误按未声明处理，不报错、不阻断加载。

## 4. 方案比较

### 4.1 启动顺序与双重菜单

- **A. 改 `shell.h` 硬编码游戏菜单**：违反解耦，多包无法成立。**排除**。
- **B. manifest 启动声明（推荐）**：`boot: "game"` 跳过通用 Title 直接 StartGame；缺省 `"menu"` 保持现状。shell 只读一个字符串开关。
- **C. 包内提供 boot 资源给 shell 预演**：shell 开始理解包内容，复杂度高、收益低。**排除**。

**选 B**。

### 4.2 LOGO 演出

- **A. 包内 presentation + 背景贴图 + 已实现的 background transition（推荐）**：LOGO 改 `presentation`，保留到 `STITLE_INIT` 的 auto 边（`machine.cpp:433-436` 保证挂起 `NeedAdvance`），`scene.background.assetId` 指向 logo，`transition` 淡入。不依赖新框架能力。
- **B. 框架实现 screenEffects 渲染**：独立里程碑范围。**本次不做**。
- **C. 框架内置 LOGO**：违反解耦。**排除**。

**选 A**，闪光改用背景淡入（用户已确认）。

### 4.3 选项渲染

- **A. 保持 list 黑框**：不解决问题。**排除**。
- **B. 解析 `content.menuMap` + 贴图按钮（推荐）**：复用现成的 `choiceStyle` 解析、`textureForAsset`、`ChoiceUp/Down/Advance`，list 保留回退。
- **C. 通用 hotspot DSL**：当前只有一个标题菜单需求，过度设计。**排除**。

**选 B**。

### 4.4 包内读档入口

- **A. core 新增 load/save effect**：core 需持有 SaveBackend，破坏分层。**排除**。
- **B. 表现层 system action 桥（推荐）**：`interaction.choiceActions` 声明选项对应的系统动作；`vnview` 确认时经回调请求宿主执行，不改 core、不改提交路径。通用能力，任何包可用。
- **C. 退回通用菜单读档**：用户已否决（要求启动阶段即可读档）。**排除**。

**选 B**（用户已确认）。

## 5. 详细设计

### 5.1 manifest 启动声明

`Manifest` 增加 `std::string boot`，缺省 `"menu"`。`manifest.cpp` 用现有 `ReadOptionalString` 读取，只接受 `"game"` / `"menu"`，其他值按未声明处理。

```json
{ "format_version": 1, "title": "…", "entry": "script/story.graph.json", "boot": "game" }
```

语义仅为"选中包后是否跳过框架通用 Title 直接启动游戏"。不指定 LOGO、菜单项或资源。`format_version` 保持 `1`。

### 5.2 Shell 启动流程

`shell::PackDescriptor` 增加 `boot`，由 `main.cpp` 从 manifest 填入。Shell 只读字符串，不读 `content`。

**不可省略的顺序**：`SelectPack(index)` → `EnterGame()` → 幂等 `bindPack(...)` → 消费/返回 `StartGame`。

- `SelectPack` 决定 `pack_root` 与标题，是 `StartGame.pack_root` 来源。
- `EnterGame()` 使 `mode = ShellMode::Game`；`notifyGameReturned()` / `enterSaveGame()` 只在该态生效。
- `bindPack()` 现由 `main.cpp:604` 在 `mode == Title` 时调用；skip 路径必须显式调用，否则 `game_backend` / `global` / 槽位占用为空。

**单包**：`Shell::init()` 检测 `boot == "game"` → `SelectPack(0); EnterGame();` 设置 pending 启动标志，不 `EnterTitle()`。`main.cpp` 渲染循环前 `bindPack(packs[0], ...)`，再消费 pending 走 StartGame。

**多包**：PackSelect 确认选中 `boot == "game"` 包 → `SelectPack(cursor); EnterGame();` 直接返回 StartGame，跳过 `EnterTitle()`。`main.cpp` 按 `action.pack_root` 定位并 `bindPack`（替换现有仅 PackSelect→Title 的绑定时机，保持幂等）。

**返回路径**：游戏内 Plus 返回、系统动作退出后，仍由 `notifyGameReturned()` 回通用 Title（多包换包/设置/退出的兜底）。启动阶段的读档由包内菜单承担，不再依赖通用 Title。

### 5.3 包内 LOGO 改动（外部项目，本轮由助手执行）

1. 复制 `gra_png/LOGO_02.png` 或 `RE_TITLE_LOGO.png` 到包 `gfx/`，`manifest.assets` 注册 `"logo"`。
2. `LOGO` 节点由 `action` 改为 `presentation`，保留到 `STITLE_INIT` 的 auto 边；`scene.background.assetId = "logo"`，`transition = {"type":"fade","durationMs":500}`。
3. 移除或忽略 `screen_effects` 闪光声明。
4. STITLE 的 `interaction.choiceActions` 注入系统动作（见 §5.7）。
5. 改后运行 `graph_check`，确认 0 error。不改 core、不改框架内游戏数据。

### 5.4 menuMap 解析

`source/presentation/content.h`（表现层）：

```
MenuMapItemView { label, node, target, vector<int> rect }
MenuMapView     { map_asset_id, focus_asset_id, vector<MenuMapItemView> items, present }
ContentView     增加 MenuMapView menu_map        // content 根字段
```

`InteractionView` 保持只读 `choiceStyle` / `mapAssetId` / `allowSkip` / `allowAuto` / `allowHistory`。

`parseContent()` 从**根对象**读取 `"menuMap"`：

- 非对象时 `present = false`。
- `mapAssetId` / `focusAssetId` 只接受字符串；`items` 只接受对象数组；未知字段忽略。
- `rect` 为数字数组：5 元素 `[style, x1, y1, x2, y2]`（新包形状，源图 1024×768）；4 元素 `[x, y, w, h]` 兼容；其他长度跳过该项。
- `label` / `node` / `target` 仅展示与日志；提交的仍是 core 的 `edge_id`。

### 5.5 vnview 贴图按钮渲染

**贴图模式进入条件（全部满足）**

1. `choice_style` 为 `"map"` 或 `"hotspot_map"`；
2. `content.menu_map.present` 且 `items.size() == choices.size()`；
3. `map_asset_id` 非空且纹理加载成功。

任一不满足 → 回退现有 list 黑框 + 日志（不 Fatal、不空白）。

**绘制**

- 先画 `scene.background`，再以 `mapAssetId` 为菜单底图铺满输出。
- `focusAssetId` 是**整屏 1024×768 高亮图**（`MENU01_F.png`），不是单按钮 sprite：按当前项 rect 取 `srcrect=(x1,y1,x2-x1,y2-y1)`、`dstrect=同一 rect 缩放到输出`，非焦点项不画。
- 文字使用 core 的 `ChoiceView.label`，`locked_hint` 沿用灰显；不用 `item.label`。
- rect 越界钳制。

**测试缝**：纯函数 `UseMapChoiceRendering(const ContentView&, size_t choice_count, bool map_texture_available)` 与 `MapRectToScreen(const std::vector<int>&, int, int)`；单测不构造 `VnView`（依赖真实 SDL）。

**输入**：沿用 `ChoiceUp` / `ChoiceDown` / `Advance`。

### 5.6 文档同步

- `docs/framework-game-contract.md` §2.1 加 `boot`；§3.3 增补 `content.menuMap` 与 `interaction.choiceActions` 属表现层版本约定。
- `docs/galgame-authoring-guide.md` 增补启动声明、菜单映射与 rect 约定、系统动作字段、回退行为。
- `docs/switch-verification-checklist.md` 增补真机验证项。

### 5.7 system action 桥（包内读档入口）

**字段**：`InteractionView` 增加 `std::vector<std::string> choice_actions`，解析 `interaction.choiceActions`（字符串数组，与 core choices 按 index 对应）。白名单：`"load"` / `"quit"`；未知值或空串按无动作处理。数组长度不足时多余选项按无动作。

**VnView**：在 NeedChoice 且 `Advance` 确认时，先取 `choice_actions[choiceIndex()]`：

- 无动作 → 保持现有 `SubmitPlayerChoice(edge_id)`。
- 有动作 → 不提交 core，通过新增回调 `std::function<void(const std::string&)> on_system_action` 通知宿主，并立即结束当前帧输入处理。

**main**：`runGame` 增加输出参数 `std::string &system_action`。回调写入后跳出游戏循环并正常返回（不 Fatal）。外层 shell 主循环：

- `"load"` → `shell.enterLoadGame()`（新增，仿 `enterSaveGame()`，仅 Game 态有效，进入 LoadGame 菜单）；玩家选槽位后走现有 `LoadGame` action → `runGame(slot)` 恢复路径。
- `"quit"` → 退出应用。

**core 不变**：不认识 system action，不推进状态，不写存档。

**包内**：STITLE 五项为 `新游戏 / 続きから / おまけ / 環境設定 / ゲーム終了`，`choiceActions` 设为 `["", "load", "", "", "quit"]`。前两项之外的空 action 节点保持原样。

**测试缝**：纯函数 `SystemActionFor(const ContentView&, size_t index)` 返回动作字符串，供 host 单测；回调与 shell 转换靠真机清单验证。

## 6. 不变量

1. `source/core/` 不出现 `boot` / `menuMap` / `choiceActions` 等表现层字段名。
2. 缺省/非法 `boot` 的包行为与改动前一致。
3. `choiceStyle: "list"`、无 menuMap、资源加载失败三种情况都走原 list 渲染。
4. 贴图按钮不改变提交路径：普通选项仍由 `SubmitPlayerChoice(edge_id)` 提交 core 的选项。
5. 系统动作不经 core、不写存档、不推进状态；未知动作按普通选项处理。
6. skip 路径保留 `SelectPack` + `EnterGame` + 幂等 `bindPack`；游戏内保存与返回能力不退化。
7. 多包选择与返回标题的通用菜单能力不退化。
8. 不提升 `format_version`；字段变化均为语义追加。

## 7. 测试策略

- `test_manifest.cpp`：`boot` 缺省/合法/非法/非字符串。
- `test_shell.cpp`：单包 `boot=game` 跳过 Title 且进入 Game 态；单包缺省仍进 Title；多包 skip；返回后仍进 Title；`enterLoadGame` 仅在 Game 态生效；绑定幂等。
- `test_presentation.cpp`：`content.menuMap` 根层级解析、items/rect/focusAssetId/未知字段/缺省；`choiceStyle` 两种贴图值；`choiceActions` 白名单与缺省。
- `test_vnview_contract.cpp`：`UseMapChoiceRendering` 进入/回退、`MapRectToScreen` 坐标映射、`SystemActionFor` 白名单与越界（纯函数，不构造 VnView）。
- host 全量从 250 起，预计增至 275 左右；Switch 全量构建 EXIT=0，RomFS 仅 `.gitkeep`。
- 真机清单：LOGO 第一帧 → 包内贴图按钮 → 焦点移动 → "続きから" 进入读档 → 选中槽位恢复 → Plus 返回 → 多包选择不退化。

## 8. 风险与遗留

1. **rect 坐标**：`[style,x1,y1,x2,y2]` 源坐标 1024×768 由新包数据反推，需真机截图确认；4 元素 `[x,y,w,h]` 兼容路径一并实现。
2. **screenEffects 缺口**：本轮用背景淡入规避闪光；若需原版闪光，另立里程碑。
3. **包装载顺序**：`choiceActions` 与 core choices 必须 index 对齐；数量不等时多余项按无动作，贴图模式要求 items 与 choices 等长否则回退 list。
4. **系统动作与存档**：`"load"` 会退出当前游戏循环再以 slot 重新启动；当前会话未提交的进度不自动保存，与现有"Plus 返回提交进度"语义不同，需在作者指南中写明。
