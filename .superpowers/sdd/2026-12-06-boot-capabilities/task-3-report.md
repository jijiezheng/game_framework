# T3 实施报告：Stage 接线（含 StopSeFn 注入）

- 分支：`feature/boot-presentation-capabilities`
- 提交：`1fbf8f561e4622b529bce57ff307b4a747cac751`（`feat(presentation): wire timed queries and platform stop-SE callback`）

## 改动文件

- `source/presentation/cue.h:32`：新增 `typedef void (*StopSeFn)(void *);`。
- `source/presentation/stage.h`：
  - `:121` 构造在 `voice_context` 后追加 `stop_se = nullptr, stop_context = nullptr`（默认值保留十余处既有 `Stage(...)` 调用）；
  - `:131-133,707-709` `mStopSe`/`mStopContext`/`mTimedRestoreSuppressed` 按声明顺序初始化为 false；
  - `:342-358` `autoAdvanceDelayMs()`：`node_kind=="timed"` + `NeedAdvance` + `auto_delay_ms>0` + 未抑制才返回毫秒数（超 `int` 上限钳 `INT_MAX`），否则 -1；`timedRestoreSuppressed()` 只读查询；
  - `:237` `onAfterRestore` 置抑制 true，不调用 `StopSe`；`:577` 正常 `applyStep` 清 false；`:581-582` 节点进入且 `scene.stop_se_on_enter` 时先于新 SE/BGM 调一次回调。
  - 未加 `flashQueueSize()` / `mapFadeActive()`（T4 范围）。
- `source/vnview.h:42`、`source/vnview.cpp:74,82`：完整注入构造在 `voice_context` 后追加带默认值的 `StopSeFn`/context 并传给 Stage；简版构造继续走默认 `nullptr`。
- `source/platform/platform_backend.h:21`：`AudioSink` 新增纯虚 `stopAllSe()`。
- `source/platform/switch_backend.cpp:109`：`SwitchAudioSink::stopAllSe()` 调 `Mix_HaltChannel(-1)`，channel 0 语音保留通道不受影响。
- `source/main.cpp:239-248,326`：新增 `stopSeCallback` 取 `backend.audio()->stopAllSe()`，作为 VnView 构造实参传入（非 nullptr）。
- `tests/test_switch_backend_contract.cpp:67,84`：`VoiceProbe` 补 `stopAllSe()` 记录计数并加契约用例。
- `tests/test_timed_node.cpp:191-303`：追加 7 个 Stage 级用例（延时返回值/降级、恢复抑制与解除、停音一次、恢复静默）。
- `source/presentation/content.h:591-594`（T2 审查 Minor）：`menuMap.fadeMs` 经 `detail::integer` 后把 `<0` 或 `>1000000`（含超大值回绕）钳到 0；`tests/test_screen_flash.cpp:137` 补解析用例。

## 测试结果

- 基线：`342 个测试，0 个失败`。
- 红（TDD）：新增用例先编译失败（`C2039: autoAdvanceDelayMs/timedRestoreSuppressed 不是 Stage 成员`、`C2661: Stage 无 11 参重载`、`C3668: stopAllSe 未重写基类方法`）。
- 绿（实现后）：`351 个测试，0 个失败，0 处断言失败`（342 + 7 Stage + 1 fadeMs + 1 stopAllSe，零回归）。

## 约束核对

- `source/core/` 表现层字面 grep 为空；`tests/CMakeLists.txt`、`tests/test_main.cpp` 未改；validator 与 `format_version` 未动。
- `grep -rn 'VnView(' source/ tests/` 仅命中 vnview.h/.cpp 的构造/析构与 vnview.cpp 内部委托（main.cpp 使用 `VnView view(...)`，实参已补齐），无遗漏调用点。
- C++11、无异常/无 RTTI 约束保持；未改设计稿与计划文档；Switch 真机构建属 T4 验收，本任务未执行。

T3 结束，未做 T4 及之后任务。

## 审查修复

针对审查发现的 T3 问题，在当前 HEAD `1fbf8f5` 上修复并提交：

- **Critical — `stopAllSe()` 误停语音通道**：`source/platform/switch_backend.cpp:109-118` 去掉 `Mix_HaltChannel(-1)`（它会停掉包括预留语音通道 0 在内的所有通道），改为 `Mix_AllocateChannels(-1)` 取总数后从 `ch = 1` 遍历到 `total - 1`，仅对 `Mix_Playing(ch)` 的通道调 `Mix_HaltChannel(ch)`；注释同步说明 channel 0 由 `Mix_ReserveChannels(1)` 预留、语音完全不受影响。
- **Important — fadeMs 先窄化后判范围**：`source/presentation/content.h:588-606` 保持通用 `detail::integer` 不变（其他字段仍依赖它），在 `parseMenuMap` 内用 `member(*menu, "fadeMs")` 按 64 位读取；`is_number_unsigned()` 先与 `1000000ULL` 比较再赋值，避免超 `LONG_MAX` 时转 `long long` 的实现定义行为；`is_number_integer()` 先判 `0 <= raw <= 1000000LL` 再窄化。非法值保持默认 0。
- **测试补充**：`tests/test_screen_flash.cpp:155` 新增回绕用例（4294967296 的 signed/unsigned 形式、4294967295ULL、4294967296+500、`unsigned long long` 最大值均解析为 0；500 正常；负数/非数字/缺失为 0）；`tests/test_timed_node.cpp:309` 新增 `timed_rewind_keeps_suppression`（`RecordCheckpoint` + `RewindToStep` 真实快照路径后 `onAfterRestore` 抑制自动推进、不重发 StopSe，翻页仍抑制、换节点恢复）；`:349` 新增 `stop_se_called_once_across_pages`（多页 timed 节点只在进入时调一次 StopSe，翻页不重复，换节点各一次）。
- **验证**：红灯 `354 个测试，1 个失败`（`parse_menu_map_fade_ms_wraparound_values_clamp_to_zero` 断言失败）；修复后绿灯 `354 个测试，0 个失败，0 处断言失败`。命令：每 shell 导出 `MSYS_NO_PATHCONV` / `INCLUDE` / `LIB`（MSVC 14.44.35207 + SDK 10.0.26100.0）后 `cmake --build tests/build -j 4` 与 `./tests/build/core_tests.exe`。
- **约束核对**：C++11、无异常/RTTI、core 表现层字面与恢复静默均未改动；未改 `tests/CMakeLists.txt`、`tests/test_main.cpp`、设计稿或计划文档；未做 T4。Switch 真机音频行为无法在 host 测试中编译验证，属 T4 验收范围。
