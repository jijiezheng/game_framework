# 通用 Galgame 平台总体设计（重构草案）

> 状态：待用户批准。本文是新平台的总体设计，不修改 `2026-12-03-galgame-framework-design.md`。
> 写于 2026-12-04。依据：`docs/framework-game-contract.md`、`docs/HANDOFF.md`、两份开发文档与当日磁盘实测。
> 本文件只定义设计与边界，不含实施计划；批准后另行进入计划与 TDD。

---

## 1. 意图与依据

### 1.1 一句话定位

本项目是**与具体游戏无关的通用 Galgame 平台**。它通过契约加载游戏包；换一个游戏包，就得到另一款游戏。游戏剧本、美术、音频与迁移工具由其他项目生产，不属于本项目。

### 1.2 为什么重构

当前仓库从一次 bring-up 演进而来，混入了具体游戏的数据与平台绑定：

- `main.cpp` 硬编码 `romfs:/script/story.v31.graph.json`；
- `romfs/` 内含有具体游戏的剧本与占位资源；
- `vnview.cpp` 直接依赖 SDL/Switch 输入与音频接口；
- 测试使用内联 JSON 字符串，而非契约 fixture 游戏包。

这些做法能跑通单机演示，但违背 `framework-game-contract.md` 的核心判定标准：**若一次变更需要同时改框架与游戏包，说明契约设计有漏洞**。因此必须先修边界，再补功能。

---

## 2. 目标、非目标、反目标

### 2.1 目标

1. 框架仓库内零真实游戏数据；测试只依赖极小 fixture 游戏包。
2. 框架通过 `manifest.json` 发现并加载任意合规游戏包，框架代码零修改即可换包。
3. 核心与表现层平台无关；平台相关代码收敛到薄适配层。
4. 表现层解释 v3.1 `content` 六模块，按 `assetId` 向资源提供者取素材。
5. 保留现有核心逻辑的稳定性与确定性语义。

### 2.2 非目标

- 不生产、不翻译、不迁移任何具体游戏剧本。
- 不改变核心六模块的错误模型、出边排序或 `content_raw` 透传机制。
- 不在本次重构中实现语音播放；`cv_ogg` 与 Voice 字段留待后续。
- 不实现热点地图选单、视频过场与鉴赏画廊的完整交互细节。

### 2.3 反目标（做到即视为失败）

- 框架中出现具体游戏的台词、角色名、资源文件名或固定路径。
- 为核心增加任何 `content` 字段探测或旧结构回退映射。
- 把资源访问再次绑死在 libnx `romfsMountFromFsdev` 等平台专有 API。
- 为了跑通某一款游戏而同时修改框架与游戏数据。

---

## 3. 约束与不变量

| 类别 | 约束 |
| --- | --- |
| 语言 | C++11；`-fno-exceptions -fno-rtti` |
| 错误模型 | `Status` 错误码 + 输出参数；诊断用函数指针 + `void*` |
| 确定性 | 容器用 `std::map` / `std::set`；出边按 `(-priority, decl_index)` 排序 |
| 核心边界 | `source/core/` 不 include 平台头、不解析 `content`、只透传 `content_raw` |
| 内容边界 | 表现层只认 v3.1 契约字段；未知字段忽略；不做旧结构推断 |
| 版本纪律 | `format_version` 只递增、语义只追加；旧解析路径保留；不支持版本明确报错 |
| 用户拥有文件 | 不修改 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md` |
| 外部项目 | 不修改 `H:/code/rea/smjre/`；游戏资源与迁移由其他项目承担 |
| 数据文件 | 不修改 `romfs/script/` 下剧本；真实数据是否移出仓库需另行授权 |

---

## 4. 方案取舍

### 4.1 重构推进方式

| 方案 | 做法 | 取舍 |
| --- | --- | --- |
| A 原地补丁 | 保留现有目录与真实数据，仅新增 manifest 读取 | 改动小，但仓库仍绑定具体游戏，边界漏洞未修，否决 |
| B 同步重构 | 同时移动/删除真实数据并改代码 | 最干净，但涉及个人目录与游戏包资产的删除/迁移，需要明确授权，暂缓 |
| **C 设计先行（采纳）** | 先写本设计文档冻结边界，批准后按里程碑分阶段实施 | 不动代码与数据即可对齐认知；实施顺序可逐项授权 |

### 4.2 平台边界

| 方案 | 取舍 |
| --- | --- |
| **先实现 `IResourceProvider` 与 manifest 驱动（采纳）** | 先切断框架对具体游戏与 romfs 的依赖，再接表现层；后续平台后端只需实现接口 |
| 仅先剥离平台无关解释层 | 改动小，但资源路径仍绑定具体包，换包需改代码，否决 |

### 4.3 已确认的范围决定

- 本次不修改迁移器，不迁移真实剧本。
- 语音不纳入第一批演出验证。
- 逐句拆分不在本次设计内决定；它属于游戏包的节点粒度策略，平台只定义契约与行为。
- **manifest 扩展**：追加可选 `assets` 字段表达 `assetId → 资源文件` 映射；`format_version` 保持 `1`，按语义追加处理，旧包缺该字段时框架忽略。需同步更新 `framework-game-contract.md`，但旧解析路径保留。
- **真实数据迁出已授权**：把 `romfs/` 中具体游戏的剧本与素材迁到新建独立游戏包目录（建议 `F:/ai/game_dev-gamepack/`），不触碰 `H:/code/rea/smjre/`。框架仓库此后只保留 fixture。
- **游戏发现（我的调用）**：M1 先由平台后端指定单个游戏包；多包枚举与选择界面留到 M4。
- **音频验收（我的调用）**：M3 用假播放回调与 WAV 占位素材验证 cue 调度；真实出声在 M5 平台后端验收。

---

## 5. 架构

### 5.1 两个产物

| 产物 | 内容 | 演进方式 |
| --- | --- | --- |
| 框架 | 核心六模块、平台无关表现层、平台后端、壳层、fixture 包 | 编译一次，所有游戏包受益 |
| 游戏包 | `manifest.json`、剧本图、字体/图片/音频等资源 | 替换包即换游戏，框架不动 |

边界只有三部分：manifest 契约、`content` 不透明透传、三 API + 四态结果。

### 5.2 框架内部结构

```
source/
  core/                     平台无关；状态、guard、校验、状态机、诊断、管理
  presentation/             平台无关；content 解释、演出状态机、SE cue 调度
  platform/                 薄适配层
   iresource_provider.h     资源读取抽象接口
    switch/  desktop/  web/  各平台实现
  shell/                    Boot / Title / Gallery / Settings / Credits
  main.cpp                  组装：加载 manifest → 建 provider → 启动 shell
tests/
  fixture_game/             极小合规游戏包（合成剧本 + 占位资源）
```

**依赖方向**：`core` ← `presentation` ← `shell` ← `main`；`platform` 只被 `main` 与 `shell` 组合进系统。`presentation` 不得 include `assets.h`、`switch.h` 或任何 SDL 头。

### 5.3 游戏包与资源解析

- `manifest.json` 是框架读取游戏包的唯一入口，字段以 `framework-game-contract.md` 为准。
- 资源包使用跨平台格式（ZIP 或自定义 PAK）；平台后端只负责把包挂载成 `IResourceProvider`。
- 表现层通过 `assetId` 向 provider 查询资源；`assetId` 到实际文件的映射写在 manifest 的可选 `assets` 字段中（§4.3），框架只读声明字段，不假设目录结构。
- `framework_min` 不满足或 `format_version` 不支持时必须明确报错，不静默降级。

### 5.4 表现层职责

1. 把 `content_raw` 解析为 v3.1 六视图：`scene` / `audio` / `media` / `dialogue` / `interaction` / `systemFlags`。
2. 维护跨节点累积的舞台状态与系统开关；读档/回溯后提供 `onAfterRestore` 校准入口。
3. 调度 `immediate` / `after_ms` / `at_char` 三类 SE 触发与 `skip` / `play_all` / `play_last` 快显策略，播放动作通过回调注入。
4. 把输入事件翻译成三 API 调用；自身不得决定剧情逻辑。

---

## 6. 契约要点

- **核心不解析 `content`**，只序列化并透传 `content_raw`。
- **校验器只检查图结构**，不得因游戏多了字段而报错。
- **`format_version` 只递增**；语义追加，不改写既有字段含义。
- **fixture 测试**：框架验收必须使用与具体游戏无关的极小包，不依赖真实剧本。
- **验收判据**：换一个符合契约的游戏包，框架代码零修改即可运行。

---

## 7. 当前偏差清单（记录，不在本次直接改动）

以下项与上述设计冲突，后续按里程碑逐项处理：

1. `main.cpp` 硬编码剧本路径，尚无 manifest 加载。
2. `vnview.cpp` 直接依赖 SDL/Switch，表现层尚未平台无关。
3. `romfs/` 内存有具体游戏的剧本与资源，仓库不是纯平台产物；**迁出已授权**（§4.3），按 M0 执行。
4. 测试用内联 JSON 字符串，尚无非真实数据的 fixture 游戏包。
5. `playSe` 仍为日志回调，未接 mixer；scene/audio/media/systemFlags 未接。
6. `docs/galgame-authoring-guide.md` 混写框架内部与具体游戏数据，需拆分定位。

---

## 8. 里程碑重排

原 P5「迁移转换与联调」不属于本项目路线图，删除。新顺序：

| 阶段 | 内容 | 验收 |
| --- | --- | --- |
| **M0 契约固化** | 批准本设计；更新 `framework-game-contract.md` 的 `assets` 字段；把真实数据迁至独立游戏包目录；拆分文档定位；定义 fixture 最小结构 | 设计文档获批，契约字段落地，框架仓库仅剩 fixture 与平台代码 |
| **M1 资源边界** | manifest 加载 + `IResourceProvider` + `assetId` 解析 + 不支持版本明确报错 | 换 fixture 包无需改框架代码 |
| **M2 平台无关表现层** | 从 `vnview` 剥离 content 解释与 cue 调度；平台适配器只做渲染/输入/音频 | 表现层源码无平台头；fixture 上的 110+ 单测通过 |
| **M3 演出闭环** | `scene` / `audio` / `media` / `systemFlags` 的解释与舞台状态机；`onAfterRestore` | fixture 可展示背景、逐句文本；host 测试验证 BGM/SE cue 调度与快进策略（假回调） |
| **M4 壳层** | Boot / Title / Gallery / Settings / Credits，由游戏包驱动；多包枚举与选择界面 | 从启动到标题、鉴赏、设置、回到标题全流程不依赖具体游戏 |
| **M5 平台后端** | Switch / 桌面 / Web 后端各实现 provider、渲染、输入与真实音频输出 | `make clean && make` 通过；切换后端不改框架；fixture 在实机出声 |

M1 与 M2 是前置条件：它们未完成前，不接任何真实游戏数据。

---

## 9. 验收标准

- [ ] 换一个符合契约的游戏包，框架代码零修改即可运行。
- [ ] 核心六模块不出现具体游戏字段名或表现层概念。
- [ ] `presentation/` 不 include 平台头，不调用 SDL/libnx API。
- [ ] 静态校验器只检查结构，不检查 `content`。
- [ ] 不支持的 `format_version` 给出明确错误。
- [ ] 框架测试使用 fixture 包，真实剧本不参与测试。
- [ ] 核心既有 110 个单测保持全过；Switch 交叉编译通过。

---

## 10. 留给实施者的决定

已由本文锁定、不再留给实施者：游戏发现先按单包由平台后端指定（多包选择留 M4）；音频真实输出留 M5，M3 只用假回调验证调度。

以下事项本文有意不锁定，实施计划阶段按实测再定：

- 资源包的具体格式（ZIP 与自定义 PAK 的取舍）。
- 平台后端优先级（桌面先于 Switch，或与 Switch 并行）。
- fixture 包中 SE/BGM 占位素材的生成方式。
- `onAfterRestore` 的快照粒度与存档格式。
- 壳层各界面的具体交互细节。

未经用户批准，不得开始上述任何实施动作。
