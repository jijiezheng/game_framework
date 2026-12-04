# Task 6 报告：文档同步与最终复验

## 变更内容

仅修改 `docs/galgame-authoring-guide.md`，未触碰产品代码、其它文档或测试。

- `docs/galgame-authoring-guide.md:25`：把“真实包加载留到 M5”改为 M4 起已通过 `packs/index.json` 挂载，样例包可用 `make ROMFS=examples/sample_gamepack` 验证。
- `docs/galgame-authoring-guide.md:58`：同上修正运行时资源根的表述，保留 `romfs/` 仅 `.gitkeep` 的事实。
- `docs/galgame-authoring-guide.md:642`：实机验证条目改为“M1 时的默认包停止于 manifest，M4 起真实包由 `packs/index.json` 挂载，M5 音频步骤见 §14”。
- `docs/galgame-authoring-guide.md:785-789`：归属列不再把渲染/逐字/立绘/video/淡入指向“M5 平台后端”；真实音频改为 M5 已交付（SDL_mixer 播放 BGM/SE）。
- `docs/galgame-authoring-guide.md:839-865`：新增 §14“平台后端与 M5 边界”，写明 Switch 真后端的平台头隔离（`switch.h`/hid/romfs/sdmc 只在 `source/platform/switch_backend.{h,cpp}`）、SDL_mixer 真实 BGM/SE、`text_speed` 为节奏倍率而非逐字、`auto_advance` 仅 `NeedAdvance` 生效、进入/离开游戏各同步一次 BGM、桌面/Web 后端与逐字/立绘/video/淡入归 M6 或后续，以及完整实机验证步骤（样例包构建 → 拷 `.nro` → hbmenu 按住 R → 确认 BGM/SE 出声 → Plus 返回标题后 BGM 停止 → 读档恢复后 BGM 继续）。

## 验证命令与结果

| 项目 | 命令 | 结果 |
| --- | --- | --- |
| host 全量 | 先 dot-source `C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1`（MSVC + Windows SDK，见 m4-shell/task-2-report.md），再 `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`（PowerShell 以 `;` + `if ($LASTEXITCODE -eq 0)` 等价串联） | `ninja: no work to do`；`189 个测试，0 个失败，0 处断言失败`；`FINAL_EXIT=0` |
| Switch 默认构建（brief Step 2） | `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"` | `SWITCH_EXIT=0`；含 `switch_backend.cpp`，产出 `game_dev.nro`，无编译告警 |
| §14 样例包构建复核 | `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make ROMFS=examples/sample_gamepack"` | `SWITCH_SAMPLE_EXIT=0`；样例包的 wav/otf/png/manifest/script 均写入 RomFS |
| 恢复默认产物 | `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"` | `SWITCH_DEFAULT_RESTORE_EXIT=0`；RomFS 只写入 `romfs/.gitkeep` |
| 文档 diff | `git diff --check -- docs/galgame-authoring-guide.md` | 通过，无空白错误 |
| 分层/契约 | `git status --short romfs/` | 空；`romfs/` 受 git 管理的内容仅 `.gitkeep`（另有空目录 `romfs/snd`，为先前遗留、未被 git 跟踪） |

## 提交

`32e8e34 docs: record M5 platform backend boundary and switch verification`

`git show --stat HEAD`：仅 `docs/galgame-authoring-guide.md`，33 insertions / 8 deletions。

## 自审结论

- 与 brief Step 1–3 及控制器裁定逐条对齐：三处过时表述、§12.4 归属表、§14 全部要点均已落地；未修改其它段落。
- `grep` 复查目标区域不再出现“留到 M5”；§14 明确区分 M5 已交付的真实音频与仍未交付的渲染效果。
- 无产品代码、测试或其它文档变更；未新增 host 测试；manifest `format_version` 与存储键未受影响。
- 全量 host 189/189、Switch 默认/样例构建均退出 0；工作区中先前存在的未跟踪 `.obj` / `.superpowers` 等文件均未 stage。

## Concerns

1. 实机运行未执行：本任务按 brief 要求只做构建与文档记录，§14 已给出硬件验收步骤；BGM/SE 听感、Plus 停止与读档续播需在实际 Switch 上确认。
2. host 环境脚本初始化时触发 `reg.exe` 安全策略拦截提示（既有问题），不影响 MSVC 环境注入与测试结果。
3. 指南中其它历史性描述（如 §4.3 / §12.2 的 M3 时点陈述）按控制器“其余保持不变”要求未改；§14 给出了 M5 当前边界以免误读。

## Final review fix wave

按控制器裁定，一条波次内修复 4 项：finding 1/2 为 Important 且承重，finding 3/4 为顺带修复的 Minor；其余 Minor 一律推迟。

### Finding 1（Important）：非循环 BGM 自然结束后同名请求被吞

- 原问题：`source/platform/switch_backend.cpp:45` 去重只看 `active_` 路径，`loop=false` 的 BGM 结束后 `active_` 未清，再次请求同名 BGM 会被跳过，导致全程无声。
- 改动：
  - `source/platform/bgm_dedup.h:5-18`：新增 4 参数重载 `ShouldPlayBgm(requested, active, play, music_playing)`，返回 `!(play && music_playing && !requested.empty() && requested == active)`；保留原 3 参数签名并委托给新重载、`music_playing=true`，既有调用方行为不变。
  - `source/platform/switch_backend.cpp:47`：`playBgm` 去重调用传入 `Mix_PlayingMusic() != 0`，音乐已停时不再吞掉同名重播请求。
  - `tests/test_switch_backend_contract.cpp:26-30`：新增 `switch_backend_ended_bgm_is_replayed`，断言 `ShouldPlayBgm("a.wav", "a.wav", true, false) == true`。
- 覆盖用例：`switch_backend_ended_bgm_is_replayed`（新）；`switch_backend_same_bgm_is_deduped`、`switch_backend_new_bgm_is_played`、`switch_backend_stop_is_always_applied`、`switch_backend_empty_request_never_plays`（验证 3 参数签名回归不变）。全部 PASS。

### Finding 2（Important）：`sdmc:` 仍硬编码在 `source/main.cpp`

- 原问题：`storageWritable()` 固定探测 `sdmc:/game_dev_write_probe.tmp`，桌面/Web 后端会探测失败并静默退化为内存存档，违背 spec §1「存储路径不再硬编码」。
- 改动：
  - `source/main.cpp:33`：删除 `kProbeFilePath` 常量。
  - `source/main.cpp:85-94`：`storageWritable(const std::string &probe_path)` 改为按参数探测与清理。
  - `source/main.cpp:452`：调用点改为 `storageWritable(save_path + ".write_probe.tmp")`，路径由 `backend.saveFilePath()` 派生。
- 覆盖检查：`grep -n 'sdmc:' source/main.cpp` 无匹配；三次 Switch 构建均通过，确认 Switch 后端仍能从自身 `saveFilePath()` 得到可写探测路径。该逻辑在 `main.cpp`，host 套件不编译该文件，无独立 host 用例。

### Finding 3（Minor，pulled in）：`LoadGraphFromPack` 失败且 `err` 为空时 Fatal 文案为空

- 原问题：`source/main.cpp:279` 直接把空 `err` 赋给 `fatal_message`，`runGame` 返回 false 后主循环静默退出（code 0）而非 Fatal。
- 改动：`source/main.cpp:278` 改为 `fatal_message = err.empty() ? "剧本图加载失败" : err;`，与既有 `view.load` 的兜底措辞一致；未改控制流。
- 覆盖检查：`git diff --check` 通过；三次 Switch 构建通过。该分支在 `main.cpp`，host 套件不覆盖，无独立 host 用例。

### Finding 4（Minor，pulled in）：§12.5 测试规模 150 与 189 不符

- 改动：`docs/galgame-authoring-guide.md:793` 将 `150 个用例、0 失败` 更新为控制器指定的 `189 个用例、0 失败`，其余句子含义不变。
- 覆盖检查：文档 diff 仅此一行；本轮另新增 1 个 host 用例，故全量复验总数为 190/190（189 基线 + 1）。

### 验证命令与输出摘要

| 项目 | 命令 | 输出摘要 |
| --- | --- | --- |
| host 全量（MSVC 包装） | `$ErrorActionPreference='Stop'; . 'C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1'; cmake --build tests/build -j 4; $BUILD_EXIT=$LASTEXITCODE; if ($BUILD_EXIT -eq 0) { & ./tests/build/core_tests.exe; $TEST_EXIT=$LASTEXITCODE } else { $TEST_EXIT=-1 }; "BUILD_EXIT=$BUILD_EXIT"; "TEST_EXIT=$TEST_EXIT"` | 仅重编 `test_main.cpp` 并链接；`190 个测试，0 个失败，0 处断言失败`；`BUILD_EXIT=0`、`TEST_EXIT=0`；新用例 `switch_backend_ended_bgm_is_replayed` 与既有 4 个 BGM 去重用例均 PASS。MSVC STL 的 C4530 警告为既有配置（未启用 `/EHsc`），不影响结果。 |
| Switch 默认构建 1 | `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"` | `SWITCH_DEFAULT_EXIT=0`；含 `switch_backend.cpp`，RomFS 仅写入 `romfs/.gitkeep`，产出 `game_dev.nro`。 |
| Switch 样例包构建 | `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make ROMFS=examples/sample_gamepack"` | `SWITCH_SAMPLE_EXIT=0`；样例包 wav/otf/png/manifest/script 均写入 RomFS，产出 `game_dev.nro`。 |
| Switch 默认构建 2（恢复产物） | `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"` | `SWITCH_DEFAULT_RESTORE_EXIT=0`；RomFS 仅写入 `romfs/.gitkeep`，产出 `game_dev.nro`。 |
| 硬编码检查 | `grep -n 'sdmc:' source/main.cpp` | 无输出（无匹配）。 |
| 改动健全性 | `git diff --check` | 通过；仅有 Git 对 LF→CRLF 的工作区提示。 |

### Deferred（按控制器要求未修）

- `Mix_VolumeChunk` 改变缓存 chunk 的全局音量。
- `log_started_` 在 `fopen` 成功前翻转为 `true`。
- `Mix_OpenAudio` 失败时未释放 SDL 音频子系统。
- contract-only `vnview` 测试。

### Concerns

1. 未做 Switch 实机运行：本轮按裁定只做 host 全量与三次 Switch 构建，BGM 自然结束后重播的听感仍需在真机确认。
2. §12.5 按控制器指定记录 189/189 基线；本轮新增用例后全量复验为 190/190，两者差异即该新增用例。
3. host 环境脚本初始化时仍触发 `reg.exe` 安全策略拦截提示（既有问题），未影响 MSVC 环境注入与测试结果。
