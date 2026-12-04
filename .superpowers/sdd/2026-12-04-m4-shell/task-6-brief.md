### Task 6: main 双循环接线、SDL 菜单适配器与文档

**Files:**
- Create: `source/shellview.h`、`source/shellview.cpp`
- Modify: `source/main.cpp`、`docs/galgame-authoring-guide.md`、`README.md`
- Verify: Switch 默认构建与样例包构建

**Interfaces:**
- Consumes: 全部前述接口：`LoadPackIndex` / `ChooseShellFont` / `PackIdFromRoot`、`Shell`、`ShellViewRenderer`、`FileSaveBackend`、`LoadSlotSave`、`Stage::attach`、`VnView::stage()`。
- Produces: `class ShellViewRenderer { public: ShellViewRenderer(SDL_Renderer *ren, TTF_Font *font); void render(const shell::ShellView &view); };`；main 的壳层循环与游戏循环。

- [ ] **Step 1: 写测试/验证基线**

本任务无新增 host 用例；先记录基线：
Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 171 个用例全绿。

- [ ] **Step 2: 实现 ShellViewRenderer 与 main 接线**

按以下顺序组装（不得改变各层级依赖方向）：
1. 平台初始化（SDL / hid / assets）保持现状；字体按 `ChooseShellFont(index.font, pack_fonts, single_root_font)` 选择，全空时不加载字体、Fatal 只画纯色并写日志。
2. 读容器根 `packs/index.json`：不存在 → 单包回退 `romfs:/`；存在但解析失败 → Fatal；成功 → 逐包 `JoinPath` + `LoadGamePack`，任一个失败 → Fatal。构造 `PackDescriptor`（含 `manifest.font` 与 `manifest.credits`）。
3. 创建无前缀 `FileSaveBackend`（设置）与带 `packs/<PackIdFromRoot(root)>/` 前缀的后端（游戏数据）；任一初始化失败时换成内存后端并在 Title 的 `view().hint` 写入可见警告。
4. `Shell shell(settings_backend); shell.boot(packs, error);` 失败进 Fatal。选中包后用游戏后端 `LoadGlobalState` 并 `shell.setGlobalState(global)`，用 `Exists("slot_0..2")` 调 `shell.setSlotOccupancy`。
5. 壳层循环：`ShellInput` 由手柄 A/B/上下左右映射；Plus 在壳层为退出；`handle` 返回 `StartGame` / `LoadGame` 时进入游戏循环，返回 `Quit` 时退出。
6. 游戏循环内层作用域按现有顺序声明 `Graph` → `VnView` → `ResolveAssetContext`，先 `LoadGraphFromPack`；新游戏走 `view.load(graph)`，读档走 `view.attach(graph)` → `LoadSlotSave` → `StepUntilSuspendOrEnd` → `view.stage().onAfterRestore(step)`。每步收集 `cg_asset_id` 与 `system_flags.unlock_cg_ids`，`read_nodes` 取 `entry_node_id` 加 `history[].to_node_id`。
7. `Ended`（含 `endingId()`）或 Plus 返回标题时，用 `CommitEndingToGlobal` 提交（主动退出传空结局），随后 `shell.setGlobalState(global)` + `shell.notifyGameReturned()`；`VnView` 必须先于 `Graph`、字体与 renderer 析构。
8. `ShellViewRenderer` 用 `drawText` / `wrapText` 画纯色背景 + `view().items` + 光标 + `hint` / `error`，不读取游戏包美术；`Fatal` 仍用现有 `renderFatal` 风格。

- [ ] **Step 3: 验证 host**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 171 个用例全绿（`grep -rn "SDL\|switch.h\|libnx\|assets.h" source/shell/` 无结果）。

- [ ] **Step 4: 验证 Switch 双构建**

Run（devkitPro MSYS2 shell）:
```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make && make clean && make ROMFS=examples/sample_gamepack && make clean && make"
```
Expected: 三次构建 EXIT=0；`romfs/` 仅 `.gitkeep`；日志无加载失败。

- [ ] **Step 5: 文档同步**

在 `docs/galgame-authoring-guide.md` 追加 §13：包索引是框架启动配置（列出 schema 与单包回退）、credits 是可选语义追加、设置与解锁存框架侧并按包隔离、Plus 在游戏中的新语义。在 `README.md` 把“+ 键退出程序”改为“游戏中 + 返回标题，菜单中 + 退出”。

- [ ] **Step 6: Commit**

```bash
git add source/shellview.h source/shellview.cpp source/main.cpp docs/galgame-authoring-guide.md README.md
git commit -m "feat: wire shell loops, SDL menus and per-pack persistence"
```

---

## Self-Review Notes

- 规格覆盖：boot/多包/标题六项/鉴赏/设置/credits/读档静默/落盘/零平台头/换包不改框架分别落在 Task 3–6；契约追加在 Task 1。
- 类型一致：`CreditLine` 只在 `manifest.h` 定义一次；`PackDescriptor` / `ShellAction` / `ShellSettings` / `ShellView` 以 Task 3 的 Interfaces 为唯一真源，后续任务只引用不重命名。
- Review Focus 五项均已在 Task 2/3/4/6 的用例或验证步骤中绑定。
- 文档与实现同步：契约在 Task 1，作者指南与 README 在 Task 6。
