### Task 4: 设置 / 鉴赏 / 制作人员的数据接线

**Files:**
- Modify: `source/shell/shell.h`
- Test: `tests/test_shell.cpp`（追加用例）

**Interfaces:**
- Consumes: Task 3 的 `Shell` / `ShellSettings` / `ShellView`；`GlobalState`（`core/manager.h`）；`CreditLine`（Task 1）。
- Produces: `Shell` 构造时从 `settings_backend.Load("settings", raw)` 读取设置；`Cancel` 离开 Settings 时以 `Save("settings", json)` 落盘；`setGlobalState` 填充 `gallery_lines`；`setSlotOccupancy` 决定 `LoadGame` 项文案；选中包的 `credits` 决定 `credit_lines`，空列表时显示框架署名兜底。

- [ ] **Step 1: 写失败测试**

在 `tests/test_shell.cpp` 追加：
- `shell_settings_defaults_and_clamp`：空后端下四项为默认值；在文字速度项 `Right` 五次后为 3；`Down` 一次后在 BGM 音量项 `Right` 二十次后为 100；`Down` 一次后在 SE 音量项 `Left` 二十次后为 0；`Down` 一次后 `Confirm` 翻转自动推进开关。
- `shell_settings_persist_roundtrip`：调 `Settings` → `Right` → `Cancel`，新建第二个 Shell 共用同后端，`view().settings` 与修改后一致。
- `shell_settings_corrupt_falls_back`：后端预置 `"{"` 后构造 Shell，`view().settings` 为默认值且不崩溃。
- `shell_gallery_lists_sorted_global_state`：`GlobalState` 放入乱序的 endings/cgs/read_nodes，`Gallery` 的三组行按字符串升序。
- `shell_credits_fallback_and_pack_lines`：无 credits 的包显示标题 + 框架署名；有 credits 时行内含 `role` 与 `name`。
- `shell_slot_occupancy_and_pack_isolation`：未调用 `setSlotOccupancy` 时三项均显示空；调用后仅对应项为已保存。

- [ ] **Step 2: 验证 RED**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 6 个新用例 FAIL。

- [ ] **Step 3: 实现**

在 `shell.h` 增加设置读写（JSON 字段 `text_speed` / `bgm_volume` / `se_volume` / `auto_advance`，未知字段忽略）、边界钳制、鉴赏行排序、credits 行生成。设置读取失败一律用默认值，不把错误写回后端。

- [ ] **Step 4: 验证 GREEN**

Run: 同 Step 2。
Expected: 6 个新用例 PASS，总计 169 个用例全绿。

- [ ] **Step 5: Commit**

```bash
git add source/shell/shell.h tests/test_shell.cpp
git commit -m "feat: wire settings, gallery and credits into shell"
```

---

