# 框架—游戏契约（Framework–Game Contract）

> 本文档定义**框架**与**游戏包**之间的唯一接口边界。
> 框架与游戏是两个可以独立开发、独立升级、独立发布的产物；它们只通过本契约对话。
>
> 本文只描述契约本身，不涉及任何具体游戏内容，也不描述框架内部实现。
> 实现细节见 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md`，
> 框架使用方式见 `docs/galgame-authoring-guide.md`。
>
> 最后核对：2026-12-07；§2.3 依据 `source/manifest/manifest.*` / `source/presentation/dialogue_box.h` / `source/vnview.cpp` 的实际实现（含可选子对象 `dialogue_box.nameplate` 名牌），§3.5 依据 `source/presentation/character_layout.h` / `content.h` / `vnview.cpp` 的实际实现，§3.6 依据 `source/shell/shell.h` / `source/main.cpp` / `source/presentation/choice_render.h` / `source/presentation/platform_bindings.h` 的实际实现，§5.3 的运行时校验依据 `source/gamepack/pack_validation.*` 与运行时接线的实际实现，其余依据 `source/core/`。

---

## 1. 两个产物，一条边界

| 产物 | 是什么 | 独立演进方式 |
| --- | --- | --- |
| **框架（framework）** | 核心六模块 + 表现层 + 平台后端，编译成一个可执行文件 | 升级框架只需重新编译，所有游戏包直接受益 |
| **游戏包（game pack）** | 一份剧本图 + 资源 + 清单，打包成单个可分发文件 | 修改游戏只需替换游戏包，框架不动 |

边界由三部分组成，此外没有任何其他耦合：

1. **清单契约** —— `manifest.json`：游戏包向框架自我介绍
2. **内容契约** —— `content` 不透明透传：框架不解释游戏数据
3. **调用契约** —— 三 API + 四态结果：游戏作者面对的行为协议

**判定标准**：如果一次变更需要同时修改框架代码和游戏包，说明契约设计有漏洞，应先修契约再变更。

---

## 2. 清单契约：`manifest.json`

游戏包的根目录必须有一个 `manifest.json`。这是框架读取游戏包的**唯一入口**。

### 2.1 字段定义

| 字段 | 类型 | 必需 | 含义 |
| --- | --- | --- | --- |
| `format_version` | integer | 是 | 本契约的版本号，当前为 `1`。框架据此选择解析路径 |
| `boot` | string | 否 | 启动声明：可选 `"menu"`（默认）或 `"game"`。`"game"` 表示选中包后跳过框架通用 Title，直接启动游戏；不指定 LOGO、菜单项或资源。`format_version` 保持 `1` |
| `title` | string | 是 | 游戏显示名，用于框架的游戏选择列表 |
| `entry` | string | 是 | 剧本图路径，相对游戏包根目录 |
| `font` | string | 否 | 正文字体路径，相对游戏包根目录；框架**不内置字体**，字体由游戏包提供 |
| `font_size` | integer | 否 | TTF 打开字号（像素），`12..72`，缺省 `30`；作用于壳层菜单、正文、名牌与选项，旧包逐像素不变 |
| `bg_dir` | string | 否 | 背景图目录，相对游戏包根目录 |
| `audio_dir` | string | 否 | 音频目录，相对游戏包根目录 |
| `framework_min` | string | 否 | 运行本游戏所需的最低框架版本，如 `"3.1.0"` |
| `assets` | object | 否 | `assetId` → 相对游戏包根目录的资源路径；未声明时框架不解析资源路径 |
| `credits` | array | 否 | 制作人员列表，数组顺序保留；每项为含 `role`/`name` 字符串字段的对象，非对象或缺字段的条目忽略；未声明时为空 |
| `dialogue_box` | object | 否 | 全局对话框布局（**包级展示配置，不属于 `content`**）：含 `rect` / `color` / `opacity` / `text_rect` / `line_height` / `choice_lines` 六字段，以及可选子对象 `nameplate`（说话人名牌，见 §2.3）；矩形为 0..1 归一化坐标（相对 1280×720）。`rect` 缺失 / 非法，或 `text_rect` **声明后**非法 → 整项按未声明处理、回退旧顶部布局；`text_rect` 缺失则由 `rect` 内缩推导。`nameplate` 非法只禁用名牌自身，不影响对话框。`format_version` 保持 `1`。详见 §2.3 |
| `system_menu` | object | 否 | 游戏内系统菜单（**包级展示配置，不属于 `content`**）：可选 `title` 与 `items[]`（每项含 `label` / `action`）；菜单项 `action` 仅限框架能力白名单 `menu:save` / `menu:load` / `menu:auto` / `menu:settings` / `menu:skip`（极速推进到下一个选择点）/ `menu:storyline`（只读故事线）。未声明时框架提供默认六项；非法项静默跳过，不 Fatal。`format_version` 保持 `1`。详见 §2.4 |
| `storyline` | object | 否 | 只读故事线覆盖层（**包级展示配置，不属于 `content`**）：可选 `title`、`nodes[]`（`id` / `label` / `x` / `y` / `w` / `h`，归一化 `0..1`，相对 1280×720）与 `links[]`（`from` / `to` 节点 id）。节点是包侧关键节点白名单，点亮状态来自 `GlobalState.read_nodes` 的精确 `node_id`；只读、无点击 / 无跳转，非法项静默跳过、不 Fatal。未声明时覆盖层显示空态文案。`format_version` 保持 `1`。详见 §2.5 |

示例：

```json
{
  "format_version": 1,
  "boot": "menu",
  "title": "示例游戏",
  "entry": "script/story.graph.json",
  "font": "font/sample_zh.ttf",
  "font_size": 30,
  "bg_dir": "gfx/bg/",
  "audio_dir": "audio/",
  "framework_min": "3.1.0"
}
```

### 2.2 规则

- 框架**不得**读取 manifest 未声明的字段，也不得假设任何目录结构。
- 框架**必须**在 `format_version` 不受支持时给出明确错误，不静默降级、不猜测格式。
- 游戏包**不得**依赖框架的默认路径约定；所有入口都在 manifest 里显式声明。
- 新增字段只能追加，且框架必须忽略不认识的字段——这是向后兼容的前提。
- `assets` 为语义追加，`format_version` 保持 `1`；旧包缺少该字段时按空映射处理，不报错。
- `credits` 为语义追加，`format_version` 保持 `1`；旧包缺少该字段时按空数组处理，不报错。
- `boot` 为语义追加，`format_version` 保持 `1`；只接受 `"menu"` / `"game"`，未声明或非法/非字符串值一律按默认 `"menu"` 处理，行为与改动前一致。
- `boot: "game"` 的语义仅为“选中包后是否跳过框架通用 Title 直接启动游戏”，不指定 LOGO、菜单项或资源；返回路径仍回到通用 Title。
- `font` 指向的文件必须随游戏包分发，并覆盖壳层菜单文案的字符；框架不提供内置 TTF 字体，也不按文件名猜测字体。选择顺序为：容器索引 `font`（相对容器根）→ 第一个非空包的 `manifest.font`（相对包根）→ 单包回退 `manifest.font`；三级全空时阻断进入游戏，壳层菜单仍只画纯色，但 Fatal 屏会用框架内置 5x7 ASCII 点阵显示归一化诊断码。
- `font_size` 为语义追加，`format_version` 保持 `1`；未声明或非数字时按 `30`，数值钳到 `12..72`。字号取**提供字体的那个包**的 `font_size`（容器索引 `font` 存在时无包级字号，回 `30`），同一字体句柄供壳层菜单、正文、名牌与选项共用；旧包不声明时行为与改动前完全一致。
- `dialogue_box` 为语义追加，`format_version` 保持 `1`；未声明或非法时完全走旧布局（正文起点 `(70,96)`、宽 `1140`、行高 `40`），既有包逐像素不变。它是**包级**展示配置，整包一套，无逐节点覆盖，不进入 `content` 契约。其可选子对象 `nameplate` 同为语义追加、同为包级无逐节点覆盖；未声明时名牌完全不绘制，既有包逐像素不变。

### 2.3 全局对话框布局 `dialogue_box`（表现层版本约定，非核心契约）

`dialogue_box` 是可选对象，整包一套；核心不解析它，不因此提升 `format_version`（仍为 `1`），存档字段不变。对象含以下六个字段，以及一个可选子对象 `nameplate`（说话人名牌，见本节末）：

| 字段 | 类型 | 解析与缺省 / 容错 |
| --- | --- | --- |
| `rect` | `[x,y,w,h]` | 必需。四项为有限数字且必须落在 `0..1`（相对 1280×720），`w`/`h` 必须为正；缺失或非法 → `dialogue_box` 整项视为未声明 |
| `color` | string | 填充色，支持 `#RRGGBB` / `rgb(r,g,b)`；非法或缺失 → 框架固定深蓝 `(14,16,26)`。manifest 只保存原始字符串，转换在表现层完成，避免 manifest 反向依赖表现层 |
| `opacity` | `[0,1]` | 越界钳位；非数字 / 非有限 / 缺失 → `1.0`。最终 alpha 为 `round(opacity*255)` |
| `text_rect` | `[x,y,w,h]` | 与 `rect` 同样的有限 / `0..1` / 正宽高校验。缺失时由 `rect` 内缩 24×16 像素推导；**声明了但非法 → `dialogue_box` 整项视为未声明**（不是只丢弃文字区） |
| `line_height` | integer | 正文行高像素，整数 `8..96`；数值向零截断为整数后钳到 `8..96`（如 `35.9`→`35`、`2`→`8`、`999`→`96`）；非数字 / 非有限 / 缺失 → `40` |
| `choice_lines` | integer | `NeedChoice` 节点正文行数，整数 `1..14`；数值向零截断为整数后钳到 `1..14`（如 `2.9`→`2`、`0`→`1`、`99`→`14`）；非数字 / 非有限 / 缺失 → `min(body_lines, 2)` |

示例（复刻原作坐标；复制的是下列已换算到 1280×720 的**归一化数值**，不是 1024×768 原作像素）：

```json
"dialogue_box": {
  "rect": [0.1220703125, 0.76171875, 0.74609375, 0.2213541667],
  "color": "rgb(18,26,74)",
  "opacity": 0.667,
  "text_rect": [0.14453125, 0.7890625, 0.724609375, 0.1940104167],
  "line_height": 35,
  "choice_lines": 2
}
```

运行时行为（表现层版本约定）：`VnView` 以 1280×720 把归一化矩形先乘屏幕尺寸再 `llround` 换算为整数像素；映射后文字区宽或高非正时整项禁用（否则 Stage 会退化为每页一个字符）。`body_lines = max(1, floor(text_h / line_height))`。绘制顺序为 背景 → CG → 立绘 → **对话框填充** → 正文 → 选项，框体覆盖立绘底部；仅当前节点 `dialogue.text` 非空时绘制框体，LOGO / 菜单等无正文节点不出现底框。正文起点为 `text_rect` 左上圆整坐标、行距为 `line_height`，页大小仍由 Stage 唯一提供。`NeedChoice` 的 list 面板用纯函数 `ChoicePanelY(text_y, panel_h, screen_h)` 放在正文上方（`text_y - 8 - panel_h`，钳到 `[8, max(8, screen_h - 8 - panel_h)]`），不遮挡正文；未配置时保持旧的底部面板。贴图菜单不受影响。

**可选子对象 `nameplate`（说话人名牌）**：整包一套，无逐节点覆盖，不属于 `content`，`format_version` 保持 `1`。它在 `dialogue_box` 之下声明；只有声明了有效 `nameplate` 才绘制名牌，否则行为与上一轮完全一致。字段如下：

| 字段 | 类型 | 默认值 | 解析与非法回退 |
| --- | --- | --- | --- |
| `rect` | `[x,y,w,h]` | 无（必需） | 四项有限、落在 `0..1`（相对 1280×720），`w`/`h` 必须为正；缺失或非法 → **只禁用名牌**，对话框与正文不受影响 |
| `text_rect` | `[x,y,w,h]` | 由 `rect` 内缩推导：`(x+12, y+6, w-24, h-12)` 像素 | 与 `rect` 同校验；**声明了但非法 → 只禁用名牌**（不走内缩推导）；映射后文字区宽或高非正 → 禁用名牌 |
| `color` | string | 继承 `dialogue_box.color`（再回退固定深蓝 `(14,16,26)`） | `#RRGGBB` / `rgb(r,g,b)`；非法或缺失 → 继承父对话框色，不禁用名牌 |
| `opacity` | number `0..1` | 继承 `dialogue_box.opacity`（解析层缺省 `-1.0`，布局层取父 `alpha/255.0`） | 越界钳位；非数字 / 非有限 → 按未声明继承父透明度；最终 alpha 为 `round(opacity*255)` |
| `text_color` | string | `{234,238,248}`（与正文同色） | 颜色字符串；非法或缺失 → 回退 `{234,238,248}`，不禁用名牌。**当前渲染不使用此字段**，名牌一律用正文颜色 |

示例（名牌即正文首行：`dialogue_box.text_rect` 起点就是名牌与正文第一行的共同起点；框架在有有效名牌时把正文顺延一行。坐标是 0..1 归一化值、需真机调参）：

```json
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
```

运行时行为：**名牌就是正文首行**——名牌文字与正文共用字体 `mFont`、颜色 `{234,238,248}`、起点 `dialogue_box.text_x/text_y`，不画独立底板；`renderNameplate` 与 `renderBody` 共用同一 gate `nameplateActive()`（`nameplate` 布局启用 + `content.dialogue.speaker` 非空 + 正文非空 + 非 `Error`/`Ended`）。有有效名牌时名牌画在正文起点、**正文从下移一个 `line_height` 的位置开始**；无名牌（旁白 / 终态 / 未配置）时正文起点逐像素不变。绘制顺序仍为 背景 → CG → 立绘 → 对话框填充 → **名牌首行** → 正文 → 选项。由此：`nameplate` 的 `rect` 仅作**启用开关**（须合法，解析/布局层据此置 `enabled`），`text_rect` / `color` / `opacity` / `text_color` 仍会解析与换算，但**不再参与绘制**，包侧保留这些字段只为兼容旧契约。`BuildNameplateLayout` 复用对话框的 `validQuad` / `mapToScreen` / `clampToInt` 纯函数做开关判定。**说话人字符串原样绘制**：保留 `【】` 与全角空格，不剥离 / 归一化 / 折行 / 裁剪，超长文本由包侧控制；字号沿用正文 `mFont`，不引入字号切换。字形覆盖由包侧字体保证（样例字体覆盖 36/36 唯一字符，未新增字体覆盖单测）。`nameplate` 非法只禁用名牌，父对话框布局与其它 manifest 字段不变；未声明时完全不绘制名牌也不顺延正文，既有包逐像素不变。像素正确性由 Switch 真机验收（见 `docs/switch-verification-checklist.md` §7b）。

**非目标**：不做逐节点开关 / 覆盖，不新增贴图框资源字段（原作为纯色填充）。像素正确性由 Switch 真机验收（见 `docs/switch-verification-checklist.md` §7b）。

### 2.4 游戏内系统菜单 `system_menu`（表现层版本约定，非核心契约）

`system_menu` 是 manifest 根的**可选对象**，整包一套，**不属于 `content`**，核心不解析它，**不提升 `format_version`（仍为 `1`）**，存档字段不变，也不产生任何 Fatal。未声明（或非对象）时框架仍提供默认六项菜单（含「极速」与「故事线」），旧包行为仅多出 X 键入口。用法示例：

```json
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
```

`title` 为可选字符串，缺省 `"系统菜单"`；`items` 为可选数组，缺省即上述六项。`items[].label` 可省略（空串用 action 对应默认文案）；`items[].action` 必须是框架能力白名单之一：`menu:save`（打开 3 槽存档页）、`menu:load`（打开 3 槽读档页）、`menu:auto`（就地切换自动推进）、`menu:settings`（就地设置文字速度 / BGM / SE / 自动推进，实时生效并即时存盘）、`menu:skip`（极速推进到下一个选择点，见下）、`menu:storyline`（打开只读故事线，见 §2.5）。白名单**只含框架系统能力，不含游戏内容**；`system_menu` 非对象、`items` 非数组、单项非对象或 `action` 不在白名单时该项静默跳过，解析后为空则回默认六项。

`menu:skip` 语义：从当前会话逐节点静默推进（`SubmitAdvance`），遇 `NeedChoice` 停、无选择支则推进到 `Ended` 停、`Error` 立即停并保留错误态；单次最多 64 节点，到达上限停在当前节点且不算错。静默指**逐节点不触发 SE / 语音 / 逐节点 BGM 请求 / 行 cue**，只更新核心会话与表现层快照；落点文本立即全显，BGM 在落点按最终 presentation 快照重设一次（不逐节点切换）。历史按 `SubmitAdvance` 逐节点**计入**，与手动推进一致，不做裁剪。`core` / 内容契约 / 存档格式不变，`format_version` 仍为 `1`。按键语义与交互流程见 `docs/galgame-authoring-guide.md` §4.7，真机验收见 `docs/switch-verification-checklist.md` §7c。

### 2.5 只读故事线 `storyline`（表现层版本约定，非核心契约）

`storyline` 是 manifest 根的**可选对象**，整包一套，**不属于 `content`**，核心不解析它，**不提升 `format_version`（仍为 `1`）**，存档字段不变，也不产生任何 Fatal。未声明 / 非对象 / 全部字段非法时覆盖层仍可打开，显示空态文案「（未配置故事线）」，不崩溃。`nodes[]` 是包侧**关键节点白名单**（框架不判断章节 / 结局，也不从剧本图自动推导布局）：每项含 `id`（与 `story.graph.json` 的节点 id 一致）、`label`（显示名，空串回退 `id`）、`x` / `y` / `w` / `h`（归一化 `0..1`，相对 1280×720，由布局层 `llround` 映射；非有限值 / 映射后零尺寸的单个节点被忽略，坐标不做屏幕内钳制，越界节点由覆盖层裁剪）。`links[]` 每项含 `from` / `to`（节点 id），方向由声明决定，引用非白名单节点的连线被忽略；节点与连线都按声明顺序保留。点亮状态来自 `GlobalState.read_nodes` 的**精确 `node_id`** 匹配（已读高亮并带「已读」文字标识，未读暗色并带「未读」文字标识，不靠单一颜色区分）；状态跨会话持久化，宿主在存档提交点与退出路径写回全局存档。故事线**只读**：无选中态、无点击命中、无节点跳转、不发出任何 system action，也不使用快照回溯。配置完全由包声明，框架不内置任何剧本结构或节点内容。示例（spec §3）：

```json
"storyline": {
  "title": "故事线",
  "nodes": [
    { "id": "_START", "label": "序章",     "x": 0.08, "y": 0.10, "w": 0.12, "h": 0.09 },
    { "id": "STITLE",  "label": "分歧点",   "x": 0.38, "y": 0.10, "w": 0.12, "h": 0.09 },
    { "id": "D1A_0001","label": "路线 A",   "x": 0.68, "y": 0.05, "w": 0.12, "h": 0.09 },
    { "id": "D1B_0001","label": "路线 B",   "x": 0.68, "y": 0.22, "w": 0.12, "h": 0.09 }
  ],
  "links": [
    { "from": "_START", "to": "STITLE" },
    { "from": "STITLE", "to": "D1A_0001" },
    { "from": "STITLE", "to": "D1B_0001" }
  ]
}
```

`title` 空串 / 缺省用默认 `"故事线"`；未知字段忽略，非法条目静默跳过。按键语义与入口见 `docs/galgame-authoring-guide.md` §4.8，真机验收见 `docs/switch-verification-checklist.md` §7d。

---

## 3. 内容契约：`content` 不透明透传

这是双向解耦的**核心机制**，也是最容易违反的一条。

### 3.1 契约内容

- 框架核心对 `content` 的语义**一无所知**：不解析、不校验字段、不认识任何键名。
- 核心只做两件事：把 `content` 序列化为 `content_raw` 保存；在挂起时原样交给表现层。
- 表现层负责解释 `content`，且解释方式属于框架内部实现，游戏包不参与。
- 游戏包可以在 `content` 里放任意字段；框架升级时更换解释方式，游戏包不受影响。

对应代码事实：`StepResult::content_raw` 的注释即为「content 的透传文本，核心不解析」。

### 3.2 当前框架实际透传的字段（仅供开发参考，不构成约束）

真实剧本的 `content` 出现过这些键：

```
title, source_node_type, ending_code, original_out_targets,
lines, block, off, role, promoted_for_choice, pc
```

`lines[]` 的元素出现过：

```
line, jp, zh, off, source_offs
```

**这些字段列表不是契约的一部分**。它们会随游戏和框架版本变化，任何一方都不得把它们写进校验器硬编码或依赖其存在。新增字段（如 `voice`、`emotion`、`cg_id`）无需通知框架，也无需重新编译。

### 3.3 表现层块内语义与保留命名空间（非核心契约）

- 当前表现层把一个 `presentation` 节点演绎为**一个场景块**：块内台词按 `\n` 顺序逐行演绎，`(node_id, 行号)` 唯一定位一句台词。
- 框架保留 `State.context` 中的 `vn.` 前缀键作为**表现层私有状态**（当前为 `vn.line_node_id` / `vn.line_cursor`）。游戏作者**不得**通过 `set_context` 写该前缀；框架不对其含义作契约承诺，也不因此提升 `format_version`。
- 句级资源事件 `dialogue.lineEvents[]` 属**表现层版本相关约定**，不属于核心契约；核心继续对 `content` 原样不透明透传。
- `content.menuMap`（位于 `content` **根**，与 `interaction` 同级，不在 `interaction` 内）与 `interaction.choiceActions` 同属**表现层版本相关约定**，不属于核心契约；核心不解析这两个字段，`content` 继续原样不透明透传，也不因此提升 `format_version`（仍为 `1`）。
  - `menuMap` 含 `mapAssetId` / `focusAssetId` / `items[]`；`items[].rect` 可为 5 元素 `[style,x1,y1,x2,y2]`（1024×768 源坐标空间，按 `lround` 缩放到 1280×720 输出），也接受 4 元素 `[x,y,w,h]`。
  - `choiceActions` 为字符串数组，与 core `choices` 按 index 对齐；白名单仅 `"load"` / `"quit"`，未知值按普通选项处理。
  - `interaction.cursorSe`（`{ "assetId": string, "volume": number }`）为焦点移动音：方向键切换选项且焦点实际变化时播放一次，恢复路径静默；属表现层版本约定，核心不解析、不提升 `format_version`。

### 3.4 启动链演出字段的解析契约（表现层版本约定，非核心契约）

除节点 `kind: "timed"` 外，以下字段均为 `content` 内的**表现层**约定。`kind` 是核心字段：由加载器 (`graph.cpp:86-89` 白名单) 解析并参与节点分派 (`machine.cpp` 的 `VisitCurrentNode`/`ResumeSuspended`)，其扩展**不**改变 `format_version`、也不改存档字段；其余 `content` 字段核心继续原样不透明透传。缺字段或类型不符按"未声明 / 缺省"处理，不 Fatal，也**不提升 `format_version`（仍为 `1`）**，存档字段不变。宿主测试只覆盖解析与状态决策，像素与听感由 Switch 真机验收。

| 字段 | 解析与缺省 / 容错 | 运行时语义 |
| --- | --- | --- |
| 节点 `kind: "timed"`（核心字段）+ `dialogue.pacing.autoDelayMs`（表现层字段） | `kind` 在核心加载白名单内（`presentation` / `timed` / `router` / `action` / `terminal`），由 `graph.cpp` 解析、`machine.cpp` 分派；`autoDelayMs` 取 `dialogue.pacing` 下的数字毫秒，缺省 / 非数字 / ≤0 / 非有限值 → 表现层按 `-1` 处理（手动推进） | 无 selectable 时挂起 `NeedAdvance` 并按原始 ms 自动逐页提交 `Advance`；有 selectable 时核心返回 `NeedChoice`，自动推进不触发（降级手动选择）；读档 / 回溯恢复后抑制自动推进，玩家读完当前页并推进到下一节点才解除 |
| `scene.background.transition.type` | 可选字符串，严格小写匹配：`fade` / `fadein` 从底色淡入，`crossfade` 新旧交叉，`fadethrough` 旧图淡出到 `color` 纯色再淡入新图（两段各 `durationMs/2`）；未知 / 缺省 / 大小写不符（如 `fadeIn` / `FadeThrough`）一律按 `None` 处理为**瞬切**。不 Fatal，也**不提升 `format_version`（仍为 `1`）**，存档字段不变 | 只在节点切换且 `assetId` 实际变化时触发；读档 / 回溯恢复路径不重放过渡；`durationMs <= 0` 同样瞬切 |
| `scene.background.transition.color` | 可选字符串，解析成功格式 `#RRGGBB` / `rgb(r,g,b)`（分量钳到 `0..255`）；空 / 非法 / 非字符串 → 回退固定底色 `RGB(14,16,26)` | `FadeIn` 与静态背景清屏用该色；`FadeThrough` 用该色（含回退）作为两段之间的纯色衔接色；`CrossFade` 不消费该字段，仍用固定底色 |
| `scene.screenEffects[]` | 数组元素须为对象，逐项解析 `type` / `color` / `durationMs` / `timing`；未知 `type` 静默忽略并节流日志，非法 / 空 `color` 回退白 `#FFFFFF`，`durationMs` ≤0 / 非数字 / 非整数按一帧全亮处理 | 只认严格匹配 `"flash"`：节点进入时入队、全屏色块盖画面但不盖 HUD，alpha 随原始 ms 线性升到 255；多条串行不叠加；`timing` 不消费，只提供 `immediate` 语义，不承诺 `after_ms` / `at_char`；恢复路径不重播 |
| `menuMap.fadeMs` | 可选整数，合法区间 `0..1000000`；负数 / 非整数 / 溢出 → `0`（立即显示） | 贴图模式下底图与 `focusAssetId` 焦点图共用同一 alpha 淡入；choice label 不随之淡入；list 回退路径不受影响；恢复路径不淡入 |
| `scene.stopSeOnEnter` | 可选布尔，缺省 / 非布尔 → `false` | 正常节点进入时调用一次 `AudioSink::stopAllSe()` 停所有 SE（语音保留通道不受影响），随后的本节点 SE / BGM 照常触发；读档 / 回溯恢复路径不调用 |

核心侧对应的不变量：`NeedAdvance` / `NeedChoice` / `Ended` / `Error` 四种 `StepResult::Kind` 不变（timed 复用 `NeedAdvance`，靠 `StepResult.node_kind` 区分）；校验器不因上述字段新增错误码，也不检查 `content` 内部结构。

### 3.5 立绘分层定位的解析契约（表现层版本约定，非核心契约）

`content.scene.characters[]` 的以下字段同为表现层约定。核心继续把 `content` 原样不透明透传，字段缺漏 / 类型不符按「未声明 / 缺省」处理，不 Fatal、**不提升 `format_version`（仍为 `1`）**、存档字段不变。

| 字段 | 解析与缺省 / 容错 | 运行时语义 |
| --- | --- | --- |
| `scene.characters[].x` / `y` | 可选数字，先判有限再钳到 `0..1`；非数字 / 非有限 → 未声明（回退 `0.5` / `1.0`） | 归一化屏幕位置：锚点落在 `(x*屏宽, y*屏高)`；允许负目标坐标（角色可超出屏幕） |
| `scene.characters[].scale` | 可选数字，有限且 `>0` 才生效，钳到 `[0.01,100]`；非法 → `1.0` | 相对纹理**原始像素**的倍数（非目标高度），保证大小脸层不被 body 高放大 |
| `scene.characters[].anchor` | 可选字符串，严格小写九值：`topleft/top/topright/left/center/right/bottomleft/bottom/bottomright`；未知 / 大小写不符 → 未声明（回退 `bottom`） | 纹理上哪个点对齐到 `(x,y)` |
| `scene.characters[].z` | 可选整数，先 64 位读取再窄化到 `int`；非法 / 溢出 → `0`，可为负 | 跨角色绘制顺序，小者先画；同 z 按 `slot` 字典序 |
| `scene.characters[].layers[]` | 可选数组，非数组忽略、非对象元素跳过；每层 `assetId` + 可选 `x/y/scale/anchor`，四项须**整组声明**才生效，否则整组继承角色级 | 层内按数组顺序绘制（后者覆盖前者）；无 layers 且无角色级变换 → 旧路径（等比 720 高、居中底对齐），画面与既有包一致 |

几何换算位于平台无关纯逻辑（`source/presentation/character_layout.h`）：`dst = round((x,y)*屏幕尺寸 − anchor分数*round(纹理尺寸*scale))`；`long long` 中间量防溢出，非法输入返回 0 矩形并跳过绘制。像素正确性由 Switch 真机验收。

### 3.6 平台化收缩契约（表现层版本约定，非核心契约）

框架只提供平台能力（选包、启动、设置、存储后端、字体、音频），游戏专属菜单与数据展示全部归游戏包。核心仍把 `content` 原样不透明透传，不提升 `format_version`（仍为 `1`）。

| 契约 | 收缩后形状 |
| --- | --- |
| 通用标题页 `shell.kTitleItems` | 固定三项：新游戏 / 设置 / 退出；读取 / 鉴赏 / 制作人员不再出现 |
| `ShellMode` / `ShellActionKind` | 仅保留平台模式与 `StartGame`/`Quit`；移除 `LoadGame`/`SaveGame`/`Gallery`/`Credits` |
| 系统动作 `interaction.choiceActions` | 白名单 `quit`、`save:N`、`load:N`（N=0..2 单数字）；无参数 / 越界 / 多位数按普通选项退化 |
| `interaction.platformBindings` | 可选对象：占位符 `"{...}"` → 数据源键；数据源白名单 `slot.<N>.status` / `global.endings` / `global.cgs` / `global.readNodes`（`global.*` 首版返回空串） |
| 存储机制 | `SaveBackend` / `CommitSlotSave` / `LoadSlotSave` / 按包前缀隔离**保留**，由系统动作触发；X 键存档入口移除；框架不再主动收集结局 / CG / 已读 |

框架只做占位符替换与槽位状态查询，不解释游戏语义。替换值由宿主在进入游戏时按当前节点 `platformBindings` 注入 VnView（`source/vnview.cpp`），打字机配置与正文绘制共用同一份替换后行，避免逐字截断错位。

### 3.7 禁止事项

- 核心模块里出现任何具体字段名（`lines`、`zh`、`role` 等）。
- 校验器因为游戏多了字段而报错。
- 框架假设 `content` 是某种固定结构，或依赖字段顺序。

---

## 4. 调用契约：三 API + 四态结果

游戏作者与框架行为层之间只有三个入口函数。

### 4.1 API

```cpp
// 推进到挂起或结束；首次调用与从 Error 恢复都走这里
StepResult StepUntilSuspendOrEnd(Session &session);

// 玩家读完台词后推进，仅在 NeedAdvance 挂起态合法
StepResult SubmitAdvance(Session &session);

// 玩家选择选项，仅在 NeedChoice 挂起态合法
StepResult SubmitPlayerChoice(Session &session, const std::string &edge_id);
```

### 4.2 结果类型

`StepResult::Kind` 四态：

| 状态 | 含义 | 表现层动作 |
| --- | --- | --- |
| `NeedAdvance` | 有台词要展示，等玩家推进 | 显示 `content_raw` 和翻页提示 |
| `NeedChoice` | 有可选项，等玩家选择 | 显示 `choices` 列表 |
| `Ended` | 走到终局 | 显示结局，`ending_id` 有效 |
| `Error` | 非法调用或结构失败 | 显示错误，`status` 有效 |

`StepResult` 的关键字段：`node_id`、`content_raw`、`ending_id`、`choices`、`final_state`、`status`。

### 4.3 规则

- 结果默认构造即为 `Error`，避免未赋值结果被误判为成功。
- 挂起态下不得重复进入节点：`entry_effects` 每条进入路径只应用一次。
- 失败不改变挂起态，调用方可重试或改选其他选项。
- 三 API 的签名与四态语义属于**稳定契约**；变更必须提升 `format_version`。

---

## 5. 剧本图契约

`entry` 指向的剧本图是一份 JSON，其**结构**由框架定义，**内容**由游戏定义。

### 5.1 框架负责的部分（结构合法）

- 顶层字段：`version`、`nodes`、`edges`、`endings`、`declarations`、`entry_node_id`、`global_fallback_target_id`
- 节点：`id`、`kind`（`presentation` / `timed` / `router` / `action` / `terminal`；`timed` 的挂起语义与表现层延时参数见 §3.4）、`entry_effects`、`fallback_target_id`、`ending_id`、不透明的 `content`
- 边：`id`、`source_id`、`target_id`、`mode`（`auto` / `choice`）、`priority`、`guard`、`visibility_guard`、`effects`、`label`、`locked_hint`
- 结局规则：`ending_id`、`priority`、`guard`
- 确定性顺序：`(-priority, decl_index)` 升序

### 5.2 游戏负责的部分（内容创作）

- 节点的文本内容、选项文案、分支逻辑、变量语义、结局含义
- `content` 内的所有字段（见 §3）

### 5.3 校验边界

框架在加载后运行静态校验器，拦截**结构**问题。校验码全集（当前实现）：

```
VERSION_MISMATCH              MISSING_ENTRY_NODE          UNREACHABLE_NODE
INVALID_EDGE_SOURCE           INVALID_EDGE_TARGET         DEAD_END_NON_TERMINAL
ROUTER_WITHOUT_FALLBACK       INVALID_FALLBACK_TARGET     INVALID_GLOBAL_FALLBACK_TARGET
ENTRY_NODE_CYCLE              MULTIPLE_UNCONDITIONAL_AUTO DUPLICATE_CHOICE_LABEL
DUPLICATE_EDGE                LOCKED_WITHOUT_HINT         CHOICE_MISSING_LABEL
UNDECLARED_SYMBOL             INVALID_STATE_REF          INVALID_GUARD_KIND
INVALID_EFFECT_OP
```

- **Error 级**：阻断加载，游戏包必须修复。
- **Warning 级**：允许加载，但可能影响体验。

校验器**不得**校验 `content` 内部结构（§3.2），也不得因具体游戏的字段差异而改动。

#### 运行时校验（包可玩性与图结构）

除上述静态图校验外，框架在运行时还提供两级校验，分级固定：

| 级别 | 码 | 触发条件 | 处理 |
| --- | --- | --- | --- |
| Error（阻断） | `PACK_ENTRY_UNREADABLE` | `manifest.entry` 按包根解析后不可读 | 阻断进入游戏 |
| Error（阻断） | `PACK_NO_FONT` | 三级字体回退全空，或选中的字体 `loadFont` 失败（由框架在字体选择后统一判定，非单包属性） | 阻断进入游戏 |
| Warning（只日志） | `PACK_FONT_UNREADABLE` | `manifest.font` 非空但解析后不可读；索引字体或其他包字体可能兜底 | 仅写日志计数，不阻断 |
| Warning（只日志） | `PACK_ASSET_UNREADABLE` | `manifest.assets` 中某个路径不可读 | 仅写日志计数，不阻断 |

- **图校验在进游戏时执行**：`ValidateGraph` 原样复用上述 19 种码——error 进 Fatal，warning 只日志计数；包选择菜单不预告图结构错误。
- **warning 只日志计数**：所有 warning 汇总为一条 `V1 warnings=N` 写入日志（`sdmc:/game_dev.log`），不写 ShellView、不刷屏、不阻断进入。
- **资源路径按注入的 resolver 解析**：校验模块接收一个路径解析回调，支持带 scheme 的绝对 URI（`sdmc:` / `romfs:`）原样探测，相对路径按包根拼接；框架不自行拼路径，也不在校验模块读大文件内容。
- **玩家可见形态**：坏包（含 Error）在包选择列表带 `[!]` 前缀且不能进入；单包或全坏时启动即进 Fatal 屏，屏上按 `[E] CODE subject` 逐行列出阻断原因（最多 5 条 + 省略提示）。无 TTF 时 Fatal 屏不退回纯色，而是用内置 5x7 点阵画出 ASCII 诊断码与失败路径；游戏与壳层菜单仍要求有效字体，不受此回退影响。
- 以上均为语义追加，`format_version` 仍为 `1`；缺失或类型不符的字段按“未声明”处理，旧包不因此无法启动。
- 运行时校验仍**不解析 `content`**：不检查 `assetId` 在剧本中是否写对，也不检查 dialogue / menuMap / voice / SE 等字段（见 §3）。

---

## 6. 版本兼容矩阵

### 6.1 两个独立的版本号

| 版本 | 归属 | 作用 |
| --- | --- | --- |
| `format_version` | 本契约 | 决定游戏包与框架的对接方式 |
| `version`（剧本图内） | 剧本结构 | 当前为 `3.1`，框架据此校验图结构 |

### 6.2 兼容规则

| 框架 \ 游戏包 | `format_version: 1` | `format_version: 2`（未来） |
| --- | --- | --- |
| 支持 v1 | ✅ 正常 | ❌ 明确报错 |
| 支持 v1+v2 | ✅ 走 v1 路径 | ✅ 走 v2 路径 |
| 只支持 v2 | ❌ 明确报错 | ✅ 正常 |

**核心纪律**：

1. `format_version` 只能递增，语义只能**追加**，不能修改或删除既有字段的含义。
2. 框架必须保留旧版本解析路径，不得"就地升级"旧格式。
3. 框架遇到不支持的版本必须给出明确错误，不静默猜测。
4. `framework_min` 是游戏对框架的下限要求，框架版本低于它时应明确提示。

### 6.3 升级流程

- **框架升级，契约不变**：直接发布，所有游戏无需任何改动。
- **框架升级，契约变化**：`format_version` +1，保留旧路径，旧游戏继续用旧路径运行。
- **游戏升级**：只改游戏包，`format_version` 不变则框架无需改动。

---

## 7. 工程组织

```
framework/                      ← 独立仓库 / 独立版本
  source/core/                  ← 六模块，平台无关
  source/presentation/          ← 表现层，平台无关
  source/platform/{switch,desktop,web}/  ← 平台后端，薄适配层
  tests/                        ← 用 fixture 游戏包测试，不含真实剧情
  docs/framework-game-contract.md

games/                          ← 每个游戏独立仓库 / 独立目录
  game-a/
    manifest.json
    script/story.graph.json
    font/  gfx/  audio/
  game-b/
    ...
```

**框架测试的独立性**：框架侧的测试必须使用一份极小的 fixture 游戏包（几十行剧本），永远不依赖任何真实游戏内容。这样框架升级时不会被某款游戏的数据绑住。

---

## 8. 双方验收标准

### 8.1 框架的验收标准

- [ ] 换一个符合契约的游戏包，框架代码零修改即可运行
- [ ] 核心六模块不出现任何具体游戏字段名或表现层概念
- [ ] 核心与表现层不 include 平台头（`switch.h` / SDL 头只出现在适配层）
- [ ] 三 API 的签名与四态语义保持稳定
- [ ] 静态校验器只检查结构，不检查 `content`
- [ ] 不支持的 `format_version` 给出明确错误
- [ ] 测试用 fixture 包运行，不依赖真实游戏数据

### 8.2 游戏包的验收标准

- [ ] `manifest.json` 字段完整，`format_version` 正确
- [ ] 剧本图通过框架静态校验器（0 Error）
- [ ] 所有资源路径相对包根目录，不依赖框架默认路径
- [ ] `content` 内的字段增删不需要框架改动
- [ ] 声明了正确的 `framework_min`
- [ ] 不依赖任何框架内部实现细节或未声明的行为

---

## 9. 常见问题

**Q：游戏想加一个新效果（比如语音、表情、CG），要改框架吗？**

不需要。把新字段放进 `content`，由框架表现层解释。只要框架当前版本的表现层认识这个字段；如果不认识，就升级框架的表现层——游戏包本身不动。

**Q：框架想换渲染方式（比如 SDL 换别的），要改游戏吗？**

不需要。只要核心继续原样透传 `content_raw`，表现层换实现不影响游戏数据。

**Q：换平台要做什么？**

只实现一个新的平台后端（读资源 + 初始化窗口），几十行代码。框架核心、表现层、游戏包都不动。

**Q：为什么 `content` 必须不透明？**

因为它是框架与游戏之间唯一能"各自演进"的缓冲区。一旦核心开始解析 `lines` 或 `role`，游戏的数据结构就被焊死在框架上，任何一方升级都会牵动另一方。
