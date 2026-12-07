# Galgame 开发指南（v3.1 框架）

> 面向：在本仓库框架上开发**新游戏**的剧本作者与工程开发者。
> 依据：`source/core/` 的实际实现（不是设计稿），所有字段名与行为均可在代码中核对。
> 最后核对：2026-12-07（解耦部署真机验收通过；§4.5 全局对话框配置、§4.6 补记全局说话人名牌）。§5 的编译命令与 §6 的数据均在本机实测过。
> 本文只描述契约与数据格式；项目当前状态见 `README.md` 与 `docs/HANDOFF.md`。

**配套文档**：

- `docs/framework-game-contract.md` —— 框架与游戏包之间的契约（manifest schema、`content` 透传、版本兼容）。框架与游戏各自独立开发、升级时共同遵守这一份规范。
- `docs/superpowers/specs/2026-12-03-galgame-framework-design.md` —— 六模块内部设计规格（实现期防偏差基准）。

---

## 0. 先看清现状

框架与游戏包已完全解耦，两层均已完成：

| 层 | 状态 | 说明 |
| --- | --- | --- |
| 核心 `source/core/` | ✅ 完成 | 平台无关，220 个 host 单测（全仓库合计），aarch64 交叉编译通过 |
| 表现层 | ✅ 完成 | `source/vnview.*` 逐字/立绘/CG/语音，`source/presentation/` 解析 v3.1 六块并调度 cue、快照恢复、背景淡入/crossfade；真机已确认画面与声音 |

`source/main.cpp` 在运行时探测容器根：优先 `sdmc:/game_dev/`（其 `packs/index.json` 存在即用），否则回退 `romfs:/`；随后通过 `LoadGamePack` 加载 manifest。剧本入口由 `manifest.entry` 指定，字体由 `manifest.font` 指定，框架侧没有写死剧本名。v1 指令流路线已废弃。

真实游戏数据（剧本、图片、字体、音频）位于独立游戏包，SD 卡部署副本为 `gamepack_sd/game_dev/`（从外部素材重建，见真机清单附 B），仓库 `romfs/` 只有 `.gitkeep`。默认 `.nro` 不含任何游戏数据（纯框架约 10.7 MB）。也可用 `make ROMFS=examples/sample_gamepack` 打入样例包验证（§10、§14）。

**结论**：框架能编译、能跑、能在实机上看到真实背景/立绘、听到 BGM/SE/人声、存档读档并走到结局；解耦部署（换 SD 卡包不改框架）已真机验收通过。

> 真实剧本由外部转换器生成并频繁更新，本文中的节点/边数量仅为某次实测快照，以实际文件为准。

---

## 1. 目录约定

```
romfs/                    仓库内只保留 .gitkeep；真实数据已迁出
source/
  main.cpp               平台组装 + 容器根探测 + 主循环（零 SDL/libnx 类型）
  vnview.h/.cpp          表现层：逐字/立绘/CG/语音、解析 content_raw、翻页、选项
  shellview.*            标题菜单渲染（可选图片背景）
  shell/                 pack_index.h scheme 感知路径解析 / shell.h
  presentation/          content.h / cue.h / stage.h / typewriter.h / background_fade.h …
  assets.* textutil.*    资源加载 / UTF-8 换行与测量
  manifest/              manifest.json 契约解析
  platform/              PlatformBackend 接口与 Switch 后端实现
  gamepack/              manifest + 资源提供者驱动的包加载
source/core/             核心（不要在这里放任何剧情/资源名）

sd:/game_dev/             独立游戏包（SD 卡部署，可从外部素材重建）
  packs/index.json        包索引：框架启动配置
  packs/demo/
    manifest.json        标题 / 入口 / 字体 / 资源目录 / 版本要求
    script/story.graph.json  v3.1 剧本图（入口由 manifest.entry 指定）
    font/sample_zh.ttf    中文字体（覆盖 shell 菜单文案）
    gfx/bg/ gfx/ch/       背景图与立绘
    audio/                BGM（WAV 源文件）/ SE / 人声（源文件，无转码）
```

`Makefile` 里 `SOURCES := source source/core source/manifest source/platform source/gamepack`，`INCLUDES := include source`——核心必须一起编进来，且表现层用 `#include "core/xxx.h"` 引核心头文件。`source/shell/` 与 `source/presentation/` 均为 header-only，通过 include 路径引用，不单列源码目录。

`romfs/` 整个目录会被打包进 `.nro`，当前只有 `.gitkeep`，因此默认 `.nro` 不含游戏数据。真实包通过 `sdmc:/game_dev/packs/index.json` 挂到运行时资源根（§13.1）；样例包可用 `make ROMFS=examples/sample_gamepack` 打包验证（§10、§14）。仓库内另有一份只用于验证加载契约的极简样例包 `examples/sample_gamepack/`，见 §10。

---

## 2. 剧本图 JSON 规范

### 2.1 顶层结构

```json
{
  "version": "3.1",
  "entry_node_id": "SMAIN",
  "global_fallback_target_id": null,
  "declarations": { "flags": [], "vars": { "V001": 0 }, "collections": [] },
  "nodes": [ ... ],
  "edges": [ ... ],
  "endings": [ ... ]
}
```

| 字段 | 必填 | 说明 |
| --- | --- | --- |
| `version` | 是 | 必须是字符串 `"3.1"`。写成数字 `3.1` 会被判 `InvalidGraph` |
| `entry_node_id` | 是 | 入口节点，必须存在于 `nodes` |
| `global_fallback_target_id` | 否 | 图级兜底目标。为 `null` 表示没有 |
| `declarations` | 否 | 符号表，见 §2.5。**强烈建议写全** |
| `nodes` / `edges` | 是 | 节点与边数组 |
| `endings` | 否 | 结局规则数组 |

**未知顶层字段会被忽略**（例如转换器写入的 `_conversion` 统计块），可以安全保留。

### 2.2 节点

```json
{
  "id": "PROL_A",
  "kind": "presentation",
  "content": { "...": "核心不解析，原样透传给表现层" },
  "entry_effects": [],
  "fallback_target_id": null,
  "ending_id": null
}
```

`kind` 只能取五个值，语义完全不同：

| kind | 行为 | 是否有出口要求 |
| --- | --- | --- |
| `presentation` | 进入后**挂起**，等玩家推进或选择 | 有可用 choice ⇒ `NeedChoice`；无 choice 但有 auto ⇒ `NeedAdvance`；都没有 ⇒ 兜底 |
| `timed` | 同 `presentation` 挂起渲染，但无选项时由表现层按毫秒**自动逐页推进**（详见 §13.9） | 无 selectable ⇒ `NeedAdvance`；有 selectable ⇒ 降级为 `NeedChoice` 手动选择 |
| `router` | 静默自动流转，不挂起 | 必须有可用 auto 边，否则兜底 |
| `action` | 同 `router`（纯执行 effects 后继续） | 同上 |
| `terminal` | 结算结局，会话结束 | 无 |

- `id` 全局唯一，重复会被加载器拒绝（`InvalidGraph`）。
- `entry_effects` 在**进入节点时应用一次**，且只有这条路径能应用。回溯不会重放。
- `ending_id` 只对 `terminal` 有意义，优先级高于 `endings` 规则。
- `fallback_target_id` 指向本节点的兜底目标，必须存在。

### 2.3 边

```json
{
  "id": "e_goto_SMAIN_687",
  "source_id": "SMAIN",
  "target_id": "PROL_A",
  "mode": "auto",
  "priority": 0,
  "label": "",
  "locked_hint": "",
  "guard": null,
  "visibility_guard": null,
  "effects": []
}
```

| 字段 | 说明 |
| --- | --- |
| `mode` | `auto` = 自动流转；`choice` = 玩家选项。**必填**，其它值判 `InvalidGraph` |
| `priority` | 越大越优先。同 `priority` 时按**声明数组下标**升序，保证确定性 |
| `label` | 选项文本。`mode == "choice"` 时**不能为空**（校验器报 `CHOICE_MISSING_LABEL`） |
| `locked_hint` | 选项锁定时的提示文案 |
| `guard` | 可选条件：为假时该 auto 边不可用 / 该 choice 不可选（显示为灰色） |
| `visibility_guard` | 可选条件：为假时该选项**根本不出现**在列表里 |
| `effects` | 沿这条边转移时应用的变更 |

`visibility_guard` 和 `guard` 的区别很重要：前者是"玩家看不到"，后者是"看得到但点不了"。

### 2.4 结局规则

```json
{ "ending_id": "BADJ_03", "priority": 0, "guard": null }
```

`terminal` 节点没有写 `ending_id` 时，按 `(-priority, decl_index)` 顺序取**第一条 guard 为真**的规则。

⚠️ 如果 `terminal` 既没有 `ending_id`，也没有任何 `endings` 规则命中，结局 id 会是**空串**且不报错。建议每个 `terminal` 都显式写 `ending_id`。

### 2.5 声明表与默认值

```json
"declarations": {
  "flags": ["flag_seen_prologue"],
  "vars": { "V023": 0, "V024": 100 },
  "collections": ["cg", "items"]
}
```

- `flags`：合法的布尔标记键
- `vars`：合法的数值变量键**及其默认值**
- `collections`：合法的字符串集合键
- `context` 命名空间由运行时写入，**不需要声明**

**默认值会自动回填**：guard 里引用 `{"ns":"var","key":"V023"}` 而没写 `default_value` 时，加载器会用 `declarations.vars.V023` 补上。所以声明表写全，剧本里就不用到处重复默认值。

未在声明表中出现的键，校验器报 `UNDECLARED_SYMBOL`（阻断级）。

### 2.6 条件树

```json
{ "kind": "cmp",
  "left":  { "ns": "var", "key": "V023" },
  "op": "eq",
  "right": { "is_ref": false, "value": 0 } }
```

`kind` 五种：

| kind | 结构 |
| --- | --- |
| `and` / `or` | `"children": [ {条件}, ... ]` |
| `not` | `"child": {条件}` |
| `cmp` | `"left": {状态引用}, "op": ..., "right": {操作数}` |
| `contains` | `"collection": {状态引用}, "item": {操作数}` |

`op` 取 `eq` `ne` `lt` `le` `gt` `ge`。

- **状态引用**：`{"ns": "flag|var|collection|context", "key": "...", "default_value": ...}`（`ns` 也可写成 `namespace`）
- **操作数**：常量 `{"is_ref": false, "value": <标量>}`；引用 `{"is_ref": true, "ref": {状态引用}}`

跨类型比较（数字比字符串）恒为 `false`，不会报错——写错类型会静默走错分支，**这是最容易踩的坑**。

### 2.7 效果

```json
{ "op": "add_var", "key": "V023", "value": 1 }
```

| op | 要求 | 说明 |
| --- | --- | --- |
| `set_flag` | `value` 必须是**布尔** | 写 `0/1` 会返回 `TypeMismatch` |
| `set_var` | 任意标量 | 直接覆盖 |
| `add_var` | `value` 必须是**数值**，且已有值也必须是数值 | 累加 |
| `add_item` | `value` 必须是**字符串** | 集合插入，幂等 |
| `remove_item` | `value` 必须是**字符串** | 集合删除，幂等 |
| `set_context` | 任意标量 | 写运行时上下文 |

⚠️ **命名空间由 `op` 决定，不是由 `key` 决定**。同一个字符串 `"V023"` 写在 `set_var` 里动的是 `variables`，写在 `add_item` 里动的是 `collections`，两者互不相干：

| `op` | 作用命名空间 |
| --- | --- |
| `set_flag` | `flags` |
| `set_var` / `add_var` | `variables` |
| `add_item` / `remove_item` | `collections` |
| `set_context` | `context` |

⚠️ `current_node_id` 和 `entered_node_id` 由核心独占，`set_context` 写了也会被覆盖。

⚠️ `set_var` **不做类型检查**，可以把一个数字变量直接覆盖成字符串；但之后对它 `add_var` 就会 `TypeMismatch`。要累加就用 `add_var`，要重置就用 `set_var`，别混用类型。

---

## 3. 编写规范

### 3.1 节点粒度（场景块为现状）

规格 §5.3 写的是"**一个 presentation 节点 = 一句台词**"。但当前转换器产出的实际剧本是"**一个节点 = 一个场景块**"，台词放在 `content.lines[]` 里：

```json
"content": {
  "title": "场景标题",
  "source_node_type": "纯顺序",
  "ending_code": "",
  "original_out_targets": ["OMAKE", "BADJ_02A"],
  "lines": [
    { "line": 1, "jp": "……", "zh": "……", "off": 48 },
    { "line": 2, "jp": "……", "zh": "……", "off": 151 }
  ]
}
```

实测当前剧本：**205 个节点，平均每个节点 180 行台词，最大 1647 行**。

两种粒度核心都能跑（核心不解析 `content`），差别在表现层：

| 粒度 | 表现层职责 | 存档/回溯粒度 |
| --- | --- | --- |
| 一句一节点 | 直接渲染 `content` | **行级**，回溯精确 |
| 场景块（现状） | 表现层按 `\n` 维护行游标并写入 `State.context` | **行级**（按 `(node_id, 行号)` 恢复） |

现状已定为**场景块 + 表现层行游标**：游标随存档保存、读档与快照回溯恢复到块内同一行，不会再退回块首。具体约定见 §3.2。

### 3.2 场景块内的行游标与句级事件

以下均为**表现层约定**，核心仍不解析 `content`，剧本的 `content` 继续原样透传。

- **分行**：台词来源是 `content.dialogue.text`（§3.1 示例里的 `lines[]` 是早期转换器形状），`\n` 是唯一分行依据，一个 `\n` 分段即一句台词；禁止用标点（`。`/`！`/`？` 等）二次断句。空 `dialogue.text` 是**零行块**，没有台词可演，直接作为 `choice` / `auto` 分支点。
- **保留键**：`vn.line_cursor`（当前行号，0 基）与 `vn.line_node_id`（游标所属节点 id）由框架写入 `State.context`。作者**不得**用 `set_context` 写任何 `vn.` 前缀键——该前缀由框架保留，框架不对其含义作契约承诺。
- **`lineEvents[]` 形状**：写在 `content.dialogue.lineEvents`，每个元素形如

  ```json
  { "line": 1,
    "audio": {
      "seList": [ { "assetId": "se_xxx", "trigger": { "mode": "immediate" } } ],
      "voice": { "assetId": "voice_xxx" },
      "bgm": { "policy": "play", "assetId": "bgm_xxx" }
    },
    "scene": { "cg": { "assetId": "cg_xxx" } } }
  ```

  `line` 是 **0 基**逻辑行号（即 `\n` 分段的下标）；`audio.seList` / `audio.voice` / `audio.bgm` / `scene.cg` 都是可选字段，未声明的保持现状。整个 `lineEvents` 未声明时，行为与旧数据完全一致：节点级 `audio.seList` 等照常触发，不报错、不提升 `format_version`。
- **触发时机**：句级事件按 `line` 索引，游标进入该行时触发。读档 / 回溯**不补播**：游标所在行及之前行的 cue 静默标记、之后行保持未触发，玩家继续推进时才触发。⚠️ 游标按**折行页**推进（一次 Advance 前进一个折行页），同页内非首行的事件不会逐行触发；需要逐句事件时请拆成独立场景块。
- **存档恢复**：按 `(node_id, 行号)` 恢复——只有 `vn.line_node_id` 与当前节点一致时游标才有效，不匹配视为块首。旧存档缺游标键时从**块首**（行 0）开始，不报错。
- **持续视觉字段**（`scene.cg`）：CG 一旦在某行声明会持续保留到后续未声明行。读档 / 回溯时会按「行号升序、同行按声明序」重建游标行及之前**最后一次**声明的 CG，即使游标所在行本身没有 CG 声明也能还原画面；`assetId` 为空表示清空 CG。该重建只改视觉状态，**不补播**任何音频 / 语音 / BGM，且不依赖 `lineEvents` 在 JSON 中的书写顺序。
- **真机限制**：Switch 真机 UI **没有句级回溯入口**；句级回溯定位与静默恢复只在 host 单测层验证（见 `docs/switch-verification-checklist.md` 附 C）。

### 3.3 命名约定（沿用现有剧本）

- 节点 id 用大写 + 下划线，带场景前缀：`SMAIN`、`PROL_A`、`BADJ_02A`、`D2_G00`
- 边 id 用 `e_<来源语义>_<源节点>_<序号>`：`e_goto_SMAIN_687`、`e_menu_BADJ_02A_0_0`
- 变量用 `V###` 或语义前缀 `E###`，与 `declarations.vars` 严格对应

id 只要全局唯一即可，但**保持可读性**对排查兜底链、死端问题帮助极大。

### 3.4 选项

```json
{ "id": "e_menu_D2_G00_0_10", "source_id": "D2_G00", "target_id": "D2_G01",
  "mode": "choice", "label": "寻找筱原惠", "priority": 0,
  "guard": { "kind": "cmp", "left": {"ns":"var","key":"V023"}, "op":"eq",
             "right": {"is_ref": false, "value": 0} },
  "visibility_guard": null, "effects": [] }
```

- 一个 `presentation` 节点上有多条 `choice` 边时，只要有一条**可选**，就严格等玩家选择，不会自动走 auto 边。
- 全部可见选项都被 `guard` 锁死、且没有可用 auto 边 ⇒ 走兜底 + 诊断事件（`ALL_CHOICES_LOCKED`），**不会挂起一排灰选项**。
- 想"某些条件下不显示这个选项"，用 `visibility_guard`，不要用 `guard`。

### 3.5 路由与条件分流

`router` 节点只做条件分流，不产生挂起：

```json
{ "id": "D2_G01", "kind": "router", "content": null }
```

配合带 `guard` 的 auto 边使用。注意：
- `router` 必须有至少一条无条件（`guard: null`）的 auto 边，否则校验器报 `ROUTER_WITHOUT_FALLBACK` 告警
- 静态上无法证明有出口时，运行时无可用 auto 边 ⇒ 兜底 + `NO_AVAILABLE_AUTO_EDGE`

### 3.6 兜底

三层，从近到远：

1. 节点级 `fallback_target_id`
2. 图级 `global_fallback_target_id`
3. 都没有 ⇒ 以 `system_dead_end` 收尾（会话结束，不是崩溃）

兜底链会做**环检测**：同一节点第二次成为兜底起点就立即熔断并报 `FALLBACK_CYCLE_DETECTED`。合法长链最多 64 跳（`FALLBACK_HOP_LIMIT_EXCEEDED`）。

**建议**：给每个 `presentation` 节点显式配 `fallback_target_id`，指向一个"内容缺失"的说明节点，而不是依赖图级兜底。

### 3.7 结局

`terminal` 节点显式写 `ending_id` 最稳：

```json
{ "id": "BADJ_03", "kind": "terminal", "ending_id": "BADJ_03" }
```

需要按条件动态决定结局时，才用 `endings` 规则表。

---

## 4. 素材规范

### 4.1 图片

| 类型 | 路径 | 规格 | 现状 |
| --- | --- | --- | --- |
| 背景 | 游戏包 `gfx/bg/*.png`（`manifest.bg_dir`） | 1280×720，PNG | 表现层按全屏铺满绘制 |
| 立绘 | 游戏包 `gfx/char/*.png` | PNG 带透明；尺寸按需 | 无新字段时等比缩放到 720 高、水平居中、底部对齐（旧路径）；声明定位字段后按归一化坐标 + anchor + scale 分层放置 |

**assetId 必须注册**：立绘与 CG 的 `assetId` 都要写进 `manifest.assets`，框架**不按目录猜路径**。立绘取角色声明的 `appearanceId`（为空则取 `actorId`），CG 取快照字段 `cg_asset_id`。未注册、解析失败或纹理加载失败时静默跳过绘制并写日志，正文照常显示。

**立绘定位与分层（本轮新增）**：写在 `content.scene.characters[]` 的每个角色对象上。

- 角色级字段：`x` / `y`（归一化 0..1，锚点在屏幕上的位置，非法钳到 `[0,1]`）、`scale`（相对纹理原始像素的倍数，合法范围 `[0.01,100]`，缺省 `1.0`）、`anchor`（字符串枚举，见下）、`z`（整数层序，小者先画，可为负，缺省 `0`）。
- `anchor` 九值（严格小写）：`topleft` `top` `topright` / `left` `center` `right` / `bottomleft` `bottom` `bottomright`，表示纹理上哪个点对齐到 `(x,y)`；缺省 `bottom`。大小写不符或未知取值视为未声明。
- `layers`（数组）：一个角色内嵌多层（如 body + face）。每层 `{ "assetId": ..., "x": ..., "y": ..., "scale": ..., "anchor": ... }`，**四项变换必须整组声明**才生效，否则整组继承角色级；数组顺序即层序，后者覆盖前者。`assetId` 为空的层跳过。
- **兼容回退**：未声明任何新字段且 `layers` 为空 → 走旧路径（等比 720 高、居中底对齐），现有包画面不变；声明了角色级变换但无 `layers` → 单纹理按变换放置；有 `layers` → 逐层按各自（或继承）变换绘制。
- 坐标允许为负（角色可宽于 / 高于屏幕）；`scale` 以纹理原始像素为基准，故 140×133 的 face 层不会随 400×768 的 body 层被错误放大。

```json
{ "slot": "1", "actorId": "角色名", "appearanceId": "BODY__FACE",
  "x": 0.30, "y": 1.0, "scale": 1.0, "anchor": "bottom", "z": 5,
  "layers": [
    { "assetId": "BODY" },
    { "assetId": "FACE", "x": 0.42, "y": 0.72, "scale": 1.0, "anchor": "topleft" }
  ] }
```

**背景 transition（M7a 已交付，`fadethrough` 为本轮新增）**：写在 `content.scene.background.transition`，形如 `{ "type": "crossfade", "durationMs": 400 }`；也可写 `{ "type": "fadethrough", "durationMs": 500, "color": "#FFFFFF" }`（见 §13.9.6，该 500ms 示例匹配启动链 `autoDelayMs`，非 timed 节点可加大）。

- `transition.type`：`crossfade` 为新背景与旧背景交叉淡化；`fade` / `fadein` 为从底色淡入新背景；`fadethrough` 为旧图先淡出到 `color` 纯色、再从该纯色淡入新图，两段各占一半（`half = durationMs/2`，见 §13.9.6）；其它取值（含缺省）一律瞬切。
- `transition.durationMs` 是**绝对毫秒**，`<=0` 等同瞬切；过渡只影响背景绘制，不阻塞正文与输入。
- 背景 `assetId` 为空表示淡出到底色（底色由表现层清屏色提供），不加载纹理。
- 过渡只在**节点切换且 `assetId` 实际变化**时触发；同一节点内重复配置不重放。读档 / 回溯的恢复路径会重置淡入状态（§12.3），**不重放历史过渡**。

### 4.2 字体

字体由游戏包提供，路径由 `manifest.font` 指定（相对包根，例如样例包的 `font/sample_zh.ttf`）。字号由 `manifest.font_size` 指定，单位像素，默认 **30px**、允许 `12..72`；未声明或非数字按 `30`，越界钳到边界。字号取**提供字体的那个包**的配置；容器索引 `font` 存在时没有包级字号，回 `30`。同一字体句柄供壳层菜单、正文、名牌与选项共用，放大字号时需同步检查 `dialogue_box.line_height` 与 `nameplate.rect/text_rect`。框架不内置字体；容器索引 `font` → 第一个非空包的 `manifest.font` → 单包回退 `manifest.font` 三级全空时，壳层只画纯色并阻断进入游戏。

- **字体必须覆盖框架菜单文案的字符**（`source/shell/shell.h` 的 `kTitleItems` 及提示文字都是中文：`新游戏/设置/退出` 等）。缺字形时 `TTF_RenderUTF8_Blended` 画不出文字，但字体句柄非空，不会触发"无字体纯色"兜底，真机表现为「程序能开、菜单全空」。子集化时务必把菜单字符一起保留；`tests/test_font_coverage.cpp` 会校验样例包字体。
- 全量 CJK 字体约 10 MB，之前是 `.nro` 体积的主要来源；迁出后它只占游戏包体积。要压体积就做子集化（只保留剧本用到的字符），能降到 1–2 MB。
- 剧本文本必须是 **UTF-8**。

### 4.3 音频

Switch 后端（`source/platform/switch_backend.cpp`）通过 SDL_mixer 播放真实 BGM / SE / 语音（44100 Hz / 立体声 / 8 声道）；音频初始化失败时降级为静音，不中断游戏。

**契约、解析器与播放侧均已接通**：`source/presentation/content.h` 解析 `content.audio` 下的 `bgm` / `voice` / `seList`，`cue.h` 实现字中（at_char）、定时（after_ms）、立即（immediate）三种 SE 触发与快进补播策略，均有单测覆盖。

- `charIndex` 从 1 起表示「显示第几个字符时触发」；写 0 等价于 1（`content.h` 将 <=0 解析为 0）。
- **语音只支持 WAV**：`voice.assetId` 必须注册到 `manifest.assets`，框架不按目录猜路径。非 WAV 文件加载失败时静默跳过并写日志，不进入 Fatal；OGG 需先转 WAV。
- **音量复用 SE**：语音走专用通道，音量取 `settings.se_volume`（与 SE 同一设置项），不另设语音音量；`interrupt_previous` 为真时先打断上一条语音。
- **恢复静默**：只有正常推进时触发语音；读档 / 回溯的 `onAfterRestore()` 不重播历史语音。

音效同样建议 WAV（`Mix_LoadWAV` 只吃 WAV）。

### 4.4 文本编码

JSON 文件用 **UTF-8 无 BOM**。带 BOM 会让 `json::parse` 在部分实现下失败。换行用 `\n`（现有剧本用 `\N` 是转换器保留的原文标记，不是 JSON 转义）。

### 4.5 对话框布局 `manifest.dialogue_box`（本轮新增）

框架默认把正文画在画面上方（起点 `(70,96)`、行高 40）、**没有底框**。要让正文与半透明底框落到画面下方，在游戏包的 `manifest.json` 根声明一个可选的 `dialogue_box` 对象——它是**包级配置**（整包一套，无逐节点覆盖），不属于 `content`，`format_version` 保持 `1`。

复刻原作坐标的示例（直接复制的是下列**归一化数值**，它们已换算到框架的 1280×720；不是 1024×768 原作像素坐标）：

```json
{
  "format_version": 1,
  "title": "…",
  "entry": "script/story.graph.json",
  "dialogue_box": {
    "rect": [0.1220703125, 0.76171875, 0.74609375, 0.2213541667],
    "color": "rgb(18,26,74)",
    "opacity": 0.667,
    "text_rect": [0.14453125, 0.7890625, 0.724609375, 0.1940104167],
    "line_height": 35,
    "choice_lines": 2
  }
}
```

六个字段的含义与校验（详见 `docs/framework-game-contract.md` §2.3）：

| 字段 | 说明 |
| --- | --- |
| `rect` | `[x,y,w,h]`，`0..1` 归一化、相对 1280×720；每项须有限且落在 `0..1`，`w`/`h` 为正。必需；缺失或非法 → 整个 `dialogue_box` 视为未声明 |
| `color` | 填充色，`#RRGGBB` / `rgb(r,g,b)`；非法或缺失 → 框架固定深蓝 `(14,16,26)` |
| `opacity` | `0..1`，越界钳位；缺省 `1.0` |
| `text_rect` | 同 `rect` 校验的文字区。**缺失**时由 `rect` 内缩 24×16 像素推导；**声明了但非法** → 整个 `dialogue_box` 视为未声明 |
| `line_height` | 正文行高像素，整数 `8..96`；数值向零截断后钳到 `8..96`（如 `35.9`→`35`）；缺省 `40` |
| `choice_lines` | 有选项节点的正文行数，整数 `1..14`；数值向零截断后钳到 `1..14`（如 `2.9`→`2`）；缺省 `min(body_lines, 2)` |

运行时行为：

- 绘制顺序为 背景 → CG → 立绘 → **对话框填充** → 正文 → 选项，底框盖住立绘底部（符合原作）。
- **仅当当前节点 `dialogue.text` 非空时画框**；LOGO / 菜单等无正文的节点不出现底框。
- 正文起点为 `text_rect` 左上圆整坐标、行距为 `line_height`；页大小仍由 Stage 唯一提供，无需作者干预。
- `NeedChoice` 节点若走 **list 选项面板**，面板会移到正文上方（`text_y - 8 - 面板高`，钳在屏幕内），不遮挡正文；未配置 `dialogue_box` 时面板仍在画面底部。贴图菜单（`menuMap`）不受此影响。
- 映射后文字区宽或高为 0 时（如矩形太小、内缩后无剩余），整个 `dialogue_box` 禁用并回退旧布局。

**兼容（不声明即旧布局）**：未声明 `dialogue_box`，或 `rect` / `text_rect` 任一非法（非有限、越界、宽高非正），都视为整项未声明——正文回到 `(70,96)`、宽 1140、行高 40、14 行 / 选项 5 行的旧排版，已有游戏包逐像素不变，不 Fatal、无需改包。

**本轮不做**：逐节点开关 / 覆盖、贴图框资源字段（原作是纯色填充）。说话人姓名渲染见 §4.6。像素正确性需按 `docs/switch-verification-checklist.md` §7b 真机确认；host 单测只覆盖解析与几何换算。

### 4.6 说话人名牌 `dialogue_box.nameplate`（本轮新增）

在 §4.5 的 `dialogue_box` 内可再声明一个可选子对象 `nameplate`，让带 `content.dialogue.speaker` 的节点在对话框内部显示角色名。它同样是**包级配置**（整包一套、无逐节点覆盖），不属于 `content`，`format_version` 保持 `1`。**名牌就是正文首行**：与正文同字体、同颜色、同起点，不画独立底板；有有效名牌时框架自动把正文顺延一行，无需作者手动下移正文。

**正文首行示例**（`dialogue_box.text_rect` 起点同时是名牌与正文第一行位置；坐标是 0..1 归一化值、相对 1280×720，非原作实测，需真机调参）：

```json
{
  "dialogue_box": {
    "rect": [0.1220703125, 0.76171875, 0.74609375, 0.2213541667],
    "text_rect": [0.14453125, 0.7890625, 0.724609375, 0.1940104167],
    "line_height": 40,
    "nameplate": {
      "rect": [0.14453125, 0.7890625, 0.724609375, 0.0555555556],
      "text_rect": [0.14453125, 0.7890625, 0.724609375, 0.0555555556],
      "color": "rgb(18,26,74)",
      "opacity": 0.0,
      "text_color": "rgb(234,238,248)"
    }
  }
}
```

| 字段 | 类型 | 默认值 | 说明 |
| --- | --- | --- | --- |
| `rect` | `[x,y,w,h]` 归一化 0..1 | 无（必需） | 四项须有限、落在 `0..1`，`w`/`h` 为正；缺失或非法 → **只禁用名牌**，对话框与正文照常 |
| `text_rect` | `[x,y,w,h]` 归一化 0..1 | 从 `rect` 内缩推导：`(x+12, y+6, w-24, h-12)` 像素 | 同 `rect` 校验；**声明了但非法 → 只禁用名牌**（不走内缩）；映射后宽高非正也禁用 |
| `color` | string | 沿用 `dialogue_box.color` | `#RRGGBB` / `rgb(r,g,b)`；非法 / 缺失 → 继承父框色，不禁用 |
| `opacity` | number `0..1` | 沿用 `dialogue_box.opacity` | 越界钳位；缺省 / 非数字 / 非有限 → 继承父框透明度 |
| `text_color` | string | `{234,238,248}`（与正文同色） | 非法 / 缺失 → 回退正文色，不禁用；**当前渲染不使用**，名牌一律用正文颜色 |

行为与边界：

- **未配置 `nameplate` → 不显示名牌也不顺延正文**，现有包逐像素不变；`nameplate` 非法只禁用名牌，不影响对话框 / 正文 / 其它 manifest 字段（整包一套，无逐节点覆盖）。
- **名牌就是正文首行**：与正文共用字体 `mFont`（即 `manifest.font_size`）、颜色 `{234,238,248}`、起点 `dialogue_box.text_rect` 左上，不画独立底板。有有效名牌时名牌占首行、正文从下一行开始；`nameplate` 的 `rect` / `text_rect` / `color` / `opacity` / `text_color` 会解析但**不再参与绘制**，`rect` 仅作启用开关。
- **旁白节点（`dialogue.speaker` 为空）不画名牌**，正文回到首行起点逐像素不变；`Error` / `Ended` 节点也不画。
- 名牌绘制与正文顺延共用同一 gate `nameplateActive()`，不会出现"画了名牌却没给正文让行"的状态漂移。
- `NeedChoice` 列表面板按正文起点避让，作者无需手动处理名牌；名牌不再有独立矩形参与面板避让。
- **说话人字符串原样绘制**：保留 `【】` 与全角空格，不剥离 / 归一化 / 折行 / 裁剪，超长名字由包侧自行控制，框架不自动省略。
- **字形覆盖由包侧保证**：名牌文字直接用 `manifest.font` 指向的字体绘制，包侧必须覆盖所有会出现的说话人字符（含 `【】` 与全角空格）。设计阶段已用 TTF cmap 取证确认样例包字体覆盖 9 种说话人的 36/36 唯一字符；本轮**未新增字体覆盖单测**，避免把包侧具体取值硬编码进框架测试。
- 真机按 `docs/switch-verification-checklist.md` §7b.6 确认名牌落点、遮挡与 NeedChoice 面板关系；host 单测只覆盖解析与几何换算。

### 4.7 游戏内系统菜单 `manifest.system_menu`（本轮新增）

游戏途中按 **X** 打开 / 关闭框架覆盖式系统菜单，内含存档、读档、自动推进、设置、极速与故事线（故事线见 §4.8）。菜单由框架绘制、不推进剧本会话（选择「极速」时才推进，见下）；包侧只能在 `manifest.json` 根声明**菜单标题和条目文案 / 顺序**，不能塞游戏内容。它是**包级配置**，不属于 `content`，`format_version` 保持 `1`，不 Fatal。

```json
{
  "system_menu": {
    "title": "系统菜单",
    "items": [
      { "label": "存档", "action": "menu:save" },
      { "label": "读档", "action": "menu:load" },
      { "label": "自动推进", "action": "menu:auto" },
      { "label": "设置", "action": "menu:settings" },
      { "label": "极速", "action": "menu:skip" },
      { "label": "故事线", "action": "menu:storyline" }
    ]
  }
}
```

不声明 `system_menu` 时使用上述**默认六项**（标题 `"系统菜单"`，含极速与故事线）。`title` 可省略；`items[].label` 可省略 / 留空（回退为 action 的默认文案）。`items[].action` 必填，且**只能是框架白名单**：`menu:save` / `menu:load` / `menu:auto` / `menu:settings` / `menu:skip` / `menu:storyline`；其他值（例如剧本节点、鉴赏页等游戏内容动作）会被**静默跳过**，不会报错也不会进入菜单。`system_menu` 或 `items` 非对象 / 非数组、或过滤后一条有效项都不剩时，整体回默认六项。

按键与交互：

- **X**：游戏中打开主菜单；在任意子页逐层返回，最终关闭（即 X 是菜单开关）。**B**：返回上级页；**A**：确认当前条目；**↑/↓**：移动光标（设置页还可用 ←/→ 调整数值）。
- **存档 / 读档**：各列出 **3 个槽位**（0/1/2），显示每个槽位「空 / 已保存」；选中即存档或读档并关闭菜单。存档保存的是**当前游戏现场而非菜单节点**，读档沿用既有恢复路径（回标题 / 重开会话）。
- **设置**：就在菜单里调整文字速度、BGM 音量、SE 音量、自动推进四项，**实时生效并即时写入设置后端**，重启游戏后仍保留；按 B 返回主菜单。
- **自动推进**：选择该条目就地翻转开关（即时生效、同时持久化），不需要进设置页。
- **极速**：按 X → 选「极速」→ 自动逐节点推进到下一个 `NeedChoice`（无选择支则推进到 `Ended`），落点后立即停，不会自动翻页；单次最多 64 节点，到上限停在当前节点且不报错。中间节点**静默**：不触发逐节点 SE / 语音 / 行 cue / BGM 切换，只累计核心历史（与手动推进一致）；落点文本全显，BGM 按最终 presentation 快照重设一次。包侧不需要为极速写任何剧本或 `content` 字段。
- **菜单打开期间冻结自动翻页**：`ReadingPace` 计时清零并冻结，timed 节点也不推进；关闭菜单时才恢复，避免刚关菜单就立刻翻页。菜单期间屏蔽游戏推进 / 跳过 / 选项输入。

与游戏内容无关：白名单只有上述六个框架系统能力，包侧**不得**借 `system_menu` 声明剧情、鉴赏、制作人员等游戏内容；那些仍由包内剧本与 `content` 自行实现。真机验收按 `docs/switch-verification-checklist.md` §7c，契约详见 `docs/framework-game-contract.md` §2.4。

### 4.8 故事线 `manifest.storyline`（本轮新增）

故事线是**只读**的剧情分支图：按 X 打开系统菜单 → 选第 6 项「故事线」（`menu:storyline`）→ A 进入覆盖层；A / B / X 均返回主菜单页。图中只显示包侧显式列出的**关键节点白名单**及其连线：已读节点高亮并带「已读」文字标识，未读节点暗色并带「未读」文字标识（不只靠颜色区分）；是否读过由 `GlobalState.read_nodes` 中**精确 `node_id`** 决定，重启游戏后仍保留。节点**不可点击、不可跳转、不发出任何 system action**，也不使用快照回溯；覆盖层打开期间冻结自动翻页。未配置 / 非法配置时覆盖层显示「（未配置故事线）」，不崩溃；`format_version` 仍为 `1`，整包一套，不属于 `content`。

```json
{
  "storyline": {
    "title": "故事线",
    "nodes": [
      { "id": "_START", "label": "序章", "x": 0.08, "y": 0.10, "w": 0.12, "h": 0.09 },
      { "id": "STITLE", "label": "分歧点", "x": 0.38, "y": 0.10, "w": 0.12, "h": 0.09 },
      { "id": "TITLE_NEW_GAME", "label": "新游戏", "x": 0.68, "y": 0.03, "w": 0.12, "h": 0.09 },
      { "id": "TITLE_LOAD", "label": "读档", "x": 0.68, "y": 0.14, "w": 0.12, "h": 0.09 },
      { "id": "TITLE_OMAKE", "label": "附加", "x": 0.68, "y": 0.25, "w": 0.12, "h": 0.09 },
      { "id": "TITLE_SETUP", "label": "设定", "x": 0.68, "y": 0.36, "w": 0.12, "h": 0.09 },
      { "id": "TITLE_EXIT", "label": "退出", "x": 0.68, "y": 0.47, "w": 0.12, "h": 0.09 }
    ],
    "links": [
      { "from": "_START", "to": "STITLE" },
      { "from": "STITLE", "to": "TITLE_NEW_GAME" },
      { "from": "STITLE", "to": "TITLE_LOAD" },
      { "from": "STITLE", "to": "TITLE_OMAKE" },
      { "from": "STITLE", "to": "TITLE_SETUP" },
      { "from": "STITLE", "to": "TITLE_EXIT" }
    ]
  }
}
```

配置要点：`nodes[].id` 必须与 `story.graph.json` 的节点 id 完全一致（拼错永远不会被点亮）；`x/y/w/h` 为 `0..1` 归一化坐标（相对 1280×720），`label` 空串回退为 `id`；`links[].from/to` 引用未在 `nodes[]` 中声明的节点时该连线被忽略。包侧应只列**关键节点**而非全部剧情节点：当前序章剧本图有 **1587 个节点**，但真正的分支点只有 **1 处**（`STITLE` 的 5 条路线入口），因此白名单只放入口 / 分歧 / 路线起点等少量节点，一屏可完整呈现。真机按 `docs/switch-verification-checklist.md` §7d 验收；契约详见 `docs/framework-game-contract.md` §2.5。

---

## 5. 校验与调试

### 5.1 剧本校验（提交前必跑）

校验器只链接加载器和校验器，不碰表现层，所以任何平台都能编。

⚠️ **当前状态（2026-12-04 11:56 实测）**：`tools/graph_check/` 目录**已从仓库移除**，`tests/CMakeLists.txt` 里也没有 graph_check target。仓库里只剩一个编好的 `tests/build/graph_check.exe`，可以直接跑：

```bash
./tests/build/graph_check.exe gamepack_sd/game_dev/packs/demo/script/story.graph.json
```

它是用旧版加载器编的，但校验规则与当前一致（实测 **0 errors / 237 warnings**）。要重建校验器，需要先把 `tools/graph_check/main.cpp` 和对应 CMake 配置加回来；下面是当时的构建方式，供恢复时参考。

**CMake（恢复源码后可用）**

```bash
cmake -S tools/graph_check -B tools/graph_check/build -G Ninja
cmake --build tools/graph_check/build
./tools/graph_check/build/graph_check gamepack_sd/game_dev/packs/demo/script/story.graph.json
```

> Windows 下如果 CMake 报 `RC Pass 1 ... no such file or directory`，是 `rc.exe` / `mt.exe` 没被找到，
> 显式指定即可：`-DCMAKE_RC_COMPILER="<SDK>/bin/<ver>/x64/rc.exe" -DCMAKE_MT="<SDK>/bin/<ver>/x64/mt.exe"`。
> 最省事的做法还是从 "x64 Native Tools Command Prompt" 里跑，环境变量一次到位。

**手工编译（Windows / MSVC，实测可跑）**

```bash
# 注意：在 Git Bash 里必须用 - 前缀而不是 / 前缀，否则 /I 会被当成盘符路径转掉
cl -nologo -std:c++14 -EHs-c- -GR- -utf-8 -O2 -MD \
   -Isource -Isource/core -Iinclude \
   -Fo"build/" -Fe"build/graph_check.exe" \
   tools/graph_check/main.cpp source/core/state.cpp source/core/diag.cpp \
   source/core/guard.cpp source/core/graph.cpp source/core/validator.cpp \
   -link -SUBSYSTEM:CONSOLE
```

**手工编译（主机 g++ / clang++）**

```bash
g++ -std=c++11 -fno-exceptions -fno-rtti \
    -Isource/core -Iinclude \
    tools/graph_check/main.cpp source/core/state.cpp source/core/diag.cpp \
    source/core/guard.cpp source/core/graph.cpp source/core/validator.cpp \
    -o graph_check
```

> 注意 include 路径是 `-Isource/core`，不是 `-Isource`——头文件是以 `#include "graph.h"` 这种平铺方式引用的。
> 也不要图省事写 `source/core/*.cpp`，那会把 `machine.cpp` / `manager.cpp` 一起拉进来（能用，但没必要）。

**输出示例（2026-12-04 02:20 实测）**

```
LoadGraph: Ok
version=3.1 nodes=205 edges=578 endings=20 vars=120 guards=359
[WARN] UNREACHABLE_NODE subject=D2_G06 detail=
...
[WARN] ENTRY_NODE_CYCLE subject=e_noexit_OMAKE detail=OMAKE
...
Validation: errors=0 warnings=88
```

当前 88 条告警的构成：`LOCKED_WITHOUT_HINT` 33、`DUPLICATE_EDGE` 26、`DUPLICATE_CHOICE_LABEL` 14、`ENTRY_NODE_CYCLE` 8、`UNREACHABLE_NODE` 7。

退出码：`0` 通过 / `2` 文件打不开 / `3` 加载失败 / `4` 有 ERROR。

校验器产出的码分两级：

**阻断级（ERROR）** —— 必须修：

| 码 | 含义 |
| --- | --- |
| `MISSING_ENTRY_NODE` | `entry_node_id` 不存在 |
| `INVALID_FALLBACK_TARGET` | 节点兜底目标不存在 |
| `INVALID_GLOBAL_FALLBACK_TARGET` | 图级兜底目标不存在 |
| `INVALID_EDGE_SOURCE` / `INVALID_EDGE_TARGET` | 边连到不存在的节点 |
| `CHOICE_MISSING_LABEL` | choice 边没有文案 |
| `DEAD_END_NON_TERMINAL` | 非终结节点既无出边也无兜底 |
| `UNDECLARED_SYMBOL` | 引用了声明表之外的键 |
| `INVALID_STATE_REF` | 命名空间非法（只能是 flag/var/collection/context） |
| `INVALID_GUARD_KIND` | 条件类型非法 |
| `INVALID_EFFECT_OP` | 效果操作非法 |
| `VERSION_MISMATCH` | 版本号不是 `"3.1"` |
| `MULTIPLE_UNCONDITIONAL_AUTO` | 节点上没有 choice 边，却有多条恒真 `auto` 边 ⇒ 只有第一条生效，其余永远走不到 |

**告警级（WARNING）** —— 建议修：

| 码 | 含义 |
| --- | --- |
| `UNREACHABLE_NODE` | 从入口不可达（多半是废弃内容） |
| `ROUTER_WITHOUT_FALLBACK` | router 没有无条件出边，且没有兜底 |
| `MULTIPLE_UNCONDITIONAL_AUTO` | 同码但**节点有 choice 边**：会先挂起等选择，auto 扇出只是冗余死边 |
| `DUPLICATE_CHOICE_LABEL` | 同一节点上有两条同名选项，菜单会出现重复条目 |
| `DUPLICATE_EDGE` | 两条边同源同目标同模式同优先级，且条件与效果完全一致 |
| `LOCKED_WITHOUT_HINT` | 可能被锁住的选项没有写 `locked_hint` |
| `ENTRY_NODE_CYCLE` | 有边指向 `entry_node_id`，运行中回到起点 ⇒ 流程重开 |

> `MULTIPLE_UNCONDITIONAL_AUTO` 会按"这些边是否真的参与决策"自动分级：
> 没有 choice 边就是阻断级（路由真的错了），有 choice 边就降为告警（只是冗余）。
> 所以同一个码可能同时出现在两张表里。

校验器是纯函数，只读图、不改图、不改条件树；`GuardCount()` 与各节点/边的字段在校验前后完全一致（有单测固定这一点）。

### 5.2 运行时诊断

核心通过 `DiagnosticBus` 发五类事件，表现层和调试工具可以订阅：

- `node_entered` —— 进入节点
- `transition_taken` —— 消费了一条边
- `guard_evaluated` —— 条件求值
- `fallback_or_circuit_break` —— 兜底/熔断/结构性失败（看 `reason` 区分）
- `rewind_applied` —— 回溯生效

排查"为什么走到这个结局"时，把 `transition_taken` 的序列打出来最直接。

### 5.3 七类结构缺陷：五类已自动化，两类仍需人工

下面七类问题全部来自真实剧本的实测。①②③④⑦ 现在由校验器自动报出（码见 §5.1），⑤ 的"是否可达"也自动报、但"要不要保留"仍需人判断，⑥ 纯靠人工。

---

**① 一个节点挂多条无条件 `auto` 边 → 只有第一条生效，其余静默死掉**

`[MULTIPLE_UNCONDITIONAL_AUTO]`，按严重度自动分两级：

| 情形 | 级别 | 后果 |
| --- | --- | --- |
| 节点**没有** choice 边 | **ERROR** | auto 直接决定去向，除声明最早的一条外全部永远走不到 ⇒ 路由真的错了 |
| 节点**有** choice 边 | WARNING | 会先挂起等玩家选择，auto 扇出只在全部选项都不可见时才触发 ⇒ 冗余死边 |

> **当前剧本已不再触发这条**（转换器在 2026-12-04 02:12 的版本里把无条件扇出改成了带 `guard` 的边，条件数从 187 涨到 359）。
> 但上一版曾有 **112 个节点**中招（88 ERROR + 24 WARNING），`D2_G00` 一条节点上就有 8 条 `guard=null` 的 `e_goto_*` 边、`D1_J07B` 是 `kept=e_goto_D1_J07B_1382 dead=4`。检查本身保留，防止回退。

> 一个非 terminal 节点最多只能有 **1 条**无条件 `auto` 边。多条分支请用 `guard` 区分，或者插一个 `router` 节点。

---

**② 完全重复的边**

`[DUPLICATE_EDGE]`（告警）。当前 **26 条**：同 source、同 target、同 mode、同 priority，且条件与效果也完全一致。例如 `D2_G00 → D2_J01` 出现两次、`GOOD_01 → GOOD_02` 出现两次。

功能上无害（先声明的胜出），但会虚增边数、拖慢加载，并让"为什么走这条"难以追查。`detail` 里给的是被保留的那条边的 id，直接删掉 `subject` 指向的那条即可。

---

**③ 同一个选项被拆成两条 `choice` 边 → 菜单里出现两条一模一样的选项**

`[DUPLICATE_CHOICE_LABEL]`（告警）。当前 **7 个节点、14 组重复文案**，合计 16 条多余选项：

| 节点 | 选项数 | 重复组 | 重复文案 |
| --- | --- | --- | --- |
| `D2_G00` | 8 | 4 | `寻找筱原惠`×2、`寻找伊吹凉子`×2、`寻找名波奈奈子`×2、`回家`×2 |
| `D3_G01` | 8 | 3 | `寻找筱原惠`×2、`寻找伊吹凉子`×2、`寻找名波奈奈子`×**3** |
| `D4_G00` / `D4_G01` | 4 | 2 | `跟在村越后面`×2、`無視して教室へ向かう`×2 |
| `D3_J01` | 4 | 1 | `施加催眠术`×**3** |
| `D5_ASA_M1` / `D5_ASA_M2` | 6 | 1 | `篠原恵が……`×2 |

成因：转换器把"一个选项 + 分支后果"编码成了"两条文案相同的选项边"，各挂一个互补的 `guard`（`V023 eq 0` / `V023 eq 1`）。

**正确写法是一个选项一条边，分支交给下游 router**：

```
D2_G00 --choice "寻找筱原惠"--> D2_G01_route (router)
                                  ├─ cond V023==1 --> D2_G02
                                  └─ cond V023==0 --> D2_G01
```

> 之所以只报告警而不是错误：**"故意同名、去向不同"是合法设计**（视觉小说里常见）。校验器只负责提醒，最终由作者确认是有意为之还是转换器拆坏了。

---

**④ `guard` 当 `visibility_guard` 用，且 `locked_hint` 是空串**

`[LOCKED_WITHOUT_HINT]`（告警），当前 **33 条**。全图 83 条 `choice` 边里，`visibility_guard` 使用数 = **0**，其中 33 条挂了 `guard` 而 `locked_hint` 全是空串。结果：玩家看到一排点不动的选项，**且没有任何文字解释为什么点不动**。

- 不想让玩家看见 → 用 `visibility_guard`
- 想显示但锁住 → 用 `guard`，**必须同时写 `locked_hint`**

---

**⑤ 孤儿节点（可达性已自动化，去留需人工）**

`[UNREACHABLE_NODE]`（告警）。当前 7 个节点从入口完全不可达，且都没有任何入边：

```
D2_G06  D2_G07  D4_J11&12  EXTRA  GOOD_01&02  STAFF_ROLL  STITLE
```

其中 `D4_J11&12` / `GOOD_01&02` 的命名带 `&`，而 `D4_J11`、`D4_J12`、`GOOD_01`、`GOOD_02` 也都存在且**都被正常引用**——这是转换器把"合并块"和"拆分块"同时吐出来了，合并块是残留。

`EXTRA` / `STITLE` / `STAFF_ROLL` 是典型的需要从标题界面进入的内容，但框架只有一个入口 `entry_node_id`，它们现在等于死内容。

> 校验器只报"不可达"，**不会替你决定删还是接回**。删掉会丢内容，接回需要先定入口规则（比如支持多入口或加一个标题菜单节点）。

---

**⑥ 每个 `presentation` 节点的选项数（纯人工）**

当前剧本是 2 选项 ×18 节点、4 选项 ×4 节点、5 选项 ×3 节点。**单节点超过 4 个选项时**要确认是不是又把多轮对话压平到一屏了——这是 §3.1 节点粒度问题的直接症状，校验器无法判断"4 个选项"到底是设计还是转换事故。

---

**⑦ 指回入口节点的边 → 流程重开，走不到结局**

`[ENTRY_NODE_CYCLE]`（告警），当前 **8 条**，全部来自转换器的 `NO_EXIT_REWIRED` 兜底：

```
D2_G05  D3_ASA2  D5_RYOU_TUNAGI  EXTRA  LOGO  OMAKE  STAFF_ROLL  STITLE   →  SMAIN
```

后果是实打实的：入口 `SMAIN` 只有一条恒真出边到 `PROL_A`，所以任何走到这 8 个节点之一的路径都会**从头开始**。实测自动播放（三种选项策略）全部在 10~11 步内撞环：

```
# 环 1
SMAIN → PROL_A → D1_ASA1 → D1_G00 → D1_G01 → D1_G02 → D1_J03 → D1_J05
      → D2_G00 → D2_G03 → OMAKE → SMAIN ↺

# 环 2
D2_G00 → D2_J01 → D2_G00 ↺
```

其中 `OMAKE`、`LOGO`、`_START` 的 `content` 里 `lines` 都是 **0 条**——它们是空壳节点，唯一的出口就是那条回边。

> 为什么只告警不报错：静态上无法断言"一定走不到结局"，别的分支可能通向 20 个 terminal 之一。
> 但**只要实际游玩撞上就是死局**，所以看到这条告警应当按阻断级处理。

**校验器不会替你改数据。** 让流程能收尾的最小改动是把这 8 条回边改指到一个 `terminal` 节点（例如新增 `T_SYSTEM_END`），而不是指回入口。

---

### 5.4 启动时的包检查（pack validation）

框架在启动扫描阶段对每个游戏包做一次**文件存在性**检查，在进入游戏时执行图结构校验（码表见 §5.1）。分级固定：

| 级别 | 码 | 条件 | 后果 |
| --- | --- | --- | --- |
| Error（阻断） | `PACK_ENTRY_UNREADABLE` | `manifest.entry` 指向的文件读不到 | 包不可玩：多包混合时该包标 `[!]` 且选中后被拦截；仅单包或全部包都坏时启动即 Fatal |
| Error（阻断） | `PACK_NO_FONT` | 三级字体回退（索引 `font` → 第一个非空包的 `manifest.font` → 单包回退）全空，或选中的字体 `loadFont` 失败 | 启动即 Fatal（框架在选完字体后统一判定，不是进游戏才报） |
| Warning（只日志） | `PACK_FONT_UNREADABLE` | `manifest.font` 非空但文件读不到；其他包或索引字体可能兜底 | 仅日志计数，不阻断 |
| Warning（只日志） | `PACK_ASSET_UNREADABLE` | `manifest.assets` 中某路径读不到 | 仅日志计数，不阻断 |

图校验（`ValidateGraph`）在**进入游戏时**执行：error 进 Fatal，warning 只日志计数。资源路径经注入的 resolver 解析——带 scheme 的绝对 URI（`sdmc:` / `romfs:`）原样使用，相对路径按包根拼接；`format_version` 保持 `1`，旧包缺字段按未声明处理，不报错。

**玩家/作者看到什么**：

- 坏包（含 Error）在包选择列表显示为 `[!] <标题>`，且**不能进入**；单包坏或多包全坏则启动即进 Fatal 屏。
- Fatal 屏按 `[E] CODE subject` 逐行列出阻断原因（最多 5 条，超出补一行“其余 N 条详见日志”），不再只有一句笼统错误。
- warning **不进屏幕**：只在 `sdmc:/game_dev.log` 汇总为 `V1 warnings=N` 一条，屏幕不会刷屏告警。真机若不读日志，就完全看不到告警计数。

**已知限制（如实记录）**：

1. **无 TTF 时游戏与壳层菜单不可读，但 Fatal 屏可读**：三级字体全空时仍阻断进入游戏，壳层菜单只画背景/纯色；Fatal 屏不再黑屏，而是用内置 5x7 ASCII 点阵显示归一化诊断码与失败路径（中文文案映射为 `E01`–`E08` 等英文码，非 ASCII 字节显示为 `?`）。内置点阵只服务 Fatal 屏，不进入游戏文本渲染，也没有内置 TTF。
2. **`assetId` 写错不会被校验**：框架核心不解析 `content`，无法判断 `scene.background.assetId` 之类是否写错（如写成 `bg_title` 而框架消费 `title_bg`）；只能检查 manifest 中声明的路径是否存在。这与 §3 的不透明透传契约一致。
3. **图 error 只在进游戏时拦截**：受启动性能约束，包选择菜单不会预告图结构错误；玩家点进游戏才看到 Fatal。
4. **warning 真机不可见**：按分级策略只写日志；不看 `game_dev.log` 就看不到告警计数。
5. **资源缺失不阻断**：框架无法区分必需/可选资源，一律告警；因此“资源缺失导致画面元素不出现”仍可能发生，需作者查看日志定位。

---

## 6. 性能与规模约束

历史实测快照（原始版剧本，694 节点 / 1057 边 / 20 结局 / 7.84 MB / 2.9 万行台词；纯框架拆出后实际包体以当前文件为准）：

| 环节 | 实测 / 现状 | 风险 |
| --- | --- | --- |
| 加载 + 校验 | PC（MSVC `-O2`）**0.50 s** | Switch 单核性能约为桌面 1/4~1/6，预计 **2–3 s**；目前是同步加载，会黑屏这段时间 |
| **内存峰值** | PC x64 实测 **23.6 MB**（进程基线 7.9 + 文件文本 8.2 + Graph 7.4） | 已改成逐元素切片解析，不再为整份剧本建 DOM（改前是 **58.4 MB**）。剩下的主要开销就是整份文本常驻，要再降需要 mmap |
| 加载后常驻 | **15.5 MB**，其中 `content_raw` 合计 **5.1 MB** | `content_raw` 是 Graph 里最大的一块；懒加载可再省 5 MB，但会引入随机读 |
| 单步推进 | `State` 全量深拷贝 ×3（`ApplyAll` / 赋值 / `StepResult`） | 拷贝量随 `history` 线性增长 ⇒ 整场 **O(n²)** |
| 单节点挂起 | `content_raw` 整串拷贝 | 当前最大节点 1389 行，一次挂起会拷约 170 KB |

**内存是怎么降下来的**（`source/core/graph.cpp` 的 `LoadGraph`）：

原来的写法是 `json::parse(整份文本)` 建一棵完整 DOM，再从中取字段。8 MB 级的 JSON 建出来的 DOM 要占 26 MB，而它只活到 `LoadGraph` 返回就销毁——峰值全被它撑起来了。

现在改成"定位 + 切片"：先用一个只认括号/引号/转义的小扫描器在原文上定位 `nodes` / `edges` / `endings` 三个数组，再对**每个元素**单独调用 `json::parse`，解析完立即释放。单元素的 DOM 只有几十 KB，所以峰值里那 26 MB 直接消失了。语义完全没变——每个元素仍然交给 nlohmann 解析，所有字段校验规则一行没动；实测新旧实现在真实剧本上的输出**逐字节一致**（当时 825 节点的 `content_raw`、1181 条边的 guard 树、20 条结局规则全同）。

**写剧本时的取舍**：
- 节点越碎，存档/回溯越精确，但节点数、边数、`State` 拷贝次数同步上涨
- 节点越大，加载和内存越省，但回溯粒度变粗

按当前 205 节点的规模还没问题；**超过 1000 节点前**应该先处理 `State` 拷贝（例如把 `history` 改成持久化链或增量快照），否则单步耗时会随游玩时长明显劣化。

---

## 7. 常见坑清单

1. **`set_flag` 写 `0/1`** —— 必须是 `true/false`，否则 `TypeMismatch`
2. **`add_var` 作用在字符串变量上** —— `TypeMismatch`，且不会静默置 0
3. **条件里数字比字符串** —— 恒 `false`，不报错，静默走错分支
4. **`terminal` 不写 `ending_id` 且没有规则命中** —— 结局 id 是空串，不报错
5. **`router` 没有无条件出边** —— 运行时可能无路可走，只能兜底
6. **用 `guard` 代替 `visibility_guard`** —— 玩家会看到一排点不动的灰选项；而且 `locked_hint` 必须一起写，否则连原因都不显示
7. **`content` 里塞了核心该知道的东西** —— 核心完全不解析 `content`，任何剧情逻辑都必须表达成节点/边/条件/效果
8. **剧本 JSON 带 BOM** —— 解析失败
9. **改 `source/core/` 里加剧情相关的名字** —— 违反分层，核心必须对内容一无所知
10. **一个选项拆成两条 `choice` 边** —— 菜单里出现两条同文案选项。**一个选项只能一条边**，分支交给下游 router → `DUPLICATE_CHOICE_LABEL`
11. **一个节点挂多条无条件 `auto` 边** —— 只有声明最早的一条生效，其余静默死掉 → `MULTIPLE_UNCONDITIONAL_AUTO`（无 choice 边时是 ERROR）
12. **完全重复的边** —— 功能无害但虚增规模、拖慢加载 → `DUPLICATE_EDGE`
13. **孤儿节点** —— 没有入边、从入口不可达；转换器合并块/拆分块同时保留是典型来源 → `UNREACHABLE_NODE`
14. **锁定的选项不写 `locked_hint`** —— 玩家看到点不动的灰条却不知为何 → `LOCKED_WITHOUT_HINT`
15. **有边指回 `entry_node_id`** —— 流程会从头重开，永远走不到结局 → `ENTRY_NODE_CYCLE`（§5.3 ⑦）

---

## 8. 从零做一个新游戏的步骤

1. **定结构**：画节点图（场景块 / 选项点 / 结局），标出所有需要记录的变量
2. **写声明表**：把所有 flag / var / collection 先声明好，给出合理默认值
3. **写节点**：每个 `presentation` 填 `content`，每个 `terminal` 填 `ending_id`
4. **连边**：选项用 `mode: "choice"` + `label`，条件分流用 `mode: "auto"` + `guard`
5. **配兜底**：每个 `presentation` 给 `fallback_target_id`，图级再配一个。**兜底目标绝不能是入口节点**
6. **跑校验**：`graph_check`，ERROR 清零，WARNING 逐条判断（§5.1 有完整码表）；只剩 §5.3 的 ⑤⑥ 需要人工拍板
7. **补表现层**：仓库里已有一份最小实现 `source/vnview.*` 可以照抄或直接扩展——它演示了三个 API 的正确调用顺序、`content_raw` 的解析方式、以及 `selectable` / `locked_hint` 的渲染
8. **编译**：双击 `build.bat`，产出 `game_dev.nro`（全量约 24 秒）。M1 起游戏数据在仓库外，`romfs/` 只剩 `.gitkeep`，所以 `.nro` 不含剧本/字体；剧本或资源内容变化后必须 `make clean && make`，增量 make 会打包旧数据
   - **必须走 devkitPro 自己的 MSYS2 shell**，不要在本机 Git Bash / cmd 里直接 `make`。`build.bat` 就是 `"F:\devkitPro\usr\bin\bash.exe" -lc "cd /f/ai/game_dev && make"`，只有在这个 shell 里 `DEVKITPRO=/opt/devkitpro` 才是有效挂载点
   - 在外部 shell 里直接 `make` 会踩两个坑：① `base_tools` 用 `sed 's/^\([a-zA-Z]\):/\/\1/'` 从 `DEVKITPRO` 推导 `DEVKITPATH`，本机 MSYS2 的 `sed` 会吃掉 `\/` 转义导致 `DEVKITPATH` 变成空串，于是 `portlibs` 头文件和编译器路径全丢；② make 不把 `TMP`/`TEMP`/`TMPDIR` 传给子进程，gcc 退回 `C:\WINDOWS` 建临时文件并报 `Cannot create temporary file in C:\WINDOWS\`
9. **实机验证**：`.nro` 拷到 SD 卡，通过 hbmenu 启动（**按住 R 点开已装游戏**的方式进入，否则 HID 权限不完整）。M1 时的默认包会在 manifest 加载处停止（`sdmc:/game_dev.log` 里为 `G2 MANIFEST_FAIL`）；M4 起真实包由 `packs/index.json` 挂载，M5 的音频实机步骤见 §14。

---

## 9. 核心对外的三个 API

表现层只需要这三个入口，其它都是内部实现：

```cpp
// 从当前节点推进，直到挂起或结算
StepResult StepUntilSuspendOrEnd(Session &session);

// 玩家读完当前台词/场景块后推进（仅 NeedAdvance 挂起态合法）
StepResult SubmitAdvance(Session &session);

// 玩家点了某个选项（仅 NeedChoice 挂起态合法）
StepResult SubmitPlayerChoice(Session &session, const std::string &edge_id);
```

`StepResult::kind` 四种：`NeedAdvance` / `NeedChoice` / `Ended` / `Error`。

⚠️ 返回 `Error` 时**会话不会被自动修复**，但也不会被标记成已结束——同一节点可以重试（`entry_effects` 不会重放）。要放弃就重建 `Session`。

**一个最小可用的调用循环**（摘自 `source/vnview.cpp`）：

```cpp
// 进游戏时推进一次
StepResult step = StepUntilSuspendOrEnd(session);

// 玩家按 A
if (step.kind == StepResult::Kind::NeedAdvance) {
    step = SubmitAdvance(session);
} else if (step.kind == StepResult::Kind::NeedChoice) {
    // 只能用 step.choices 里给出的 edge_id；selectable 为 false 的不能提交
    step = SubmitPlayerChoice(session, step.choices[picked].edge_id);
}
```

`step.choices` 的每一项带 `edge_id` / `label` / `locked_hint` / `selectable`，表现层不需要自己判断条件——核心已经算好了。

---

## 10. 样例资源包（`examples/sample_gamepack/`）

这是仓库内**自包含的极简合规游戏包**，核心用途是反复验证“框架是否仍按契约工作”（host 冒烟测试 + 实机打包）；其目录结构也可作为新作者的最小包结构参考。它**不是游戏内容，也不含可玩的剧本**。真实剧本、图片、字体与音频由其他项目提供：外部转换器在 `H:/code/rea/smjre/`，SD 卡部署副本为 `gamepack_sd/game_dev/`（可从外部素材重建，见真机清单附 B）；本仓库只维护框架与这份 fixture。

任何改动若破坏了 manifest schema、资源解析或状态机契约，样例包冒烟应立即失败——这是它的存在意义。

### 10.1 包内目录

```
examples/sample_gamepack/
├── manifest.json              title=sample, format_version=1, framework_min=3.1.0
│                              entry=script/story.graph.json, font=font/sample_zh.ttf
│                              bg_dir=gfx/bg/, audio_dir=audio/, assets 映射三类资源
├── script/story.graph.json    极小 v3.1 剧本图（5 节点 / 6 边）
├── font/sample.otf            ASCII 子集（U+0020-007E），仅作子集化示例，不用于菜单
├── font/sample_zh.ttf         菜单字体：Noto Sans SC 静态化，覆盖中文 shell 文案，附 OFL.txt 许可
├── gfx/bg/sample_bg.png       64x36 纯色占位背景
└── audio/
    ├── bgm_sample.wav         0.2 s / 8-bit / 单声道
    └── se_click.wav           0.05 s / 8-bit / 单声道
```

字体与占位资源均为再生成所得（见包内 `README.md`），无新增第三方素材版权负担。

### 10.2 覆盖的流程

- **加载契约**：`LoadGamePack` 读 `manifest.json`；`LoadGraphFromPack` 读 `entry` 指向的剧本图；`ResolveAsset` 按 `assets` 映射定位背景与音频。
- **完整状态机流程**：入口 `presentation`（逐句推进）→ `auto` 边 → `presentation` 选项点（一个可选、一个被 `guard` 锁住并带 `locked_hint`、一个被 `visibility_guard` 隐藏）→ `router`（带 `guard` 的 `auto` 边）→ `presentation` → `terminal`，结算唯一结局 `END_SAMPLE`。`effects` 覆盖 `set_flag` / `add_item`。
- **数据侧声明**：`content` 里声明了 v3.1 的 `dialogue` / `scene` / `audio` / `media` / `interaction` / `systemFlags` 六块，用于验证解析器能识别这些字段。

### 10.3 边界（M1）

**M1 阶段不真正渲染 scene、也不播放音频。** 解析器能识别上述字段、`cue.h` 的调度也有单测，但表现层并未把 `content.scene` 接到绘制、也没有把 `content.audio` 接到 SDL_mixer：`playSe` 一类调用仍只打日志。样例包验证的是**契约与流程闭环**，不是画面与声音效果。真正的渲染与发声属于后续里程碑，与真实剧本数据一起到位。

### 10.4 验证命令

```bash
# host 冒烟验证（仓库根目录，需先导出 MSVC INCLUDE/LIB）
cmake --build tests/build -j 4 && ./tests/build/core_tests.exe
# Switch 样例包打包（devkitPro MSYS2 shell）
make clean && make ROMFS=examples/sample_gamepack
```

`ROMFS` 是命令行覆盖，只影响本次构建；`romfs/` 始终只有 `.gitkeep`，打包后 `git status --short romfs` 应保持为空。样例包内容变化后必须 `make clean && make`，增量 make 会打包旧数据。恢复默认产物用 `make clean && make`。

## 11. 表现层边界（M2）

M2 把表现层拆成一条可单测的边界：`source/presentation/stage.h` 的 `presentation::Stage` 平台无关，`source/vnview.h` / `source/vnview.cpp` 退化为薄适配器。

### 11.1 职责划分

- **Stage（平台无关）**：持有核心推进结果与视图状态——分页、折行、选项索引与选择、cue 调度、终态与错误判定。它只解释 `content`：按 `dialogue.text` 折行、按 `audio.seList` 装载 cue。文本测宽与音效播放通过 `MeasureTextFn` / `PlaySeFn` 回调注入，因此不依赖字体或音频后端，可在 host 单测里用固定字宽驱动。
- **VnView（平台相关）**：构造 Stage 时注入 `TTF_SizeUTF8` 测宽回调与 `playSe` 日志回调；`update` 只把 Switch 按键映射为 `StageInput`（终态 A → `Dismiss`，非终态 B → `SkipToEnd`，选项上下 → `ChoiceUp` / `ChoiceDown`，A → `Advance`）；`render` 只读取 Stage 的 const 视图作 SDL 绘制。布局数值 `kTextW=1140` / `kBodyLines=14` / `kChoiceBodyLines=5` 由 VnView 作为 `StageLayout` 传入。
- **Graph 所有权**：`main` 经 `LoadGraphFromPack` 加载图，再传给 `VnView::load(const Graph&)`；`Graph` 是 `main` 的局部对象，生命周期必须覆盖 `VnView` / Stage（Stage 只持有裸指针）。VnView 不再读取剧本文件、不再重复 `LoadGraph`。

### 11.2 边界约束

- `source/presentation/` 零平台头：不得 include SDL / libnx / `switch.h` / `assets.h`。可用 `grep -rn '#include.*SDL\|#include.*switch.h\|#include.*libnx\|#include.*assets.h' source/presentation/ || echo CLEAN` 验证，预期输出 `CLEAN`。
- SE 仍只由日志回调打印，不发声；`content.scene` / `content.audio` 的真正渲染与播放属于 M3，与真实剧本资源一起到位。

### 11.3 Stage 单测跑法

`tests/test_stage.cpp` 由 `tests/test_main.cpp` 直接 `#include`，不新增 CMake target。host 验证需显式导出 MSVC 环境变量（vcvars 不继承）：

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

预期 140 个用例、0 失败。其中 `stage_*` 系列覆盖折行/分页、选项锁定、终态 `Dismiss`、错误态与 cue 触发；样例包用例还验证 `LoadGraphFromPack` 与 Stage 的接线。

---

## 12. 演出快照与 M3 边界

M3 在平台无关的 `presentation::Stage` 内维护一份跨节点累积的**演出快照**，通过 `Stage::presentation()` 返回 `const StagePresentation&`；`VnView` 只消费这份快照做 SDL 绘制，不改变 Stage 作为视图状态唯一真源的边界。

### 12.1 持续字段与一次性字段

- **持续字段**（声明即更新、未声明即保持）：`background_asset_id`（空串表示清屏/无背景）、`cg_asset_id`、`characters`（按 `slot` 覆盖或追加，空列表不清空）、`bgm_active` / `bgm_asset_id` / `bgm_fade_ms` / `bgm_loop`。
- **一次性字段**（每个节点先清空，再按本节点 `content` 声明填充）：`title_card`、`video`、`voice`、`screen_effects`；`node_id` 始终记录当前节点。
- 背景 `transition` 不进快照：M3 只绘制静态 `background_asset_id`；需要过渡信息时从 `content().scene.background.transition` 读取。
- **背景图来源链**：剧本 `scene.background.assetId`（样例包为 `bg_sample`）→ manifest 的 `assets` 映射（`bg_sample` → `gfx/bg/sample_bg.png`）→ `JoinPath(root, relative)` 拼出 `romfs:/gfx/bg/sample_bg.png` → `loadTexture`。`main` 把 `ResolveAsset` + `JoinPath` 包装成 `ResolveAssetPathFn` 注入 `VnView`；解析失败或纹理加载失败只记日志并跳过背景，不阻断正文绘制，也不崩溃。错误画面优先：黑底红字分支先返回，背景不会盖到错误画面。

### 12.2 BGM policy 三态

- `play`：`bgm_active = true`，更新 `asset_id` / `fade_ms` / `loop`，并在正常推进时通过 `PlayBgmFn` 请求播放。
- `stop`：`bgm_active = false`，通过回调请求停止。
- `continue`（以及未知或未声明的 policy）：快照保持现状，不触发回调。

M3 的 BGM / SE 播放回调都只打日志（假回调），不接 `Mix_PlayMusic` / `Mix_LoadWAV` 的实际播放。

### 12.3 onAfterRestore 静默与重演

读档 / 回溯后用 `Stage::onAfterRestore(const StepResult&)` 校准舞台：沿入口节点与 `history` 顺序重演 `content` 重建持续快照，再叠加当前节点的一次性字段；不推进 Session。恢复路径全程**静默**——SE cue 先 `configure` 再 `markAllTriggeredSilently()`，BGM 只重建快照字段、不重发播放请求，避免回到旧节点时历史延迟音效一次性补响。恢复后分页与选项索引归零，新的 `advanceTime` / `revealChars` / 输入照常触发新 cue；`StepResult::Kind::Error` 时返回 `false` 并写入 `error()`。

### 12.4 实现状态与未实现项归属

**已实现（M3 定义边界，M5 / M6 交付）**

| 项 | 现状 |
| --- | --- |
| 逐字打字机渲染 | `VnView` 按 `text_speed` 推进页内字符，正文用 `VisiblePrefix` 截断绘制；`at_char` cue 由全局字符序号补触发。A 键先全显本页、再翻页；读档后按 §12.3 恢复并直接全显 |
| 角色立绘绘制 | 按快照 `characters` 的 `(z,slot)` 排序绘制；无新字段走旧路径（`appearanceId` 优先于 `actorId`，等比缩放、居中底对齐），有定位字段 / `layers` 则按归一化坐标 + anchor + scale 逐层放置（见 §4.1）；`dimmed` 用半透明；不含 motion |
| CG 绘制 | 快照 `cg_asset_id` 非空时全屏铺满，复用纹理缓存与负缓存 |
| 语音播放 | `content.audio.voice` 经 `PlayVoiceFn` → `main` → `AudioSink::playVoice` 播放，只支持 WAV，复用 SE 音量，支持打断；恢复路径静默（§4.3） |
| BGM / SE 播放 | M5 已交付：Switch 后端经 SDL_mixer 播放真实 BGM / SE（§14） |
| 淡入 / 背景 transition | M7a 已交付：`crossfade` 新旧交叉淡化，`fade` / `fadein` 从底色淡入，`fadethrough` 旧图淡出到 `color` 纯色再淡入新图（两段各 `durationMs/2`，本轮新增，§13.9.6），未知类型或 `durationMs <= 0` 瞬切；只在节点切换且 `assetId` 变化时触发，读档 / 回溯由 `VnView::onAfterRestore()` 抑制重放（§4.1） |

**仍未实现（归 M7）**

| 项 | 现状 | 归属 |
| --- | --- | --- |
| video | `video` 是一次性快照字段，只可被单测验证，不渲染 | M7 表现层 |
| 桌面 / Web 后端 | 接口已平台解耦，尚无桌面 / Web 的 `PlatformBackend` 实现 | M7 平台后端 |

### 12.5 当前测试规模

§11 末尾"预期 140 个用例"是 M2 阶段的历史描述，保留原文不改。M3 加入快照、BGM 回调与静默恢复断言后，host 测试现共 **382 个用例、0 失败**（含 1 个存档读取端到端用例：写槽位 → attach → 读档 → 续播 → 静默恢复，验证读档不重播语音/SE/BGM；1 个字体覆盖用例；2 个解耦路径解析用例）；Switch 默认包与样例包均构建通过。默认构建的 nro 不含游戏数据（romfs 仅 `.gitkeep`）：游戏包通过运行时探测 `sdmc:/game_dev/packs/index.json` 从 SD 卡加载，换游戏无需重编框架。

---

## 13. 框架外壳与多包（M4）

M4 在剧情循环之外加了一层平台无关的 `shell::Shell` 状态机，包发现、字体回退、存档注入与文字菜单绘制由 `main` / `ShellViewRenderer` 组装。游戏包作者只需关注 manifest 与剧本，以下约定说明哪些配置属于框架侧。

### 13.1 包索引是框架启动配置

容器根下的 `packs/index.json` 是**框架启动配置**，不是游戏包契约。容器根在**运行时探测**：若 `sdmc:/game_dev/packs/index.json` 存在则取 `sdmc:/game_dev/`（游戏包与框架二进制分离部署，换游戏只换 SD 卡目录）；否则回退 `romfs:/`（内置样例包 / 默认构建）。路径中任何带 scheme 的绝对 URI（`sdmc:` / `romfs:`）原样使用，不会被拼到容器根下：

```json
{
  "index_version": 1,
  "packs": ["packs/game-a", "packs/game-b"],
  "font": "font/common.otf"
}
```

- `index_version` 必须是整数 `1`；`packs` 必须是字符串数组，路径相对于容器根，顺序即包选择菜单的显示顺序；`font` 可选，是统一的菜单字体路径（相对容器根）。
- 索引文件**不存在**时按单包兼容回退：把探测到的容器根自身当作唯一包，这与默认构建和 `ROMFS=examples/sample_gamepack` 样例包的启动路径一致。
- 索引文件**存在但解析失败**（JSON 损坏、版本不符、字段类型错误）或其中任一包 `LoadGamePack` 失败时进入 Fatal 画面并显示错误串，**不会静默回退**到单包。
- 字体回退链为：索引 `font` → 第一个非空包的 `manifest.font` → 单包回退字体；三级全空时不加载字体，菜单只画纯色并在日志里留出原因。
- 包标题取 `manifest.title`，credits 与字体也取各自 manifest；`PackDescriptor` 只含这些纯数据，Shell 不持有资源提供者。

### 13.2 credits 是可选语义追加

`manifest.credits` 是 `role` / `name` 均为字符串的对象数组，顺序保留；非对象或字段不全的条目忽略。该字段**不改变** `format_version`（仍为 `1`），旧包缺少字段按空数组处理，制作人员页在空数组时显示包标题与框架署名兜底。

### 13.3 设置与解锁存框架侧，按包隔离

持久化由框架注入的 `SaveBackend` 完成，游戏包不参与：

- 设置使用**无前缀**后端，键为 `settings`，跨包共享；`Left/Right` 调节、`B` 离开设置页时落盘。字段无效或缺省时用默认值，不把错误值写回。
- 存档与鉴赏使用带 `packs/<PackIdFromRoot(root)>/` 前缀的后端：`global`（结局、CG、已读节点）与 `slot_0` / `slot_1` / `slot_2` 三个槽位互相隔离。切包后重新读取该包全局状态与槽位占用，A 包的存档不会出现在 B 包。
- 读取页只显示“空 / 已保存”，不解析存档内容做预览；读档顺序是 `attach(graph)` → `LoadSlotSave` → `StepUntilSuspendOrEnd` → `onAfterRestore`，恢复过程静默，不会重放历史音效。
- 全局存储不可写，或 `global` 键读取失败/损坏时，降级为内存后端并在标题页 `hint` 显示可见警告，应用继续运行而不是黑屏；这类临时进度只在本次运行有效。
- 单个槽位存档（`slot_0` / `slot_1` / `slot_2`）损坏时不能安全丢弃，读档进入 Fatal 画面并显示明确原因；未使用的槽位仍显示“空”，可正常开始新游戏。

### 13.4 `+` 键在游戏中返回标题

菜单中 `+` 与标题页“退出”等价，直接退出应用；游戏中 `+` 改为**返回标题**：提交当前已见 CG 与已读节点，但**不记结局**。正常走到 `Ended` 时才把 `endingId()` 写入全局解锁；主动退出传空结局，因此中途看到的 CG 与已读节点也不会丢。情节结束或返回标题后，Shell 回到标题页并刷新鉴赏数据。

### 13.5 启动声明 `manifest.boot`

`manifest.json` 可声明启动方式：`"boot": "menu"`（默认）或 `"boot": "game"`。

```json
{ "format_version": 1, "title": "…", "entry": "script/story.graph.json", "boot": "game" }
```

- `"menu"` 或未声明：选中包后进入框架通用标题页（现有行为）。
- `"game"`：选中包后**跳过框架通用 Title，直接启动游戏**。它只表达“是否跳过通用 Title”，不指定 LOGO、菜单项或资源；LOGO 第一帧、包内菜单都由包内剧本自己实现。
- 只接受字符串 `"menu"` / `"game"`；非法值或非字符串按未声明处理，回退 `"menu"`。`format_version` 保持 `1`，旧包不加该字段行为不变。
- 游戏内按 `+` 返回仍回到通用标题页；`load:N` 系统动作按槽恢复（返回路径仍到通用标题页），多包换包/设置能力不退化。`save:N` 在当前会话内落盘、不退出游戏；`quit` 系统动作直接退出应用，**不经过通用标题页**（见 §13.7）。读取 / 鉴赏 / 制作人员菜单由包自绘，框架不再提供这些通用标题页入口。

### 13.6 包内贴图菜单 `content.menuMap`

当希望包内选项（例如标题页的“新游戏 / 続きから / …”）以贴图按钮呈现时，在**节点 `content` 根**写 `menuMap`（与 `interaction` **同级**，不是 `interaction.menuMap`）：

```json
"content": {
  "interaction": { "choiceStyle": "map" },
  "menuMap": {
    "mapAssetId": "menu_bg",
    "focusAssetId": "menu_focus",
    "items": [
      { "label": "新游戏", "node": "TITLE", "target": "PROL_A", "rect": [0, 100, 200, 300, 260] },
      { "label": "続きから", "node": "TITLE", "target": "LOAD",  "rect": [1, 100, 280, 300, 340] }
    ]
  }
}
```

- `mapAssetId`：菜单底图 `assetId`，必须注册到 `manifest.assets`；绘制时铺满输出。
- `focusAssetId`：**整屏 1024×768 高亮图**（而非单按钮 sprite），按当前项 `rect` 截取对应区域贴到同一位置；非焦点项不画。
- `items[].rect`：推荐 5 元素 `[style, x1, y1, x2, y2]`，坐标在 **1024×768 源空间**，按 `lround` 缩放到 1280×720 输出；也兼容 4 元素 `[x, y, w, h]`。其他长度、非整数或超出 `int` 范围的数字会跳过该项；越界矩形按与画面求交收缩尺寸，不平移整块矩形。**`style` 元素当前被忽略**：是否进入贴图模式只由 `interaction.choiceStyle` 决定（`map` / `hotspot_map`），首值仅占位。贴图模式下默认叠加绘制 core 的 choice `label`（不是 `menuMap.items[].label`；后者的 `label` / `node` / `target` 只保留在解析视图中供展示与日志，提交的仍是 core 的 `edge_id`）。
- `showChoiceLabels`（可选布尔，默认 `true`）：设为 `false` 时贴图模式**不绘制** core choice label——适用于 `mapAssetId` 底图已把按钮文字画进图里的情况，避免文字叠加两遍。非布尔值回退为 `true`。空 label（含锁定时未给出 `lockedHint` 的情况）无论开关取值都不绘制。该开关只影响贴图模式的文字叠加，不改变焦点图裁切与 `SubmitPlayerChoice(edge_id)` 提交路径；list 回退模式始终显示文字。
- `items` 必须与 core choices **等长**，否则不进入贴图模式。
- `choiceStyle` 取 `"map"` **或** `"hotspot_map"` 都启用贴图模式。进入贴图模式还需 `menuMap` 有效（`present` 且 items/choices 等长）且 `mapAssetId` 纹理加载成功。
- **list 回退**：`choiceStyle: "list"` / 未声明、无 `menuMap`、`items` 与 choices 数量不等、`mapAssetId` 为空或纹理加载失败——任一不满足都回退原有黑框文字列表，并写一条**节流**日志；不 Fatal、不空白、正文照常显示。贴图模式不改变提交路径，普通选项仍走 `SubmitPlayerChoice(edge_id)`。
- `menuMap` 属表现层版本约定，核心不解析、`content` 原样透传，不提升 `format_version`。

### 13.7 系统动作 `interaction.choiceActions`

在 `interaction` 中写字符串数组，与 core `choices` **按 index 对齐**：

```json
"interaction": {
  "choiceStyle": "map",
  "choiceActions": ["", "load:0", "save:1", "", "quit"]
}
```

框架已平台化收缩：**通用标题页只有新游戏 / 设置 / 退出三项**，读取 / 鉴赏 / 制作人员等游戏内菜单全部由包自绘，通过系统动作接回平台存储能力。

- 白名单：`"quit"`、`"save:N"`、`"load:N"`，其中 `N` 是 `0..2` 的**单个数字**（槽号）。无参数的 `"load"` / `"save"`、越界槽 `"load:3"`、多位数 `"load:01"`、大小写变体一律按**普通选项**处理，走 `SubmitPlayerChoice(edge_id)`。
- `"save:N"`：把当前会话提交到槽 N（无框架 UI）；成功 / 失败写日志与警告。**当前会话内完成，不退出游戏**。
- `"load:N"`：退出当前会话并按槽 N 重新启动恢复；空槽返回错误并留在当前界面（回通用标题页），不进入游戏。
- `"quit"`：退出应用。
- 有动作的选项**不提交 core、不推进状态**；由宿主按 `system_action` 字符串分派。
- `choiceActions` 属表现层版本约定，核心不认识它，不提升 `format_version`。包内 STITLE 的“続きから / ゲーム終了”应分别迁移为 `load:N` / `quit`（旧 `"load"` 已不再识别）。

### 13.7a 平台数据注入 `interaction.platformBindings`（包自绘页的数据来源）

包自绘存档 / 读档页需要知道哪些槽有存档。在 `interaction` 中声明占位符 → 平台数据源键的映射：

```json
"interaction": {
  "choiceActions": ["load:0", "load:1", "load:2", "quit"],
  "platformBindings": {
    "{slot0}": "slot.0.status",
    "{slot1}": "slot.1.status",
    "{slot2}": "slot.2.status"
  }
}
```

- 占位符键必须形如 `"{...}"`（内部不得再含花括号）；值必须是字符串；形状不符的条目静默忽略。
- 数据源键白名单：`slot.<N>.status`（N=0..2，值为 `"空"` / `"已保存"`）、`global.endings` / `global.cgs` / `global.readNodes`（**首版恒为空串**——框架已不再主动收集结局 / CG / 已读，包需自行管理这些记录）。
- 宿主在进入游戏时按当前节点的 `platformBindings` 解析值，替换 `dialogue.text` 与选项 label 中的占位符；未声明 / 未知占位符保留原文。
- 注意：注入发生在进入游戏时（首节点）。若同一会话内不同节点声明了不同的 `platformBindings`，host 单测不覆盖节点级动态变更；建议把自绘存档页的固定占位符集中声明在入口节点。
- 该字段属表现层版本约定，核心不解析、`content` 原样透传，不提升 `format_version`。

### 13.8 焦点移动音 `interaction.cursorSe`

方向键切换选项、焦点**实际变化**时播放一条音效（光标音）。写在 `interaction` 内：

```json
"interaction": {
  "choiceStyle": "map",
  "cursorSe": { "assetId": "se_cursor", "volume": 0.7 }
}
```

- `assetId`：音效资源 id，必须注册到 `manifest.assets`；**只认 `assetId`**，不认 `asset_id` 蛇形别名。
- `volume`：可选，0..1 倍率，缺省 `1.0`；非数字 / 超出范围会钳到 `[0,1]`。最终音量还会乘全局 `se_volume`（`settings`）。
- **触发时机**：仅当 `ChoiceUp` / `ChoiceDown` 使焦点索引真正改变时播放一次；单选项、空选项、索引不变（如按到边界回绕到自身）时不播。焦点移到 `selectable=false` 的锁定项**也播放**（光标移动与能否确认无关）；在该项按确认不提交、不额外播放光标音。
- **与节点级 SE 的区别**：`audio.seList` 在进入节点 / 台词行时经 cue 调度器触发；`cursorSe` 只在焦点移动时直接调用播放回调，不经过 cue 的 `triggered` 标记与快进补播。但「恢复静默」仍适用——恢复路径不调用焦点移动处理，因此不播放（见下一条）。
- **恢复静默**：读档 / 回溯恢复时不播放；恢复完成后玩家第一次方向键输入才触发。
- ⚠️ **输入边界**：当前框架**没有鼠标输入**，选项切换只由方向键（↑/↓）驱动。此字段实现的是「焦点移动音」，语义等价于原游戏的鼠标悬停音（焦点变化播一次），但**不是真正的鼠标悬停检测**。真悬停需平台输入扩展，属独立里程碑。
- 未声明 `cursorSe` 或 `assetId` 为空时不播放、不报错；`cursorSe` 不是对象时按未声明处理。特别注意：必须写在 `interaction` 内——裸写在 `content` 根不带 `interaction` 包装不会生效。
- `cursorSe` 属表现层版本约定，核心不解析、`content` 原样透传，不提升 `format_version`。

### 13.9 启动链演出能力（timed / flash / 底色 / fadethrough / 贴图淡入 / 停 SE）

本节汇总一组演出约定，用于表达「白闪 → LOGO → 白闪 → TITLE 停 500ms → 菜单贴图淡入 → 挂起」这类启动链。其中 `kind: "timed"` 是**核心节点类型**（由加载器解析并参与节点分派），其余字段写在节点 `content` 内、核心只把 `content` 当不透明字符串透传；两者均不改变 `format_version`（仍为 `1`），存档字段不变。这里描述的是**方向键 / 定时驱动**的演出能力：选项焦点仍由 ↑/↓ 切换、A 确认，框架没有鼠标悬停输入；`screenEffects` 不承诺 `after_ms` / `at_char` 等延迟语义。

#### 13.9.1 定时节点 `kind: "timed"` 与 `dialogue.pacing.autoDelayMs`

```json
{
  "id": "S_TITLE01",
  "kind": "timed",
  "content": {
    "dialogue": { "text": "TITLE", "pacing": { "type": "auto", "autoDelayMs": 500 } }
  }
}
```

- `timed` 是展示态节点：像 `presentation` 一样挂起并渲染画面（核心 `NeedAdvance`），**不静默跨越**；与 `presentation` 的差别是挂起后由表现层计时，到点自动提交一次 `Advance`。
- 延时值不在 core，而在 `content.dialogue.pacing.autoDelayMs`（正数毫秒）。用**原始毫秒**累计，与 `text_speed` 设置无关；timed 生效时不再走设置驱动的 `auto_advance` 翻页路径，避免双计时源叠加。
- **逐页推进**：多页正文不是一页跳到下一节点。每次计时到点提交一次 `Advance`：非末页只翻到下一页并重新计时，末页才推进核心节点。
- **有选项时降级**：若该节点存在 `selectable` 出边，核心返回 `NeedChoice`，自动推进不触发，退化为玩家手动选择（不崩溃）。`selectable` 由 guard 运行时求值，静态校验器不检查 timed 节点是否"不该有选项"，由包作者自行保证。
- **非法值降级**：`autoDelayMs` 缺省、非数字、非有限值或 ≤0 时退化为与 `presentation` 相同的手动推进语义（走设置驱动的 `auto_advance`，若玩家开启），不 Fatal。
- **读档 / 回溯恢复抑制**：恢复后 timed 的自动推进被抑制，玩家必须手动读完当前页并再推进到下一节点才恢复；避免读档瞬间画面自行跳走。恢复路径同时不重播闪光、不启动贴图淡入、不重发音效 / 语音。

#### 13.9.2 淡入底色 `scene.background.transition.color`

```json
"scene": { "background": { "assetId": "logo", "transition": { "type": "fade", "durationMs": 500, "color": "#FFFFFF" } } }
```

- `color` 可选字符串，支持 `#RRGGBB` 与 `rgb(r,g,b)`（分量允许空白 / 正负号，最终钳到 `0..255`）。
- 空串、非法格式、非字符串一律回退框架固定底色 `RGB(14,16,26)`；不 Fatal。
- `FadeIn` 分支与静态背景清屏使用该底色；`FadeThrough` 也用该色作为两段之间的纯色衔接色（§13.9.6）；`CrossFade` **不消费** `color`（两图交叉覆盖全屏，仍用固定底色）。
- 这是"从某色底淡入"，与下一节"全屏闪光"是两种不同效果；同节点同时声明白底和白闪会叠加，由包作者避免语义重复，框架不检测冲突。

#### 13.9.3 全屏闪光 `scene.screenEffects[]`

```json
"scene": { "screenEffects": [ { "type": "flash", "color": "#FFFFFF", "durationMs": 100 } ] }
```

- `screenEffects` 是节点级数组（一次性效果，换节点先清空）。本轮**只认严格匹配** `type: "flash"`；`white_flash` 等别名及未知 type 一律忽略并写节流日志，不 Fatal。
- `color` 支持与 §13.9.2 相同的两种写法；非法 / 空值回退全强度白 `#FFFFFF`。
- `durationMs` 是毫秒整数：大于 0 时色块 alpha 随经过时间从 0 线性升到 255，到时出队；≤0 / 非整数按"渲染一帧的全亮"处理。多个 flash 在同一节点内**串行**播放，不叠加。
- 触发语义只有 `immediate`（节点进入时装配）。`timing` 字段虽会被解析保存，但本轮**不消费**，不承诺 `after_ms` / `at_char`。
- 绘制顺序：正文 / 选项之后、HUD 之前叠全屏色块——闪光盖住画面元素，但调试 HUD 仍可见。该节点即使没有 `scene.background` 也会闪光（装配独立于背景过渡）。
- 恢复路径不重播闪光队列；像素表现需按 §14.3 / 真机清单 §7a 人工验收。

#### 13.9.4 贴图淡入 `menuMap.fadeMs`

- 在 §13.6 的 `menuMap` 中增加可选整数 `fadeMs`（毫秒），缺省 `0` = 立即显示，保持旧包行为。
- 合法范围 `0..1000000`；负数、非整数、超出范围一律钳到 `0`，不 Fatal。
- 只影响贴图模式（`interaction.choiceStyle` 为 `map` / `hotspot_map`）的底图与 `focusAssetId` 焦点图：两者共用同一 alpha 淡入；core choice label 在其后绘制，不随之淡入。list 回退路径不受影响。
- 读档 / 回溯恢复时不淡入，贴图完整显示。

#### 13.9.5 进入节点停 SE `scene.stopSeOnEnter`

```json
"scene": { "stopSeOnEnter": true }
```

- 可选布尔，缺省 `false`，未声明的包行为完全不变。
- 正常进入节点时停掉所有正在播放的 SE（在注入的 `AudioSink::stopAllSe()` 上实现），随后才按本节点 content 触发新的 SE / BGM；**语音通道保留，不受影响**。
- 只在正常节点进入路径调用一次；读档 / 回溯恢复路径**不调用**。
- 这是表现层回调，不在 core effect 白名单里，也不改 `format_version`。

#### 13.9.6 淡出到纯色再淡入 `transition.type: "fadethrough"`

```json
{ "type": "fadethrough", "durationMs": 500, "color": "#FFFFFF" }
```

用于表达「旧图平滑淡出为纯色、再从纯色平滑淡入新图」的两段连续过渡（原作 LOGO → TITLE01 观感）。示例取 500ms 以匹配启动链 `timed` 节点的 `autoDelayMs`；非 timed 节点可按需加大。写在 §4.1 的 `content.scene.background.transition` 中：

- 单个 `durationMs` 表示两段**总时长**，前后各占一半：`half = durationMs/2`。前半 `[0, half)` 只画旧图，alpha 从 255 线性降到 >0，露出 `color` 纯色；后半 `[half, durationMs]` 只画新图，alpha 从 0 线性升到 255，从纯色淡出。中点一帧背景层为纯色，两段衔接无瞬切帧。
- `color` 复用 §13.9.2 的 `scene.background.transition.color`（不新增字段）：支持 `#RRGGBB` 与 `rgb(r,g,b)`；**缺省 / 非法 / 非字符串一律回退框架固定底色 `RGB(14,16,26)`**，不 Fatal。
- **只作用于背景层**：过渡期间上层正文 / CG / 立绘 / 选项 / HUD 照常绘制、不受影响（这是背景 transition 的既有边界，不是缺陷）。启动链 LOGO → TITLE01 场景这些上层元素为空，故视觉上接近全屏纯色。
- `durationMs <= 0`：瞬切（与既有类型一致）；`durationMs == 1`：前半为空、全程走淡入；奇数 `durationMs`：前半取 `durationMs/2` 向下取整、后半取其补，两段总时长精确等于 `durationMs`，无除零。
- **时序约束（包侧）**：`timed` 节点按原始毫秒自动推进（§13.9.1）。若本过渡配置时长超过该节点 `autoDelayMs`（如 500ms），节点会在过渡未完成时自动切走、打断过渡；包作者须保证 `durationMs <= autoDelayMs`，框架不改此行为。
- **读档 / 回溯恢复静默**：与既有过渡一致，由 `VnView::onAfterRestore()` 重置淡入状态，恢复时**不重放**过渡，背景直接显示为当前节点图片。
- 启用本类型后请移除同一节点表达"白闪"的 `scene.screenEffects` flash（§13.9.3），避免两种效果叠加；框架不检测冲突。

> 上述纯函数（颜色解析、alpha、淡入时长钳制、定时决策）与状态查询已有 host 单测覆盖；全屏闪光的实际颜色、`fadethrough` 两段渐变观感、淡入观感和停音听感必须在 Switch 真机按 `docs/switch-verification-checklist.md` §7a.9–7a.15 人工确认。

---

## 14. 平台后端与 M5 边界

M5 把平台能力收进 `platform::PlatformBackend` / `platform::AudioSink`（`source/platform/platform_backend.h`），`main` 不再直接依赖 SDL / libnx。Switch 真后端在 `source/platform/switch_backend.{h,cpp}`：`switch.h`、HID、romfs、sdmc 的调用**只出现在这两个文件**；core / presentation / shell 保持零平台头。

### 14.1 已交付

- **真实音频**：`SwitchBackend` 经 SDL_mixer 播放 BGM / SE（44100 Hz / 立体声 / 8 声道），BGM 按路径去重。进入游戏时按 Stage 快照同步一次 BGM，离开游戏（Plus 返回标题、结局、加载失败等所有退出路径）再同步一次停止；音频初始化失败时降级为静音，不中断游戏。
- **设置消费**：`settings` 的 `bgm_volume` / `se_volume` 在进入游戏时经 `setVolumes` 下发；`text_speed` / `auto_advance` 每次进入游戏时注入 VnView。
- **节奏语义**：`text_speed` 是 `ReadingPace` 的节奏倍率（0..3 → 0.5 / 1 / 1.5 / 2 倍），影响 cue 计时、翻页节奏与 M6 逐字速度。`auto_advance` 仅在 `NeedAdvance` 挂起态按原始毫秒计时自动推进；`NeedChoice`、终态与错误态不自动推进，一次按键输入会清零计时。`timed` 节点（§13.9.1）的节点级定时与设置驱动自动翻页互斥：前者生效时跳过后者，且不受 `text_speed` 影响。
- **桌面 / Web 后端**：尚未实现；接口已平台解耦，后续按同一 `PlatformBackend` 契约接入。

### 14.2 仍未交付

M6 已交付逐字打字机、角色立绘（静态帧）、CG 与语音播放，M7a 已交付淡入 / 背景 transition，本轮已交付立绘分层定位与缩放（归一化坐标 / anchor 枚举 / 内嵌 layers，见 §4.1）；**仍未交付**的是立绘 motion 动画、video 播放，以及桌面 / Web 后端，均归 M7。

### 14.3 Switch 实机验证步骤

1. 在 devkitPro MSYS2 shell 中构建样例包产物：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make ROMFS=examples/sample_gamepack"`（需要干净构建时先 `make clean`）。
2. 把产出的 `.nro` 拷到 Switch SD 卡，在 hbmenu 中**按住 R** 点开该游戏（否则 HID 权限不完整）。
3. 确认 BGM / SE 实际出声；按 `+` 返回标题后 BGM 停止；在标题页读档恢复游戏后 BGM 继续播放。日志见 `sdmc:/game_dev.log`。
4. 游戏中通过包自绘菜单的 `save:N` 保存 → 用 `load:N` 读取该槽 → 确认续播；确认语音出声且 `interrupt_previous` 能打断上一条语音。框架不再绑定 `X` 键存档入口。

> 上述是实机验收步骤；本轮已完成构建验证，音频听感需在 Switch 上按本节确认。
