### Task 3: 平台无关 Shell 状态机与包索引

**Files:**
- Create: `source/shell/pack_index.h`、`source/shell/shell.h`
- Create: `tests/test_shell.cpp`（由 `test_main.cpp` 直接 include）
- Modify: `tests/test_main.cpp`（追加 include）

**Interfaces:**
- Consumes: `SaveBackend&`（Task 2 的内存实现由测试提供）、`CreditLine` / `Manifest`（Task 1）。
- Produces（全部在 namespace `shell`，header-only）：
  ```cpp
  struct PackIndex { std::vector<std::string> roots; std::string font; };
  bool LoadPackIndex(const std::string &raw, PackIndex &out, std::string &error);
  std::string ChooseShellFont(const PackIndex &index,
                              const std::vector<std::string> &pack_fonts,
                              const std::string &fallback_font);
  std::string PackIdFromRoot(const std::string &root);

  struct PackDescriptor {
      std::string root;
      std::string title;
      std::string font;
      std::vector<CreditLine> credits;
  };
  enum class ShellMode { Boot, PackSelect, Title, LoadGame, Gallery, Settings,
                         Credits, Game, Fatal };
  enum class ShellInput { Up, Down, Left, Right, Confirm, Cancel };
  enum class ShellActionKind { None, StartGame, LoadGame, Quit };
  struct ShellAction {
      ShellActionKind kind;      // 默认 None
      std::string pack_root;
      int slot;                  // 默认 -1
  };
  struct ShellSettings {
      int text_speed;            // 0..3，默认 1
      int bgm_volume;            // 0..100 步长 10，默认 80
      int se_volume;             // 同上
      bool auto_advance;         // 默认 false
  };
  struct ShellView {
      ShellMode mode;
      std::string pack_title;
      std::vector<std::string> items;   // 当前菜单/列表行
      size_t cursor;
      ShellSettings settings;
      std::vector<std::string> gallery_lines;
      std::vector<std::string> credit_lines;
      std::string error;
      std::string hint;
  };
  class Shell {
  public:
      explicit Shell(SaveBackend &settings_backend);
      bool boot(const std::vector<PackDescriptor> &packs, std::string &error);
      ShellAction handle(ShellInput input);
      void setGlobalState(const GlobalState &global);
      void setSlotOccupancy(bool slot0, bool slot1, bool slot2);
      void notifyGameReturned();       // Game -> Title
      const ShellView &view() const;
  };
  ```

- [ ] **Step 1: 写失败测试**

新建 `tests/test_shell.cpp`，用内存 `SaveBackend`（测试文件内实现：键不存在返回 `NodeNotFound`）与合成 `PackDescriptor`。追加用例：
- `shell_boot_branches`：0 包 → `Fatal` 且 error 非空；1 包 → `Title` 且 `view().pack_title` 正确；2 包 → `PackSelect` 且 `items` 含两个标题。
- `shell_title_navigation_and_actions`：从第一项起 `Down` 六次回到第一项；`Confirm` 在“新游戏”返回 `StartGame` 并带正确 `pack_root`；在“退出”返回 `Quit`；`Title` 下 `Cancel` 不改变模式。
- `shell_submenu_cancel_returns_title`：`Confirm` 进入 Gallery / Settings / Credits 后 `Cancel` 都回 `Title`。
- `shell_load_game_action_carries_slot`：3 槽中第 2 个设为已保存；`Confirm` 进入读取页后 `Down` 一次再 `Confirm`，返回 `LoadGame`，`slot==1`，`pack_root` 正确；空槽 `Confirm` 返回 `None`。
- `shell_pack_index_bad_version_fails`：`{"index_version":2,"packs":[]}` 解析失败且 error 非空。
- `shell_pack_index_missing_packs_fails`：`packs` 不是数组时解析失败。
- `shell_font_fallback_order`：索引有 font 时优先；索引空时返回首个非空 `pack_fonts`；都空时返回 `fallback_font`。
- `shell_pack_id_from_root_is_stable`：`"packs/game-a"` → `"packs_game_a"`，重复调用一致。

- [ ] **Step 2: 验证 RED**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 编译失败或新用例 FAIL。

- [ ] **Step 3: 实现**

按 Interfaces 实现。`LoadPackIndex` 只接受 `index_version == 1` 整数与字符串数组；`ChooseShellFont` 按优先级返回首个非空串；`PackIdFromRoot` 把非 `[A-Za-z0-9_]` 字符折叠为 `_`。`Shell` 菜单项按固定顺序：`新游戏`、`读取`、`鉴赏`、`设置`、`制作人员`、`退出`；`handle` 在 `Game` 模式返回 `None`；所有模式 `Up/Down` 循环。`boot` 只负责设置初值、模式分流与空包错误，不做文件读写以外的平台操作。

- [ ] **Step 4: 验证 GREEN**

Run: 同 Step 2。
Expected: 8 个新用例 PASS，总计 163 个用例全绿。

- [ ] **Step 5: Commit**

```bash
git add source/shell/pack_index.h source/shell/shell.h tests/test_shell.cpp tests/test_main.cpp
git commit -m "feat: add platform-independent shell state machine"
```

---

