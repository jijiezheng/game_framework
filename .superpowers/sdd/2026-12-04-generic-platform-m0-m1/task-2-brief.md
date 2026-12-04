### Task 2: 资源提供者接口与文件实现

**Files:**
- Create: `source/platform/iresource_provider.h`
- Create: `source/platform/filesystem_provider.h`
- Create: `source/platform/filesystem_provider.cpp`
- Create: `tests/test_resource_provider.cpp`
- Modify: `tests/CMakeLists.txt`（追加 `test_resource_provider.cpp` 与 `../source/platform/filesystem_provider.cpp`）
- Modify: `Makefile`（`SOURCES` 追加 `source/platform`）

**Interfaces:**
- Consumes: `<string>`、C `fopen`/`fread`（不 include SDL 或 `switch.h`）。
- Produces:
  - `class IResourceProvider { public: virtual ~IResourceProvider() {} virtual bool read(const std::string &path, std::string &out) const = 0; };`
  - `class FilesystemResourceProvider : public IResourceProvider { public: bool read(const std::string &path, std::string &out) const override; };`

- [ ] **Step 1: 写失败测试**

在 `tests/test_resource_provider.cpp` 写 2 个用例：
- `provider_reads_existing_file`：从仓库 root 读 `docs/framework-game-contract.md`，返回 true，结果包含 `"format_version"`。
- `provider_missing_file_returns_false`：读 `docs/does_not_exist.md` → false，`out.empty()`。

- [ ] **Step 2: 运行测试确认失败**

Run: host 测试命令。
Expected: 编译失败，`platform/iresource_provider.h` 不存在。

- [ ] **Step 3: 实现接口与文件提供者**

`FilesystemResourceProvider::read` 用 `fopen(path.c_str(), "rb")` 读取全部字节到 `out`；失败返回 false 且清空 `out`。不得依赖当前工作目录以外的绝对路径。

- [ ] **Step 4: 运行测试确认通过**

Run: host 测试命令。
Expected: `0 个失败`。

- [ ] **Step 5: Commit**

```bash
git add source/platform tests/test_resource_provider.cpp tests/CMakeLists.txt Makefile
git commit -m "feat: add resource provider interface and filesystem implementation"
```

---

