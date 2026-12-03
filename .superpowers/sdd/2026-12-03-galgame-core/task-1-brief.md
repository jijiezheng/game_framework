## 任务 1：M1 状态模型与原子变更器 + host 验证闭环

**文件：**
- 创建：`source/core/types.h`（仅本任务需要的 `Status`/`Value`/`StateRef`/`Effect`/`State`）
- 创建：`source/core/state.h`、`source/core/state.cpp`
- 创建：`tests/test_harness.h`、`tests/test_main.cpp`、`tests/CMakeLists.txt`、`tests/test_state.cpp`

**Interfaces：**

```cpp
enum class Status { Ok, InvalidStateRef, UnsupportedEffect, TypeMismatch, InvalidGraph,
                    UnknownGuardKind, NodeNotFound, RewindTargetNotFound, InvalidSessionState };
struct Value { enum class Type { Null, Bool, Number, String } type; bool b; double num; std::string str; };
struct StateRef { std::string ns, key; Value default_value; };   // ns: "flag"|"var"|"collection"|"context"
struct Effect { std::string op, key; Value value; };
struct State { std::map<std::string,bool> flags;
               std::map<std::string,Value> variables;
               std::map<std::string,std::set<std::string>> collections;
               std::map<std::string,Value> context;
               std::vector<HistoryEntry> history; };
Status Query(const State&, const StateRef&, Value& out);
Status Apply(const State&, const Effect&, State& out);
Status ApplyAll(const State&, const std::vector<Effect>&, State& out);
```

- [ ] **步骤 1：确认 host 编译器可用**

运行 `g++ --version`（或 `clang++ --version`）。若不可用，尝试安装 MinGW-w64（如 `winget install -e --id MinGW.Win64` 或 MSYS2 `pacman -S mingw-w64-x86_64-gcc`）。若安装失败：记录阻塞、停止声称测试已运行，并继续以交叉编译器做语法检查。

- [ ] **步骤 2：编写失败的测试** `tests/test_state.cpp`

测试名与断言：
```cpp
TEST(state_query_defaults) { // flag 默认 false、var 默认 ref.default_value、collection 默认空集、未知 ns 返回 Status::InvalidStateRef
TEST(state_apply_does_not_mutate_input) { // Apply 后原 State 逐字段不变，out 含新值
TEST(state_set_flag_and_var_ops) { // set_flag/set_var 写入正确类型
TEST(state_add_var_accumulates) { // 同一 effect 连续 ApplyAll 两次，结果等于起始值 + 2*delta
TEST(state_add_remove_item) { // add_item/remove_item 对集合幂等且确定
TEST(state_add_var_on_non_number_returns_error) { // 字符串变量 add_var 返回 Status::TypeMismatch，变量不变
TEST(state_invalid_ref_returns_error) { // 未知 namespace 返回 Status::InvalidStateRef
TEST(state_unsupported_op_returns_error) { // 未知 op 返回 Status::UnsupportedEffect
TEST(state_clone_is_deep) { // 对 clone 修改集合不影响原 State
```

- [ ] **步骤 3：运行测试验证失败**

运行：`cmake -S tests -B tests/build && cmake --build tests/build && tests/build/core_tests`
预期：FAIL（`types.h`/`state.h` 不存在，编译失败）。

- [ ] **步骤 4：实现**

在 `types.h` 定义上述结构；`Value` 用 tagged struct（四个字段，不复用 `json`）。`State` 用 `std::map`/`std::set` 保证确定性遍历。`Apply` 先完整拷贝 `State` 再改副本。未知 op/ns 返回对应 `Status`。函数体不超过 50 行，必要时拆私有辅助函数。

- [ ] **步骤 5：运行测试验证通过**

运行同上命令。预期：9 个测试全部 PASS。

- [ ] **步骤 6：Commit**

`git add source/core tests && git commit -m "feat: M1 state and effect engine"`；若非 git 仓库则记录跳过。

---

