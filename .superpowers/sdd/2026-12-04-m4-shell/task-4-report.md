# Task 4 报告：设置 / 鉴赏 / 制作人员的数据接线

## 实现内容

仅修改 `source/shell/shell.h`（header-only，仍为平台无关），按 brief 逐条接线：

### 设置读写与钳制
- 构造函数调用 `detail::LoadSettings(backend_)`，从 `SaveBackend::Load("settings", raw)` 读取 JSON。
- JSON 字段：`text_speed` / `bgm_volume` / `se_volume` / `auto_advance`；未知字段忽略。
- 读取失败（缺键返回 `NodeNotFound`、其他非 `Ok`、解析失败、顶层非对象、字段类型不符）一律返回 `ShellSettings{}` 默认值；**构造时不调用 Save**，不把错误写回后端。
- 数值字段用 `SettingsJson::parse(raw, nullptr, false)` 无异常解析；先 `is_number_integer()` 判定，再用 JSON 值比较做范围钳制（text_speed 0..3，两个音量 0..100），避免超大整数转 `int` 溢出。
- `Cancel` 离开 Settings 时 `Save("settings", json)` 落盘；四个字段固定写全。
- Settings 页 `items` 为 4 行并随调节刷新；`Left/Right` 按步长 1（文字速度）或 10（音量）调节并钳制；`Confirm` 仅在第 4 项翻转 `auto_advance`。
- `boot` 会重置 `ShellView`，因此显式保留构造时读入的 `settings`，保证共用后端新建 Shell 并 boot 后仍能读到持久化值。

### 鉴赏 / 制作人员 / 槽位显示
- `setGlobalState` 保存状态并立即重建 `gallery_lines`；进入 Gallery 时再次重建。三组行分别为 `结局: <id>` / `CG: <id>` / `已读: <id>`，直接遍历 `std::set` 从而按字符串升序确定排序。
- 选中包决定 `credit_lines`：空 credits 时为两行——包标题 + `框架署名: M4 Shell Framework`；非空时每条 `CreditLine` 一行 `role: name`。`SelectPack` 与进入 Credits 页都会重建。
- 进入 LoadGame 页（及在 LoadGame 页调用 `setSlotOccupancy`）时按占用标志重建三项文案：`槽位 N - 空` / `槽位 N - 已保存`；未调用 `setSlotOccupancy` 时三项全空。

### 约束遵守
- 公共类型/方法签名保持 Task 3 原样，未重命名；新增内容都在 `detail` 或私有成员。
- C++11、无异常、无 RTTI；`source/shell/` 无平台头；仅新增 `<json.hpp>` / `<set>`。
- 为避免与 `pack_index.h` 的 `shell::detail::FindMember`、`json` 冲突，新增辅助使用独立命名 `FindSettingMember` / `SettingsJson`。
- `detail::LoadItems()` 被 `RebuildLoadItems()` 取代后成为死代码，已删除；`kLoadItemCount` 保留。

## 测试与结果

在 `tests/test_shell.cpp` 追加 brief Step 1 指定的 6 个用例，并给测试专用 `MemorySaveBackend` 增加 `load_count` / `save_count` / `last_load_key` / `last_save_key` / `last_saved_data` 调用记录（用于验证「确实读取 settings」与「读取失败不回写」）。

| 阶段 | 命令 | 结果 |
| --- | --- | --- |
| 基线（改动前） | `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe` | 166 个测试，0 失败，0 断言失败 |
| RED | 同上 | 172 个测试，6 失败，25 处断言失败；6 个新用例全部 FAIL |
| GREEN | 同上 | 172 个测试，0 失败，0 断言失败；6 个新用例全部 PASS；退出码 0 |

GREEN 中新用例输出：
```
[PASS] shell_credits_fallback_and_pack_lines
[PASS] shell_gallery_lists_sorted_global_state
[PASS] shell_settings_corrupt_falls_back
[PASS] shell_settings_defaults_and_clamp
[PASS] shell_settings_persist_roundtrip
[PASS] shell_slot_occupancy_and_pack_isolation
172 个测试，0 个失败，0 处断言失败
```

环境：复用 `C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1`（MSVC DevShell + 手工追加 Windows SDK 10.0.22621.0 的 INCLUDE/LIB）；PowerShell 5.1 无 `&&`，按 `if ($LASTEXITCODE -eq 0)` 顺序执行，语义等价。每次命令末尾的 `reg.exe` 安全策略拦截为无害警告，不影响构建与测试。既有 C4530 警告来自 `test_file_save_backend.cpp`，与本任务无关。

## TDD 证据

### RED
命令（含环境初始化）：
```
cmake --build tests/build -j 4
./tests/build/core_tests.exe
```
输出摘要：
```
[FAIL] shell_credits_fallback_and_pack_lines (2 处断言失败)
[FAIL] shell_gallery_lists_sorted_global_state (2 处断言失败)
[FAIL] shell_settings_corrupt_falls_back (2 处断言失败)
[FAIL] shell_settings_defaults_and_clamp (5 处断言失败)
[FAIL] shell_settings_persist_roundtrip (8 处断言失败)
[FAIL] shell_slot_occupancy_and_pack_isolation (6 处断言失败)
172 个测试，6 个失败，25 处断言失败
```
为什么预期失败：此时 `shell.h` 仍是 Task 3 版本——构造函数不读后端、`Left/Right` 为 no-op、`Cancel` 不落盘、`setGlobalState` 只保存、`credit_lines` / `gallery_lines` 恒空、LoadGame 文案不含占用信息。测试直接断言这些待实现行为，因此必然失败；`shell_settings_corrupt_falls_back` 还额外断言 `Load("settings")` 被调用过且失败时不 Save，旧实现不会调用 `Load`。

TDD 过程中的一次测试缺陷修复：最初 `shell_credits_fallback_and_pack_lines` 在 RED 阶段直接下标访问空的 `credit_lines`，触发调试 STL abort（退出码 3、stdout 缓冲未刷新导致输出截断）。在记录 RED 证据前已加上 `if (count >= 2)` 守卫，重跑得到上面的干净 RED 结果。

### GREEN
命令同 RED。输出摘要：构建成功（仅既有 C4530 警告）；6 个新用例全部 PASS；`172 个测试，0 个失败，0 处断言失败`。

## 变更文件

- `source/shell/shell.h`（修改）
- `tests/test_shell.cpp`（追加 6 用例 + 后端调用记录 + 3 个测试辅助函数）

提交：`d6efc34 feat: wire settings, gallery and credits into shell`（2 files changed, 404 insertions(+), 12 deletions(-)）。未触碰 CMake、test_main.cpp 或其他源文件；未提交仓库内既存的未跟踪产物（obj/zip/计划文件等）。

## 自审结论

- 完整性：brief 的 6 个用例名与断言点逐条落实；接口列表要求的构造读取、Cancel 落盘、gallery 排序、credits 兜底/包行、槽位文案全部实现；公共 API 未改名。
- 质量/纪律：无异常、无 RTTI、无平台头；JSON 解析沿用仓库 `parse(raw, nullptr, false)` 惯例；数值钳制用 JSON 比较避免溢出；没有新增 CMake target 或依赖；`detail` 辅助与 `pack_index.h` 无命名冲突。
- 测试 hygiene：每个用例自建后端与 Shell，无共享状态、无文件 IO；损坏用例记录 Save 次数确保「不回写」被真正断言；credits 用例对可能为空的 vector 做下标守卫，避免 RED 阶段 abort；roundtrip 同时断言落盘 JSON 字段名与新 Shell 的读回值。
- 边界一致性：`boot` 保留已读设置；`setSlotOccupancy` 在 LoadGame 页即时刷新；`setGlobalState` 即时刷新鉴赏行；进入子页时重建，避免 `EnterTitle` 清空后视图缺失。

## Concerns

1. brief Step 4 写「6 个新用例 PASS，总计 169 个用例」，但 Step 2/上下文明确 166 个既有测试：166 + 6 = 172。实际为 172 全绿，既有 166 用例未回退。与 Task 2（155 vs 157）、Task 3（163 vs 166）报告中的同类笔误一致，判断为 brief 总数沿用了旧基线。
2. 用例名含 `pack_isolation`，但 brief 只描述了「未调用/调用 setSlotOccupancy 的文案」；本轮按描述实现，未额外构造跨包槽位隔离断言（`boot` 在 Task 3 中本就会把占用标志重置为全空，跨包隔离语义需要额外产品定义）。
3. 鉴赏行与 credits 行的具体文案格式 brief 未规定，本轮选定 `结局/CG/已读` 与 `role: name`、框架署名等固定格式并在测试中精确断言，便于后续平台层渲染对齐；若产品侧另有约定需同步调整。
4. `SaveSettings()` 忽略 `Save` 返回的 `Status`（brief 未要求错误上报）；若后续需要向用户提示落盘失败，应扩展接口而非在此静默处理。

## Round 1 修复（plan-mandated review finding）

### 变更内容

按 controller 裁定，仅把 `tests/test_shell.cpp` 中的用例名 `shell_slot_occupancy_and_pack_isolation` 改为 `shell_slot_occupancy_display`；断言内容、生产代码、CMake / test_main.cpp 接线均未改动。裁定依据：跨包键隔离已由 Task 2 的 `file_backend_prefix_isolates_keys` 覆盖，本任务行为只是槽位占用文案显示；brief Step 1 强制指定旧测试名，缺陷在计划本身，故以改名消除名实不符，不在本用例新增跨包断言。

- 变更文件：`tests/test_shell.cpp`（1 行，`TEST(...)` 名称）
- 覆盖用例：`shell_slot_occupancy_display`（原 `shell_slot_occupancy_and_pack_isolation`）

### 验证命令与结果

命令（PowerShell 5.1 无 `&&`，按 `if ($LASTEXITCODE -eq 0)` 顺序执行，语义等价；含 MSVC + Windows SDK 环境脚本）：
```
. 'C:\Users\Admin\AppData\Local\Temp\m4-shell-env.ps1'; cmake --build tests/build -j 4; if ($LASTEXITCODE -eq 0) { ./tests/build/core_tests.exe }
```
输出摘要：
```
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
[2/2] Linking CXX executable core_tests.exe
TEST_EXIT=0
LAST=172 个测试，0 个失败，0 处断言失败
FAILS=0
RENAMED=1
OLDNAME=0
```
`[PASS] shell_slot_occupancy_display` 出现 1 次，旧名出现 0 次；172/172 全绿。构建仍出现既有 C4530 警告（来自 `test_file_save_backend.cpp`，与本改动无关），末尾 `reg.exe` 安全策略拦截为环境脚本的无害警告。

### 本轮推迟的 Minor（本轮不修）

1. `SaveSettings()` 丢弃 `Save` 返回的 `Status`，未上报落盘失败。
2. 构造函数中的 `RefreshSettingsItems()` 冗余：进入 Settings 页时会再次刷新。
3. 损坏设置只覆盖了 `"{"` 一种形态，未覆盖非对象 / 字段类型错误等其它形态。
4. brief Step 4 的「总计 169」为笔误，实际 172（166 既有 + 6 新增），已在原 Concerns 记录。
