### Task 1: manifest 语义追加 credits

**Files:**
- Modify: `source/manifest/manifest.h`（增加 `CreditLine` 与 `Manifest::credits`）
- Modify: `source/manifest/manifest.cpp`（解析 `credits`）
- Modify: `docs/framework-game-contract.md`（§2.1 字段表与规则）
- Test: `tests/test_manifest.cpp`

**Interfaces:**
- Consumes: 现有 `LoadManifest(const std::string&, Manifest&, std::string&)` 与 `ManifestStatus`。
- Produces: `struct CreditLine { std::string role; std::string name; };`；`Manifest::credits` 为 `std::vector<CreditLine>`；数组顺序保留，非对象或缺少字符串字段的条目忽略，`credits` 缺失时为空。

- [ ] **Step 1: 写失败测试**

在 `tests/test_manifest.cpp` 追加两个用例：
- `manifest_credits_parse_and_ignore_bad_entries`：JSON 含 `"credits":[{"role":"编剧","name":"甲"},{"role":1,"name":"乙"},{"role":"美术"}]`，断言 `credits.size()==1`、`credits[0].role=="编剧"`、`credits[0].name=="甲"`。
- `manifest_without_credits_defaults_empty`：旧 manifest 文本（无 credits）解析后 `credits.empty()` 且 `format_version==1`。

- [ ] **Step 2: 验证 RED**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 编译失败或两用例 FAIL（字段不存在）。

- [ ] **Step 3: 实现**

在 `manifest.h` 增加 `<vector>`、`CreditLine` 与字段；在 `manifest.cpp` 中复用现有 `FindMember`，遍历数组，仅接受 `is_object()` 且 `role`/`name` 均为 string 的条目；类型不符时跳过，不写 error。同步更新契约文档 §2.1 字段表：新增可选 `credits`，并注明语义追加、`format_version` 不变、旧包缺字段按空处理。

- [ ] **Step 4: 验证 GREEN**

Run: 同 Step 2。
Expected: 两个新用例 PASS，既有用例全绿。

- [ ] **Step 5: Commit**

```bash
git add source/manifest/manifest.h source/manifest/manifest.cpp docs/framework-game-contract.md tests/test_manifest.cpp
git commit -m "feat: append optional credits to manifest contract"
```

---

