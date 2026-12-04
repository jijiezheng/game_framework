# 仓库内极简样例资源包（短设计）

## 意图

本项目是与具体游戏无关的通用 Galgame 平台。仓库内需要一个**自包含、极小的合规游戏包**，用来反复验证“框架按契约工作”：换上这个包，核心状态机、manifest 资源解析与文本表现应能跑完整条流程；任何改动若破坏契约，冒烟验证应立即失败。

它不是游戏内容，也不是真实剧本的副本——真实数据已迁至独立包 `F:/ai/game_dev-gamepack/`。

## 目标

- 在 `examples/sample_gamepack/` 放一个完整游戏包：`manifest.json` + 极小剧本 + 最小占位资源（背景图、语音/SE 短 WAV、可做 ASCII 文本渲染的小字体）。
- 剧本覆盖一次完整流程：入口 → `presentation`（逐句推进）→ `auto` 边 → `choice`（可选与锁定两项）→ `guard` / `effect` → `terminal` 结局结算。
- 提供两条可重复验证命令：host 冒烟测试（加载样例包并跑到结局）与 Switch 构建（把样例包作为 RomFS 打包成 nro）。
- 样例 `content` 声明 v3.1 六模块字段，验证解析器能识别；渲染与发声仍属后续里程碑。

## 非目标

- 不包含任何真实游戏剧本、立绘、字体或音频；不复制独立游戏包内容。
- 不实现 `scene` / `audio` / `media` 的真实渲染与播放（M2/M3 范围）。
- 不修改 `format_version`、不新增契约字段、不碰迁移器。

## 约束

- C++11、`-fno-exceptions -fno-rtti`；错误用状态/布尔 + 错误串，不用异常。
- `source/core/` 不 include 平台头、不解析 `content`；`source/presentation/` 不依赖 SDL/Switch/libnx。
- 不修改已迁出的真实游戏包；不新增 `tests/CMakeLists.txt` 中的 `graph_check` target。
- 样例文本用 ASCII，以 tiny 字体保持资源包“极简”；CJK 字体由真实游戏包自行提供。

## 方案取舍

1. **示例包 + 端到端冒烟验证（选用）**：样例包独立于测试 fixture，host 验证与实机打包都可重复执行。代价：只验证解析和流程，M3 之前不真正出声/显示立绘。
2. 示例包 + 同步补齐最小演出：能真正看到画面、听到 SE，但属于 M2/M3，需要另写设计与计划。
3. 只扩展 `tests/fixture_game/`：改动最小，但没有可独立换包运行的样例，实机也无法直接验证。

## 已定细节

- 目录：`examples/sample_gamepack/`，含 `manifest.json`、`script/story.graph.json`、`gfx/bg/`、`audio/`、`font/`、`README.md`（说明它只用于验证）。
- manifest：`format_version=1`、`title="sample"`、`entry="script/story.graph.json"`、`font="font/sample.otf"`（由 OFL 授权的 Noto Sans SC 子集化而来，附许可文本）、`bg_dir`、`audio_dir`、`assets` 映射（背景图、BGM、SE）、`framework_min="3.1.0"`。
- 剧本：极小有向图，节点覆盖 `presentation`/`router`/`terminal`；边覆盖 `auto` 与 `choice`，含 `guard` / `visibility_guard` / `locked_hint` / `effects` / `priority`；有一个锁定选项、一个可选选项，结局唯一。
- 资源：程序生成的小 PNG、极短 WAV、极简可渲染 ASCII 的 TTF；总量控制在几十 KB 级。
- host 验证：新增 `tests/test_sample_pack.cpp`，作为 `core_tests` 源文件直接加入（不改 `graph_check`）。从仓库根相对路径加载样例包，断言 `LoadGamePack` / `LoadGraphFromPack` 成功、`ResolveAsset` 能定位资源；按 `NeedAdvance → … → NeedChoice → … → Ended` 推进，断言选项可见/锁定状态、`content_raw` 中的 `dialogue` 与 SE 声明、结局 ID。
- 实机验证入口：`make clean && make ROMFS=examples/sample_gamepack`，产物 nro 内含样例包；`romfs/` 保持只有 `.gitkeep`，不暂存中间文件。
- 文档：在 `README.md` / `docs/galgame-authoring-guide.md` 写明样例包用途与两条验证命令。

## 留给实施者

- 具体节点/边 ID 与断言细节按现有加载器与校验器实测确定；若 `ROMFS` 命令行覆盖在本机 libnx 规则下无效，改用临时暂存脚本并在结束时清理，保持 `romfs/` 干净。
- 占位资源生成方式（Python 标准库或仓库内脚本）由实施者选择，但不得引入新运行依赖。
