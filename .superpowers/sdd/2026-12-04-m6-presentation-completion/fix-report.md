# M6 最终全分支审查修复报告

分支：`m6-presentation-completion`（BASE `7a1126b`）
修复原则：仅处理审查列出的 C1 / I1 与三项已裁定低成本 minor；其余 11 项 parked minor 未动。

## C1 — 首节点为 NeedChoice / Ended / Error 时正文全空

- 定位：`source/vnview.cpp:96` `VnView::load()`。
- 根因：`load()` 只配置打字机与 `(node_id, page)` 基线；`update()` 的
  NeedChoice / Ended / Error 提前返回位于换页检测之前，首帧 `changed == false`，
  无法走 `changed && (...)` 整页全显分支；`renderBody` 用全局序号 0 截断，正文为空。
- 改动：在基线赋值之后，按 `update()` 同一组状态（`NeedChoice` / `Ended` / `Error`）
  调用 `revealAllText()`（`revealAll()` + `revealChars(globalEnd)`），并写明不变量注释。
  未改 `update()` 顺序，未调用 `onInstantReveal`。
- 证据：Switch 三段式构建通过（`SWITCH_EXIT=0`，见下）。SDL 侧运行画面无法在 host 验证；
  需 Switch 实机确认首节点为选项 / 结局时正文可见（见 §14.3 步骤）。

## I1 — `charIndex` 作者约定漏写、0 等价于 1 未测

- `docs/galgame-authoring-guide.md:343` §4.3：新增一行
  `charIndex` 从 1 起表示「显示第几个字符时触发」；写 0 等价于 1（`content.h` 将 <=0 解析为 0）。
- `tests/test_typewriter.cpp:96` `typewriter_char_index_zero_counts_as_first`：
  同一剧本内放 `charIndex:0`（`se_zero`）与 `charIndex:1`（`se_one`）两条 at_char cue，
  断言二者都在首次 `revealChars(1)` 触发、在 `revealChars(2)` 不重复播放。
  移除原 `revealChars(0)` 前置断言：生产路径只在 `revealed >= 1` 时调用 `revealChars`，
  而 cue 的 `char_index <= n` 判定在裸 API `n=0` 时会提前触发 0 号 cue。
  未新增 TEST，测试总数仍为 206。

## Parked minors（仅三项低成本文档 / 防御）

- `docs/galgame-authoring-guide.md:806` §12.5：保留 M2 历史描述与
  “M3 加入快照……” 的 framing，仅把当前 host 用例数 `189` 更正为 `206`。
- `docs/galgame-authoring-guide.md:872` §14.3：新增第 4 步
  “游戏中按 `X` 保存 → 回标题读取该存档 → 确认续播；确认语音出声且 `interrupt_previous` 能打断上一条语音。”
- `source/main.cpp:351` `enterSaveGame()` 后新增防御：`shell.view().mode != shell::ShellMode::SaveGame`
  时立即 `break`，避免 shell 非 Game 态（enterSaveGame 空操作）时存档子循环无有效退出。

## 验证证据

- Host：`cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
  → `206 个测试，0 个失败，0 处断言失败`，`HOST_EXIT=0`。
  构建仅有既有 C4530 警告（已裁定 parked，未改）。
- Switch：`"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make && make clean && make ROMFS=examples/sample_gamepack && make clean && make"`
  → `SWITCH_EXIT=0`（日志 `/tmp/m6_fix_switch.log`；默认包 / 样例包 / 默认包三段均通过）。
- 自审：`git diff --check` 无 whitespace 错误；diff 仅含上述 4 个文件 + 本报告。
- 未验证：SDL 侧首节点选项 / 结局正文显示、Switch 实机存档与语音听感
  （平台限制；构建编译通过，实机步骤已写入 §14.3）。
