# 任务 7 报告：M6 存档、全局鉴赏与回溯管理器

- **状态**：DONE_WITH_CONCERNS
- **提交**：`b8ead9e feat: M6 save rewind and global manager`
- **分支**：`feature/galgame-core`（基线 `3c31f01`）
- **构建环境**：MSVC 19.44 (vcvars64) + Ninja + CMake；host 测试 `/W4 /utf-8 /EHs-c- /GR-` 编译零告警

---

## 1. 实现了什么

### 1.1 文件

| 文件 | 变化 | 行数 |
| --- | --- | --- |
| `source/core/manager.h` | 新增 | 93（git 统计）/ 77（有效行） |
| `source/core/manager.cpp` | 新增 | 564（git 统计）/ 508（有效行） |
| `tests/test_manager.cpp` | 新增 | 564（git 统计）/ 488（有效行） |
| `tests/CMakeLists.txt` | 修改（+2 行：加入 `test_manager.cpp` 与 `manager.cpp`） | — |

### 1.2 简报要求的接口（逐字实现）

```cpp
class SaveBackend {                                       // 平台无关接口
    virtual Status Load(const std::string &key, std::string &out) = 0;
    virtual Status Save(const std::string &key, const std::string &data) = 0;
};
struct GlobalState { std::set<std::string> unlocked_endings, seen_cgs, read_nodes; };
struct RewindStore { std::map<size_t, State> snapshots; };

Status RecordCheckpoint(RewindStore&, size_t step_index, const State&);
Status RewindToStep(Session&, const RewindStore&, size_t target_step_index);
Status CommitSlotSave(SaveBackend&, int slot, const Session&);
Status LoadSlotSave(SaveBackend&, int slot, Session&);
Status CommitEndingToGlobal(SaveBackend&, GlobalState&, const std::string& ending_id,
                            const std::set<std::string>& seen_cgs_from_presentation,
                            const std::set<std::string>& read_nodes_from_core);
```

### 1.3 关键实现要点（对应控制者裁决）

1. **槽位存档内容**：`State`（flags/variables/collections/context/history）+ 游标（`context["current_node_id"]`、`silent_steps`、`suspend_kind`）。
   **不序列化 `Graph`**（指针不可持久化，图由剧本重建）。序列化用仓库已有的 `include/json.hpp`（`nlohmann::ordered_json`，`parse(data, nullptr, false)` 不抛异常接口）。
2. **快照时点**：由 `RewindRecorder` 订阅 `transition_taken` 事件采集 —— 该事件恰好发生在「边 effects 已应用、`current_node_id` 已指向目标、目标节点尚未进入」。
   快照步号 = `state.history.size()`（已消费边数）。
3. **回溯 `RewindToStep`**：恢复快照 → `suspend_kind = None`、`silent_steps = 0` → 截断 `history` → emit `rewind_applied`（payload 含 `target_step_index`、`restored_node_id`）→ 调用 `StepUntilSuspendOrEnd`（目标节点 `entry_effects` 恰好应用一次，**更早节点绝不重放**）。
4. **`read_nodes` 由核心累积**：`ReadNodeCollector` 订阅 `node_entered` 收集节点 id，**核心不解析 `content`**。
5. **`seen_cgs` 由表现层提供**：`CommitEndingToGlobal` 以参数显式传入，核心不产生、不解析。
6. **`GlobalState` 合并**：`CommitEndingToGlobal` 先读回后端已持久化的全局数据，与本次数据做**并集**后再持久化 —— 跨线合并不丢数据。
7. **错误**：全部走 `Status` 返回，未新增任何 `Status` 枚举值，未使用异常，未静默吞错。
8. **核心无平台依赖**：未 include `<SDL2/*>` / `<switch.h>`；`aarch64-none-elf-g++ -std=c++11 -fno-exceptions -fno-rtti -Wall -Wextra` 交叉编译零告警。

### 1.4 简报之外新增的 4 个 API（均有必要性与理由）

| 新增 | 理由 |
| --- | --- |
| `Status LoadGlobalState(SaveBackend&, GlobalState&)` | "全局鉴赏"必须能被读回；没有它跨线合并只能靠调用方自己解析存档文本 |
| `Status RewindToStep(Session&, const RewindStore&, size_t, StepResult&)`（重载） | 简报的三参签名只返回 `Status`，表现层拿不到回溯后节点的 `content_raw`/`choices`/`ending_id`；三参版本委托给它 |
| `class ReadNodeCollector` | 简报要求「`read_nodes` 由核心经 `node_entered` 累积」，需要一个安全的订阅入口（自带集合生命周期，不让调用方管 `void* ctx` 的生命周期） |
| `class RewindRecorder` | 简报要求 checkpoint 采集自 `transition_taken` 事件，需要一个安全的订阅入口 |

---

## 2. 测试与结果

### 2.1 用例清单（简报点名的 7 个 + 1 个补充）

| 用例 | 断言要点 |
| --- | --- |
| `manager_slot_save_roundtrip` | 内存 `SaveBackend` 保存后由**另一个会话**加载，`State` 五字段逐字段一致（含 `Value` 类型）、`silent_steps`/`suspend_kind` 一致、加载后可继续推进到结局 |
| `manager_rewind_restores_snapshot` | 回溯到 step 1：游标回到 `n2`、边 effects 结果 `score` 回到 10、`history` 截断为 1、结果为 `NeedAdvance` |
| `manager_rewind_does_not_replay_earlier_entry_effects` | 回溯后 `n1` 的 `node_entered` 仍为 1 次、`n2` 恰好 2 次、`entry_count` 仍为 2（重放会变成 3） |
| `manager_rewind_target_not_found_returns_error` | 回溯到不存在的 step 返回 `Status::RewindTargetNotFound`，且会话未被半途改动 |
| `manager_unknown_rewind_step_after_truncate_returns_error` | 截断后 step 2/3 不可再回溯；继续推进时旧时间线快照被丢弃 |
| `manager_global_merge_keeps_cross_route_data` | 两条不同线（甲/乙）的结局、CG、已读节点合并后**全部保留**，持久化内容同样包含两条线数据 |
| `manager_rewind_emits_diagnostic` | emit `rewind_applied`，payload 含 `target_step_index=1`、`restored_node_id="n2"` |
| `manager_load_empty_slot_returns_error`（补充） | 空槽位加载返回显式错误码，不静默返回空状态 |

### 2.2 全量套件结果

```
72 个测试，0 个失败，0 处断言失败
```

（基线 64 个用例全部保持 PASS；本任务新增 8 个。）

---

## 3. TDD 证据

### 3.1 RED（步骤 2：`manager.h` 缺失 → 编译失败）

先写 `tests/test_manager.cpp` 并只把 `test_manager.cpp` 加入 `tests/CMakeLists.txt`：

```
cmd /d /c '"H:\Program Files (x86)\VStudio\2022\VC\Auxiliary\Build\vcvars64.bat" >nul && cmake -G Ninja -S tests -B tests/build && cmake --build tests/build'
```

输出：

```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_manager.cpp.obj
FAILED: [code=2] CMakeFiles/core_tests.dir/test_manager.cpp.obj
F:\ai\game_dev\tests\test_manager.cpp(5): fatal error C1083: 无法打开包括文件: "core/manager.h": No such file or directory
ninja: build stopped: subcommand failed.
```

（与简报预期一致：`manager.h` 缺失导致编译失败。）

### 3.2 GREEN（步骤 4：实现后编译并运行）

```
[1/3] Building CXX object CMakeFiles\core_tests.dir\test_manager.cpp.obj
[2/3] Building CXX object CMakeFiles\core_tests.dir\F_\ai\game_dev\source\core\manager.cpp.obj
[3/3] Linking CXX executable core_tests.exe
...
[ PASS] manager_global_merge_keeps_cross_route_data
[ PASS] manager_load_empty_slot_returns_error
[ PASS] manager_rewind_does_not_replay_earlier_entry_effects
[ PASS] manager_rewind_emits_diagnostic
[ PASS] manager_rewind_restores_snapshot
[ PASS] manager_rewind_target_not_found_returns_error
[ PASS] manager_slot_save_roundtrip
[ PASS] manager_unknown_rewind_step_after_truncate_returns_error
...
72 个测试，0 个失败，0 处断言失败
```

干净重建（删除 `tests/build` 后重新 configure + build）后结果一致：72/72 PASS，编译零告警。

### 3.3 变异测试（证明断言能因业务规则变化而失败）

对 `manager.cpp` 逐个注入业务规则破坏并重跑套件：

| 变异 | 结果 |
| --- | --- |
| 回溯不恢复快照（`session.state = session.state`） | 3 个用例转红：`manager_rewind_restores_snapshot`、`manager_rewind_does_not_replay_earlier_entry_effects`、`manager_unknown_rewind_step_after_truncate_returns_error` |
| 回溯不检查历史边界（去掉 `target > history.size()` 判断） | 1 个用例转红：`manager_unknown_rewind_step_after_truncate_returns_error`（3 处断言） |
| 全局提交不与已持久化数据做并集 | 1 个用例转红：`manager_global_merge_keeps_cross_route_data`（6 处断言） |
| 回溯不发 `rewind_applied` 诊断 | 1 个用例转红：`manager_rewind_emits_diagnostic`（3 处断言） |
| 存档漏掉 `collections` 字段 | 1 个用例转红：`manager_slot_save_roundtrip` |
| 加载存档不恢复 `suspend_kind` | 1 个用例转红：`manager_slot_save_roundtrip`（3 处断言） |

变异全部回滚后与变异前基线**逐行 diff 一致**，套件回到 72/72 PASS。

> 附注：另有一次变异「回溯后连推两次 `StepUntilSuspendOrEnd`」**没有**让任何用例转红 —— 这是正确行为：M4 的 `ResumeSuspended` 路径不会二次应用 `entry_effects`，说明"恰好应用一次"由状态机结构保证，而非依赖调用次数。

---

## 4. 修改文件清单

| 文件 | 说明 |
| --- | --- |
| `source/core/manager.h` | 新增：M6 公共接口（`SaveBackend`/`GlobalState`/`RewindStore`/`ReadNodeCollector`/`RewindRecorder` + 6 个简报函数 + 2 个补充函数） |
| `source/core/manager.cpp` | 新增：状态/全局状态 JSON 序列化与还原、槽位存档读写、回溯与检查点记录、诊断事件发出 |
| `tests/test_manager.cpp` | 新增：8 个用例 + 内存 `SaveBackend`、诊断收集器、状态逐字段比较辅助 |
| `tests/CMakeLists.txt` | 修改：加入 `test_manager.cpp` 与 `source/core/manager.cpp` |

未触碰范围外文件（`source/vn.cpp`、`source/main.cpp`、`Makefile`、`source/core/*` 其余文件均未改动）。

---

## 5. 自审发现（已修复）

1. **变异测试残留**：`RewindToStep` 中曾残留一次重复的 `StepUntilSuspendOrEnd(session)` 调用（变异回滚不完整）。发现方式：把当前文件与变异前备份做 `Compare-Object` 逐行比对。已删除重复调用，并确认与基线完全一致。
2. **测试函数超长**：`manager_global_merge_keeps_cross_route_data` 初版 67 行，超出「单函数 ≤ 50 行」。已抽出 `PlayRoute(graph, edge_id)` 辅助函数，测试降到 48 行。
3. **函数长度复核**：脚本扫描全部函数体 —— `manager.cpp` 最长 39 行（`LoadSlotSave`）、`manager.h` 类体内最长 12 行、`test_manager.cpp` 最长 48 行，全部合规。
4. **约束扫描**：`manager.h/.cpp` 中 `throw|try|catch|dynamic_cast|typeid|SDL2|switch.h` 全部零命中；未新增 `Status` 枚举值。
5. **跨编译器**：`aarch64-none-elf-g++ -std=c++11 -fno-exceptions -fno-rtti -Wall -Wextra` 编译 `manager.cpp` 零告警（task 8 的交叉编译步骤不会因本任务失败）。
6. **JSON 异常安全**：`parse(..., allow_exceptions=false)` + `is_discarded()` 判定；`dump` 使用 `error_handler_t::replace`，非法 UTF-8 不会让存档写入 `abort()`（nlohmann 在关闭异常时用 `std::abort()`）。

---

## 6. 疑虑与需要控制者知悉的裁决

1. **`SaveBackend::Load` 的"键不存在"错误码无专用枚举**。`Status` 已冻结且没有通用 NotFound，复用了 `Status::NodeNotFound`（语义为"不存在"），已在 `manager.h` 顶部写明约定。若控制者希望改用别的码，需一行修改 + 一个断言。
2. **简报把 `RewindStore` 定为 `const` 引用，回溯时无法物理删除目标之后的快照条目**。因此"截断"以等价语义实现：
   - `RewindToStep` 拒绝**晚于当前历史长度**的步号 → 一律返回 `Status::RewindTargetNotFound`（这正是控制者要求的可观察行为，已被 `manager_unknown_rewind_step_after_truncate_returns_error` 钉住）；
   - `RecordCheckpoint` 在写入新快照时**物理丢弃**比它更晚的旧快照（时间线被重写）。
   若控制者认为必须在回溯当场物理删除条目，需把签名改成 `RewindStore&`（偏离简报逐字签名），请裁定。
3. **回溯后不可再回溯到"更晚但曾存在"的步**（例如回到 step 1 后不能直接跳回旧的 step 2）。这是控制者裁决的直接推论（"目标之后的快照必须被移除"），但与"可任意回跳到历史任意点"的直觉不同 —— 继续推进后新时间线的同名步会重新可回溯。
4. **`CommitEndingToGlobal` 采用读-改-写**：每次提交先读回后端已持久化的全局数据再合并，保证跨线不丢数据。副作用是**全局存档损坏时结局提交会失败**（错误码原样上报，不静默吞掉，也不覆盖损坏文件）；如需"损坏即重建"策略请裁定。
5. **`ending_id` 为空串时不写入 `unlocked_endings`**（视为没有新结局），已在 `manager.h` 注明。
6. **`ReadNodeCollector` / `RewindRecorder` 的生命周期**：持有 `void* ctx`（指向自身），要求收集器/记录器比诊断总线活得久；`RewindRecorder` 还持有 `Session*`，要求会话在总线停止发事件前不被销毁。已在头文件注明。
7. **`manager_rewind_restores_snapshot` 之外**，简报点名的 7 个用例全部落地；额外补了 1 个空槽位用例（8 个），以及"快照步号 = 已消费边数"这一契约在 `manager.h`/`RecordCheckpoint` 注释中写明（由 `RewindRecorder` 自动满足）。

---

## 7. 验收映射（规格 §13 M6 行）

| 规格要求 | 覆盖用例 |
| --- | --- |
| 回溯恢复快照且更早节点 `entryEffects` 零重放 | `manager_rewind_restores_snapshot`、`manager_rewind_does_not_replay_earlier_entry_effects` |
| `read_nodes` 由核心累积、CG 由表现层上报 | `manager_global_merge_keeps_cross_route_data`（`ReadNodeCollector` 来自核心、`cgs` 来自参数） |
| 跨线全局数据不丢 | `manager_global_merge_keeps_cross_route_data` |
| 槽位存档往返一致 | `manager_slot_save_roundtrip` |
| 回溯越界/历史截断 ⇒ `RewindTargetNotFound` | `manager_rewind_target_not_found_returns_error`、`manager_unknown_rewind_step_after_truncate_returns_error` |
| 回溯可追踪（诊断事件） | `manager_rewind_emits_diagnostic` |
