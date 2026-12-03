## 任务 7：M6 存档、全局鉴赏与回溯

**文件：**
- 创建：`source/core/manager.h`、`source/core/manager.cpp`
- 创建：`tests/test_manager.cpp`；修改：`tests/CMakeLists.txt`

**Interfaces：**

```cpp
class SaveBackend {  // 平台无关接口，由平台层/测试实现
 public:
  virtual ~SaveBackend() {}
  virtual Status Load(const std::string& key, std::string& out) = 0;
  virtual Status Save(const std::string& key, const std::string& data) = 0;
};
struct GlobalState { std::set<std::string> unlocked_endings, seen_cgs, read_nodes; };
struct RewindStore { std::map<size_t,State> snapshots; };
Status RecordCheckpoint(RewindStore&, size_t step_index, const State&);
Status RewindToStep(Session&, const RewindStore&, size_t target_step_index);
Status CommitSlotSave(SaveBackend&, int slot, const Session&);
Status LoadSlotSave(SaveBackend&, int slot, Session&);
Status CommitEndingToGlobal(SaveBackend&, GlobalState&, const std::string& ending_id,
                            const std::set<std::string>& seen_cgs_from_presentation,
                            const std::set<std::string>& read_nodes_from_core);
```

- [ ] **步骤 1：编写失败的测试** `tests/test_manager.cpp`

```cpp
TEST(manager_slot_save_roundtrip) // 内存 SaveBackend：保存-加载后 State 逐字段一致
TEST(manager_rewind_restores_snapshot) // 回溯后 current_node_id 与变量恢复到目标 step
TEST(manager_rewind_does_not_replay_earlier_entry_effects) // 早期节点 entry_effects 只生效一次（用变量计数断言）
TEST(manager_rewind_target_not_found_returns_error) // 不存在的 step ⇒ Status::RewindTargetNotFound
TEST(manager_unknown_rewind_step_after_truncate_returns_error) // 截断后的 step 不可再回溯（审查重点）
TEST(manager_global_merge_keeps_cross_route_data) // 两次不同线的结局/CG/已读合并后全部保留
TEST(manager_rewind_emits_diagnostic) // emit rewind_applied，payload 含 target_step_index/restored_node_id
```

- [ ] **步骤 2：运行测试验证失败**：预期编译失败（`manager.h` 缺失）。

- [ ] **步骤 3：实现**

快照时点固定为「边 effects 已应用、`current_node_id` 已指向目标、目标 `entry_effects` 尚未应用」。`RewindToStep` 恢复快照、清空 `suspend_kind`、截断 history、emit 诊断，再统一调用 `StepUntilSuspendOrEnd`（目标节点恰好应用一次 `entry_effects`）。`read_nodes` 由核心经 `node_entered` 累积；CG 由参数显式传入，核心不解析 `content`。状态序列化用 `json.hpp` 转成字符串交给 `SaveBackend`。

- [ ] **步骤 4：运行测试验证通过**：预期 7 个新测试 PASS。

- [ ] **步骤 5：Commit**：`git commit -m "feat: M6 save rewind and global manager"`（非 git 则记录跳过）。

---

