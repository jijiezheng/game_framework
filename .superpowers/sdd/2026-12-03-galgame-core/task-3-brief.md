## 任务 3：M5 诊断事件总线（最小可订阅实现）

**文件：**
- 创建：`source/core/diag.h`、`source/core/diag.cpp`
- 创建：`tests/test_diag.cpp`；修改：`tests/CMakeLists.txt`

**Interfaces：**

```cpp
struct DiagnosticEvent { std::string type; std::map<std::string,Value> payload; unsigned timestamp_ms; };
using DiagnosticListener = void (*)(const DiagnosticEvent&, void*);
class DiagnosticBus {
 public:
  Status Subscribe(DiagnosticListener listener, void* ctx);
  void Emit(const std::string& type, const std::map<std::string,Value>& payload);
  size_t ListenerCount() const;
 private:
  std::vector<std::pair<DiagnosticListener,void*>> listeners_;
  unsigned depth_ = 0;
};
```

- [ ] **步骤 1：编写失败的测试** `tests/test_diag.cpp`

```cpp
TEST(diag_subscribers_receive_events) // 2 个订阅者都收到，type/payload 一致
TEST(diag_no_subscribers_no_crash)    // 无订阅者 Emit 不崩溃
TEST(diag_reentrant_emit_stops_at_depth_limit) // 订阅者内 Emit，深度达 8 后停止，调用次数 <= 8
```

- [ ] **步骤 2：运行测试验证失败**：预期编译失败（`diag.h` 缺失）。

- [ ] **步骤 3：实现**

`Emit` 用 `depth_` 做重入上限；时间戳只写入事件，绝不参与决策（在 `types.h` 注释中写明）。无异常机制：订阅者必须自行保证不抛；总线不做 try/catch。

- [ ] **步骤 4：运行测试验证通过**：预期 3 个新测试 PASS。

- [ ] **步骤 5：Commit**：`git commit -m "feat: M5 diagnostic bus"`（非 git 则记录跳过）。

---

