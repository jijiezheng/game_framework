### Task 2: 平台层文件 SaveBackend

**Files:**
- Create: `source/platform/file_save_backend.h`、`source/platform/file_save_backend.cpp`
- Modify: `tests/CMakeLists.txt`（源文件列表追加一项）、`tests/test_main.cpp`（追加 include）
- Test: `tests/test_file_save_backend.cpp`（由 `test_main.cpp` 直接 include）

**Interfaces:**
- Consumes: `SaveBackend`（`source/core/manager.h`）三方法；`Status::NodeNotFound` 表示键不存在，`Status::InvalidSessionState` 表示内容损坏。
- Produces:
  ```cpp
  class FileSaveBackend : public SaveBackend {
  public:
      FileSaveBackend(const std::string &file_path, const std::string &key_prefix);
      Status Load(const std::string &key, std::string &out) override;
      Status Save(const std::string &key, const std::string &data) override;
      Status Exists(const std::string &key, bool &out) override;
  };
  ```
  存储为 `file_path` 指向的**单个 JSON 文件**：`{"<key_prefix><key>": "<data>"}`。文件不存在视为空存储；JSON 解析失败返回 `InvalidSessionState`；`Load` 缺键返回 `NodeNotFound`；`Exists` 缺键置 false 并返回 `Ok`。
  单文件存储是本计划的实现选择：仍满足设计文档的“可配置基路径 + 可选键前缀”，但避免了 Switch 上创建多层目录与键转义。

- [ ] **Step 1: 写失败测试**

新建 `tests/test_file_save_backend.cpp`，用固定路径 `tests/build/save_backend_test.json`，每个用例开头 `std::remove(path)`：
- `file_backend_save_load_exists_roundtrip`：`Save("global","x")` 后 `Load` 得 `"x"`、`Exists` 为 true。
- `file_backend_missing_key_returns_node_not_found`：`Load("slot_0")` 返回 `NodeNotFound` 且 out 不变。
- `file_backend_prefix_isolates_keys`：两个 backend 同文件不同前缀（`packs/a/`、`packs/b/`）各存 `slot_0`，互不覆盖。
- `file_backend_corrupt_file_returns_invalid_session_state`：手工写入 `"not json"`，`Load`/`Exists` 返回 `InvalidSessionState`。
- `file_backend_bad_path_reports_error`：路径指向不存在目录时 `Save` 返回非 `Ok`，应用可据此降级（本用例只断言返回值）。

- [ ] **Step 2: 验证 RED**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 5 个用例 FAIL 或编译失败（类不存在）。

- [ ] **Step 3: 实现**

按 Interfaces 实现；读写用 `std::ifstream` / `std::ofstream` 与 `json::parse(raw, nullptr, false)`，不使用异常；写失败时直接返回错误码，不修改内存状态。`tests/CMakeLists.txt` 追加 `../source/platform/file_save_backend.cpp`；`tests/test_main.cpp` include 区追加 `#include "test_file_save_backend.cpp"`。

- [ ] **Step 4: 验证 GREEN**

Run: 同 Step 2。
Expected: 5 个新用例 PASS，总计 155 个用例全绿。

- [ ] **Step 5: Commit**

```bash
git add source/platform/file_save_backend.h source/platform/file_save_backend.cpp tests/CMakeLists.txt tests/test_main.cpp tests/test_file_save_backend.cpp
git commit -m "feat: add file-backed SaveBackend for framework storage"
```

---

