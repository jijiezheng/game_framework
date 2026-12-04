# Task 5: 边界验收 — 执行报告

- 日期：2026-12-04
- 仓库：`F:/ai/game_dev`，分支 `platform-m0-m1`
- 初始 HEAD：`3e0d767 refactor: move game data out and load entry from manifest`
- 最终 HEAD：`4c37b3d test: verify game-agnostic platform boundary`（空提交）
- 全程未派发子代理；未修改 `H:/code/rea/smjre/`；未修改 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md`；未修改任何框架源码。

---

## Step 1: grep 边界检查

在 `F:/ai/game_dev` 逐条精确执行 brief 中的三条命令。

### 命令 1
```bash
grep -rn "story.v31.graph.json\|kScriptPath" source/ || echo CLEAN
```
输出：
```
CLEAN
```

### 命令 2
```bash
grep -rn "lines\[\]\|legacy_lines\|joinLegacyLines" source/presentation/ || echo CLEAN
```
输出：
```
CLEAN
```

### 命令 3
```bash
grep -rn "#include <SDL2\|#include <switch.h" source/core/ source/presentation/ || echo CLEAN
```
输出：
```
CLEAN
```

结论：三条均输出 `CLEAN`。

> [SUPERSEDED — round 1 fix] 以上三条 grep 输出为人工整理版本；逐字原始输出见文末「附录 A: 原始证据（round 1 fix）」。

---

## Step 2: 换包验证

### 探针位置（仓库外）
`F:/tmp/probe_gamepack_boundary.cpp`（不入 git）。包含 `gamepack/game_pack.h` 与 `platform/filesystem_provider.h`；对 `tests/fixture_game`（相对路径，从仓库根运行）与 `F:/ai/game_dev-gamepack`（绝对路径）分别调用 `LoadGamePack`，打印结果、error、manifest title/entry，再对两者调用 `LoadGraphFromPack`。

最终探针源码使用 `<cstdio>`/`std::printf`（见下方第一次编译的 C4530 说明）。

### 编译命令（第一次，使用 iostream）
```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
export PATH="/h/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/bin/Hostx64/x64:$PATH"
cd /f/ai/game_dev
cl /nologo /TP /W4 /utf-8 /EHs-c- /GR- /O2 -IF:/ai/game_dev/source -IF:/ai/game_dev/include F:/tmp/probe_gamepack_boundary.cpp F:/ai/game_dev/source/core/*.cpp F:/ai/game_dev/source/manifest/manifest.cpp F:/ai/game_dev/source/platform/filesystem_provider.cpp F:/ai/game_dev/source/gamepack/game_pack.cpp /Fe:F:/tmp/probe_gamepack_boundary.exe
```
输出（C4530 来自探针的 iostream 用法，非框架代码；随后改用 printf 消除）：
```
probe_gamepack_boundary.cpp
H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include\__msvc_ostream.hpp(781): warning C4530: 使用 C++ 异常语义，但未启用展开语义。请指定 /EHsc
H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include\__msvc_ostream.hpp(781): note: 模板实例化的位置(源 originating 为...std::basic_ostream<char,std::char_traits<char>> &std::operator <<<std::char_traits<char>>(std::basic_ostream<char,std::char_traits<char>> &,const char *))
F:/tmp/probe_gamepack_boundary.cpp(16): note: 查看正在编译的函数 模板 实例化 std::operator <<... 的引用
diag.cpp
graph.cpp
guard.cpp
machine.cpp
manager.cpp
state.cpp
validator.cpp
manifest.cpp
filesystem_provider.cpp
game_pack.cpp
正在生成代码...
```
（终端回显的中文因控制台代码页显示为乱码；此处按语义转写，退出码 0。）

> [SUPERSEDED — round 1 fix] 本段为人工转写，非原始逐字输出；原始输出见文末「附录 A: 原始证据（round 1 fix）」。

### 编译命令（第二次，同一 cl 调用，改为 printf 后）
命令与上面相同（仅探针源码改为 `<cstdio>`），输出：
```
probe_gamepack_boundary.cpp
diag.cpp
graph.cpp
guard.cpp
machine.cpp
manager.cpp
state.cpp
validator.cpp
manifest.cpp
filesystem_provider.cpp
game_pack.cpp
正在生成代码...
```
退出码 0，无警告。

### 运行命令与精确输出
```bash
cd /f/ai/game_dev && F:/tmp/probe_gamepack_boundary.exe
```
输出：
```
[fixture] root: tests/fixture_game
[fixture] LoadGamePack: true
[fixture] pack error: 
[fixture] title: fixture
[fixture] entry: script/story.graph.json
[fixture] LoadGraphFromPack: true
[fixture] graph error: 
[fixture] nodes: 2, edges: 1, entry_node_id: FIX_01
[external] root: F:/ai/game_dev-gamepack
[external] LoadGamePack: true
[external] pack error: 
[external] title: 催眠術ＲＥ
[external] entry: script/story.v31.graph.json
[external] LoadGraphFromPack: true
[external] graph error: 
[external] nodes: 694, edges: 1057, entry_node_id: PROL_A
```
退出码 0。

> [SUPERSEDED — round 1 fix] 以上 probe 输出为人工整理版本；逐字原始输出见文末「附录 A: 原始证据（round 1 fix）」。

结论：两个包均 `LoadGamePack=true`、`LoadGraphFromPack=true`，error 为空；框架源码无改动，满足「换包零修改」。

---

## Step 3: 全量测试与构建

### Host 测试
```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```
输出：
```
ninja: no work to do.
[PASS] diag_no_subscribers_no_crash
[PASS] diag_reentrant_emit_stops_at_depth_limit
[PASS] diag_subscribers_receive_events
[PASS] diag_unsubscribe_stops_delivery
[PASS] gamepack_advances_to_ending
[PASS] gamepack_graph_preserves_content_raw
[PASS] gamepack_loads_fixture
[PASS] gamepack_missing_script_reports_error
[PASS] guard_and_or_short_circuit
[PASS] guard_bad_ref_propagates_error
[PASS] guard_cmp_bool_flag
[PASS] guard_cmp_numeric_and_string
[PASS] guard_cmp_type_mismatch_is_deterministic
[PASS] guard_contains_collection
[PASS] guard_eval_is_pure
[PASS] guard_not_inverts
[PASS] guard_null_is_true
[PASS] guard_unknown_kind_returns_error
[PASS] integration_full_playthrough_multi_ending
[PASS] integration_rewind_does_not_replay_earlier_entry_effects
[PASS] loader_backfills_var_default_from_declarations
[PASS] loader_decl_index_follows_declaration_order
[PASS] loader_missing_optional_fields_default
[PASS] loader_parses_minimal_graph
[PASS] loader_preserves_opaque_content_semantically
[PASS] loader_rejects_duplicate_ids
[PASS] loader_rejects_invalid_enums
[PASS] loader_rejects_non_string_version
[PASS] loader_returns_error_on_malformed_json
[PASS] machine_advance_without_available_auto_edge_falls_back
[PASS] machine_all_choices_locked_falls_back_with_diag
[PASS] machine_choice_priority_over_auto
[PASS] machine_effect_failure_emits_diagnostic_and_error
[PASS] machine_entry_effect_cannot_hijack_cursor
[PASS] machine_failed_edge_effect_does_not_replay_entry_effects
[PASS] machine_fallback_chain_depth_limit_is_independent_of_silent_steps
[PASS] machine_fallback_cycle_is_detected
[PASS] machine_global_fallback_chain
[PASS] machine_guard_failure_emits_diagnostic_and_error
[PASS] machine_hidden_choice_is_filtered_out
[PASS] machine_hidden_locked_choice_keeps_selectable_choice
[PASS] machine_locked_choice_with_usable_auto_suspends_for_advance
[PASS] machine_long_fallback_chain_reaches_terminal
[PASS] machine_no_available_exit_falls_back
[PASS] machine_no_fallback_target_ends_with_system_dead_end
[PASS] machine_only_hidden_choice_is_never_offered
[PASS] machine_presentation_suspends_for_advance_per_line
[PASS] machine_router_auto_step_and_silent_limit_fallback
[PASS] machine_router_without_edges_falls_back_with_no_available_auto_edge
[PASS] machine_submit_advance_follows_sorted_auto
[PASS] machine_submit_advance_in_wrong_state_returns_error
[PASS] machine_submit_choice_applies_effects_and_advances
[PASS] machine_terminal_ending_rule_failure_returns_error_not_ended
[PASS] machine_terminal_matches_ending_rules
[PASS] machine_terminal_uses_ending_override
[PASS] manager_global_merge_keeps_cross_route_data
[PASS] manager_global_read_failure_does_not_overwrite
[PASS] manager_load_corrupt_format_or_state_returns_error
[PASS] manager_load_corrupt_non_json_slot_returns_error
[PASS] manager_load_corrupt_variable_shape_returns_error
[PASS] manager_load_empty_slot_returns_error
[PASS] manager_load_null_variable_is_valid
[PASS] manager_load_slot_with_unknown_cursor_node_returns_error
[PASS] manager_record_checkpoint_rejects_mismatched_step_index
[PASS] manager_recorder_detach_stops_recording
[PASS] manager_rewind_does_not_replay_earlier_entry_effects
[PASS] manager_rewind_emits_diagnostic
[PASS] manager_rewind_restores_snapshot
[PASS] manager_rewind_target_not_found_returns_error
[PASS] manager_rewind_to_terminal_step_ends_with_ending_id
[PASS] manager_slot_save_roundtrip
[PASS] manager_unknown_rewind_step_after_truncate_returns_error
[PASS] manifest_ignores_unknown_fields
[PASS] manifest_missing_asset_returns_false
[PASS] manifest_missing_entry_returns_error
[PASS] manifest_parses_required_fields
[PASS] manifest_resolves_asset
[PASS] manifest_unsupported_version_returns_error
[PASS] manifest_without_assets_still_loads
[PASS] presentation_cue_at_char_triggers_once
[PASS] presentation_cue_immediate_and_after_ms
[PASS] presentation_cue_instant_reveal_policies
[PASS] presentation_cue_unknown_mode_never_fires
[PASS] presentation_ignores_non_contract_payload
[PASS] presentation_parse_bad_json_is_invalid
[PASS] presentation_parse_v31_content
[PASS] provider_missing_file_returns_false
[PASS] provider_reads_existing_file
[PASS] state_add_remove_item
[PASS] state_add_var_accumulates
[PASS] state_add_var_on_non_number_returns_error
[PASS] state_apply_does_not_mutate_input
[PASS] state_clone_is_deep
[PASS] state_invalid_ref_returns_error
[PASS] state_query_defaults
[PASS] state_set_flag_and_var_ops
[PASS] state_unsupported_op_returns_error
[PASS] validator_accepts_valid_graph
[PASS] validator_choice_missing_label
[PASS] validator_dead_end_non_terminal
[PASS] validator_duplicate_choice_label_is_per_node
[PASS] validator_duplicate_choice_label_warning
[PASS] validator_duplicate_edge_requires_equal_effects
[PASS] validator_duplicate_edge_requires_equal_guards
[PASS] validator_duplicate_edge_warning
[PASS] validator_entry_cycle_warning
[PASS] validator_invalid_effect_op_error
[PASS] validator_invalid_fallback_and_edge_targets
[PASS] validator_invalid_global_fallback_target
[PASS] validator_locked_without_hint_ignores_auto_edges
[PASS] validator_locked_without_hint_warning
[PASS] validator_missing_entry_node
[PASS] validator_multiple_unconditional_auto_counts_literal_true
[PASS] validator_multiple_unconditional_auto_error
[PASS] validator_multiple_unconditional_auto_warns_when_choices_exist
[PASS] validator_no_entry_cycle_on_linear_graph
[PASS] validator_rejects_unknown_guard_kind
[PASS] validator_router_without_fallback_warning
[PASS] validator_single_unconditional_auto_is_fine
[PASS] validator_undeclared_flag_ref_error
[PASS] validator_undeclared_symbol_ns_variants
[PASS] validator_unreachable_node_warning
[PASS] validator_version_mismatch_error
123 个测试，0 个失败，0 处断言失败
```
退出码 0。满足 `0 个失败`。

### Switch 构建
```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1"
```
输出：
```
assets.cpp
main.cpp
textutil.cpp
vnview.cpp
diag.cpp
graph.cpp
guard.cpp
machine.cpp
manager.cpp
state.cpp
validator.cpp
manifest.cpp
filesystem_provider.cpp
game_pack.cpp
linking game_dev.elf
built ... game_dev.nacp
Visiting directories...
Calculating metadata...
Writing F:/ai/game_dev/romfs/.gitkeep to RomFS image...
built ... game_dev.nro
```
退出码 0。产物检查：
```bash
cd /f/ai/game_dev && ls -la game_dev.nro && git check-ignore -v game_dev.nro
```
输出：
```
-rw-r--r-- 1 Admin 197121 9501701 Dec  4 12:40 game_dev.nro
.gitignore:4:*.nro	game_dev.nro
```
`game_dev.nro` 已生成且被 git 忽略。

---

## Step 4: 空记录提交

执行前确认：`git diff --cached --stat` 为空（无暂存内容）；`docs/galgame-authoring-guide.md` 无待提交改动，因此 `git add` 为 no-op。

```bash
cd /f/ai/game_dev && git add docs/galgame-authoring-guide.md && git commit -m "test: verify game-agnostic platform boundary" -m "Verification summary:
- Boundary greps: 3/3 CLEAN (script path, legacy lines, platform headers in core/presentation).
- Two-pack probe: tests/fixture_game (relative) and F:/ai/game_dev-gamepack (absolute) both LoadGamePack=true and LoadGraphFromPack=true; framework source unchanged.
  fixture: title=fixture, entry=script/story.graph.json, 2 nodes / 1 edges, entry_node_id=FIX_01.
  external: title=催眠術ＲＥ, entry=script/story.v31.graph.json, 694 nodes / 1057 edges, entry_node_id=PROL_A.
- Host tests: 123 个测试，0 个失败，0 处断言失败.
- Switch build: exit code 0, game_dev.nro produced (9501701 bytes)." --allow-empty
```
输出：
```
[platform-m0-m1 4c37b3d] test: verify game-agnostic platform boundary
```

提交信息主体已包含两包结果、测试数量与 Switch 结果。

---

## 自检（Self-Review）

```bash
cd /f/ai/game_dev && git log -2 --format='%h %s' && git log -1 --format='%B' && git diff-tree --no-commit-id --name-only -r HEAD && git status --short --branch && git diff --stat && git diff --cached --stat
```
关键输出：
```
4c37b3d test: verify game-agnostic platform boundary
3e0d767 refactor: move game data out and load entry from manifest
...
--- files changed by commit ---
(none above = empty commit)
--- working tree ---
## platform-m0-m1
?? .superpowers/sdd/2026-12-04-generic-platform-m0-m1/
?? .workbuddy-ai/
?? .workbuddy/
?? diag.obj
?? filesystem_provider.obj
?? galgame_framework_v31_source.zip
?? game_pack.obj
?? graph.obj
?? guard.obj
?? machine.obj
?? manager.obj
?? manifest.obj
?? probe_gamepack_boundary.obj
?? probe_v31.obj
?? state.obj
?? validator.obj
--- tracked diff ---
--- staged diff ---
```

> [SUPERSEDED — round 1 fix] 上述「关键输出」含 `...`、`--- files changed by commit ---`、`(none above = empty commit)` 等编辑性标注，系转写而非原始输出，不能单独证明绑定约束；逐字原始输出见文末「附录 A: 原始证据（round 1 fix）」。

结论：
- 提交 `4c37b3d` 为空提交：`git diff-tree --name-only -r HEAD` 无输出。
- 无已跟踪文件改动（`git diff --stat` 为空），无暂存文件（`git diff --cached --stat` 为空）。
- 未暂存任何 scratch 文件；`.superpowers/`、`.workbuddy*/`、`*.obj`、`galgame_framework_v31_source.zip` 均保持未跟踪。
- 探针仅存在于仓库外 `F:/tmp/`（`probe_gamepack_boundary.cpp` / `.exe`），未入 git。

说明（非阻塞）：由于 MSVC 默认把目标文件写到当前工作目录，探针编译在仓库根重新生成了若干未跟踪 `*.obj`（其中 8 个覆盖已有 scratch，另新增 `filesystem_provider.obj`、`game_pack.obj`、`manifest.obj`、`probe_gamepack_boundary.obj`）。全部为可再生的未跟踪构建产物，未参与提交，未触碰任何已跟踪文件。

---

## 最终结论

- Status: DONE
- Commit: `4c37b3d` — `test: verify game-agnostic platform boundary`
- 验证摘要：三条 grep 均 CLEAN；两包 `LoadGamePack`/`LoadGraphFromPack` 全部 true 且框架零改动；host 测试 123 个、0 个失败、0 处断言失败；Switch 构建退出码 0 并生成 `game_dev.nro`。
- Concerns: 仅上述未跟踪 `*.obj` scratch 被探针编译重新生成（无 tracked 改动、未暂存）。
- 报告路径：`F:/ai/game_dev/.superpowers/sdd/2026-12-04-generic-platform-m0-m1/task-5-report.md`

---

## 修复记录（round 1 of 5）— 原始证据补录

### What changed
- 仅编辑本报告（`.superpowers/.../task-5-report.md`，未跟踪 scratch）。上文 Step 1 三条 grep、Step 2 第一次 cl 编译转写段、Step 2 probe 运行段、Step 4 自检「关键输出」段均已标注 `SUPERSEDED`，历史内容未删除。
- 追加「附录 A: 原始证据（round 1 fix）」：其中命令输出由 shell 重定向逐字写入本报告，未经人工转写、删节或重排；空输出由相邻命令标题自然呈现（即两个标题之间无任何行）。
- 未修改框架源码、文档或 git 历史；未创建新提交；未暂存任何文件。

### Covering commands（均为聚焦重跑，未重跑 host 全量测试与 Switch 构建）
1. `git status --short --branch`
2. `git diff --cached --stat`
3. `git diff --stat`
4. `git log -1 --format='%B'`
5. `git diff-tree --no-commit-id --name-only -r HEAD`（空提交补强证据）
6. 三条 Step 1 边界 grep（原命令逐字）
7. `F:/tmp/probe_gamepack_boundary.exe`（cwd `F:/ai/game_dev`，二进制仍在则运行）

以上命令与逐字输出见下方附录 A。

### 附录 A: 原始证据（round 1 fix）

以下代码块内容直接由命令重定向追加，非人工转写。
```text
$ git status --short --branch
## platform-m0-m1
?? .superpowers/sdd/2026-12-04-generic-platform-m0-m1/
?? .workbuddy-ai/
?? .workbuddy/
?? diag.obj
?? filesystem_provider.obj
?? galgame_framework_v31_source.zip
?? game_pack.obj
?? graph.obj
?? guard.obj
?? machine.obj
?? manager.obj
?? manifest.obj
?? probe_gamepack_boundary.obj
?? probe_v31.obj
?? state.obj
?? validator.obj
$ git diff --cached --stat
$ git diff --stat
$ git log -1 --format='%B'
test: verify game-agnostic platform boundary

Verification summary:
- Boundary greps: 3/3 CLEAN (script path, legacy lines, platform headers in core/presentation).
- Two-pack probe: tests/fixture_game (relative) and F:/ai/game_dev-gamepack (absolute) both LoadGamePack=true and LoadGraphFromPack=true; framework source unchanged.
  fixture: title=fixture, entry=script/story.graph.json, 2 nodes / 1 edges, entry_node_id=FIX_01.
  external: title=催眠術ＲＥ, entry=script/story.v31.graph.json, 694 nodes / 1057 edges, entry_node_id=PROL_A.
- Host tests: 123 个测试，0 个失败，0 处断言失败.
- Switch build: exit code 0, game_dev.nro produced (9501701 bytes).

$ git diff-tree --no-commit-id --name-only -r HEAD
grep -rn "story.v31.graph.json\|kScriptPath" source/ || echo CLEAN
CLEAN
grep -rn "lines\[\]\|legacy_lines\|joinLegacyLines" source/presentation/ || echo CLEAN
CLEAN
grep -rn "#include <SDL2\|#include <switch.h" source/core/ source/presentation/ || echo CLEAN
CLEAN
$ F:/tmp/probe_gamepack_boundary.exe
[fixture] root: tests/fixture_game
[fixture] LoadGamePack: true
[fixture] pack error: 
[fixture] title: fixture
[fixture] entry: script/story.graph.json
[fixture] LoadGraphFromPack: true
[fixture] graph error: 
[fixture] nodes: 2, edges: 1, entry_node_id: FIX_01
[external] root: F:/ai/game_dev-gamepack
[external] LoadGamePack: true
[external] pack error: 
[external] title: 催眠術ＲＥ
[external] entry: script/story.v31.graph.json
[external] LoadGraphFromPack: true
[external] graph error: 
[external] nodes: 694, edges: 1057, entry_node_id: PROL_A
```
