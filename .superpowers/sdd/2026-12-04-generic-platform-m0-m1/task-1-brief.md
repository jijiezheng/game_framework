### Task 1: Manifest 契约与解析器

**Files:**
- Modify: `docs/framework-game-contract.md`（§2.1 字段表追加 `assets`，§2.2 规则追加语义追加说明）
- Create: `source/manifest/manifest.h`
- Create: `source/manifest/manifest.cpp`
- Create: `tests/test_manifest.cpp`
- Modify: `tests/CMakeLists.txt`（`core_tests` 源文件追加 `test_manifest.cpp` 与 `../source/manifest/manifest.cpp`）
- Modify: `Makefile`（`SOURCES` 追加 `source/manifest`）

**Interfaces:**
- Consumes: `json.hpp`（header-only）、`std::map` / `std::string`。
- Produces:
  - `enum class ManifestStatus { Ok, ParseError, MissingField, UnsupportedVersion };`
  - `struct Manifest { int format_version; std::string title; std::string entry; std::string font; std::string bg_dir; std::string audio_dir; std::string framework_min; std::map<std::string, std::string> assets; };`（数值默认 0，字符串默认空，容器默认空）
  - `ManifestStatus LoadManifest(const std::string &raw, Manifest &out, std::string &error);`
  - `bool ResolveAsset(const Manifest &manifest, const std::string &asset_id, std::string &path);`
  - `std::string JoinPath(const std::string &root, const std::string &relative);`（去除 root 末尾 `/` 后拼接单个 `/`；relative 前导 `/` 不额外保留）

- [ ] **Step 1: 写契约文档中的 `assets` 字段**

在 `docs/framework-game-contract.md` §2.1 字段表追加一行：`assets` | object | 否 | `assetId` → 相对游戏包根目录的资源路径；未声明时框架不解析资源路径。§2.2 追加：该字段为语义追加，`format_version` 保持 `1`，旧包缺字段时按空映射处理。

- [ ] **Step 2: 写失败测试**

在 `tests/test_manifest.cpp` 写 7 个用例，断言如下（均用 `TEST(name)` + `CHECK`）：
- `manifest_parses_required_fields`：`{"format_version":1,"title":"fixture","entry":"script/story.graph.json"}` → `Ok`，`title=="fixture"`，`entry=="script/story.graph.json"`。
- `manifest_unsupported_version_returns_error`：`format_version:2` → `UnsupportedVersion` 且 `error` 非空。
- `manifest_missing_entry_returns_error`：缺 `entry` → `MissingField` 且 `error` 非空。
- `manifest_ignores_unknown_fields`：多一个 `"future_field":123` → `Ok`。
- `manifest_resolves_asset`：`assets` 含 `{"bg_room":"gfx/bg/room.png"}` → `ResolveAsset` 返回 true，`path=="gfx/bg/room.png"`。
- `manifest_missing_asset_returns_false`：查 `"not_there"` → false，`path.empty()`。
- `manifest_without_assets_still_loads`：无 `assets` 字段 → `Ok` 且 `assets.empty()`。

- [ ] **Step 3: 运行测试确认失败**

Run: 本文 Global Constraints 的 host 测试命令。
Expected: 新用例因 `manifest/manifest.h` 不存在而编译失败。

- [ ] **Step 4: 实现解析器**

实现 `LoadManifest`：用 `nlohmann::json::parse(raw, nullptr, false)`，discarded/非 object → `ParseError`；`format_version` 非整数或不等于 1 → `UnsupportedVersion`；`title`/`entry` 缺失、非字符串或空串 → `MissingField`；其余字段仅在类型正确时读取，未知字段忽略。实现 `ResolveAsset` 为 `std::map::find`；实现 `JoinPath` 为末尾斜杠规范化拼接。

- [ ] **Step 5: 运行测试确认通过**

Run: host 测试命令。
Expected: 末行 `0 个失败`；原有 110 个用例仍全过。

- [ ] **Step 6: Commit**

```bash
git add docs/framework-game-contract.md source/manifest tests/test_manifest.cpp tests/CMakeLists.txt Makefile
git commit -m "feat: add manifest contract and platform-free parser"
```

---

