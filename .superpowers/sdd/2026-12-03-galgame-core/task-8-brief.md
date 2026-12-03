## 任务 8：端到端集成与跨平台语法校验

**文件：**
- 创建：`tests/test_integration.cpp`
- 修改：`tests/CMakeLists.txt`
- 不修改：`source/vn.cpp`、`source/main.cpp`、`Makefile`（本期 Switch 接入不在范围）

- [ ] **步骤 1：编写集成测试** `tests/test_integration.cpp`

```cpp
TEST(integration_full_playthrough_multi_ending) {
  // 用字符串内嵌的完整剧本图：presentation(台词) -> choice(2 支) -> router(条件) -> terminal(2 个结局)
  // 断言：先 NeedAdvance；提交 choice 后按 guard 分流；router 静默步进；terminal 返回指定 ending_id
  // 断言：整场仅一次 entry_effects（用 var 计数），诊断事件序列包含 node_entered/transition_taken
}
```

- [ ] **步骤 2：运行全部测试**

运行：`cmake --build tests/build && tests/build/core_tests`
预期：所有任务测试 PASS，无 skipped。

- [ ] **步骤 3：无平台头与异常语法检查**

运行：
```
findstr /S /I /C:"SDL2" /C:"switch.h" source\core\*.h source\core\*.cpp
```
预期：无输出（若有输出则失败并移除依赖）。

运行：
```
F:\devkitPro\opt\devkitpro\devkitA64\bin\aarch64-none-elf-g++.exe -std=c++11 -fno-exceptions -fno-rtti -Iinclude -Isource -c source\core\*.cpp
```
预期：所有 `.cpp` 编译无错误（只验证语法，不运行）。产物 `.o` 放在临时目录，不提交。

- [ ] **步骤 4：Commit**：`git commit -m "test: integrate full playthrough and cross-compile check"`（非 git 则记录跳过）。

---

## 自检结果

- **规格覆盖度**：§1–§14 全部有对应任务；M1→T1、M2→T2、M3→T5、M4→T6、M5→T3、M6→T7；数据契约→T4；防偏差清单→T6/T7 测试与 T8 集成测试。
- **步骤扫描**：每步都有确切测试名/断言或确切签名与文件；无"适当处理"类空步骤。
- **类型一致性**：`Status`/`Value`/`StateRef`/`Effect`/`Guard`/`Graph`/`StepResult`/`Session` 在 Interfaces 块中统一定义，后续任务只引用不重定义。
- **审查重点**：6 行均已写入对应任务的钉住测试。
- **比例**：计划只锁定接口、取值与测试，未抄写函数体。
