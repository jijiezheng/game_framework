### Task 4: 真实游戏数据迁出与入口接线

**Files:**
- Create: `F:/ai/game_dev-gamepack/manifest.json`（目标目录新建）
- Move: `romfs/script/story.graph.json`、`romfs/script/story.json`、`romfs/script/story.v31.graph.json`、`romfs/gfx/bg/*.png`、`romfs/gfx/char/*.png`、`romfs/font/NotoSansSC.otf` → 同名相对路径位于 `F:/ai/game_dev-gamepack/`
- Modify: `source/main.cpp`
- Modify: `docs/galgame-authoring-guide.md`

**Interfaces:**
- Consumes: `LoadGamePack` / `LoadGraphFromPack`（Task 3）、`FilesystemResourceProvider`（Task 2）。
- Produces: `main.cpp` 不再出现 `story.v31.graph.json` 字面量；剧本路径只来自 manifest。

- [ ] **Step 1: 先复制并核对，再迁出**

复制到 `F:/ai/game_dev-gamepack/` 后核对文件数一致，再删除 `romfs/` 下对应文件，保留 `romfs/.gitkeep`。不得触碰 `H:/code/rea/smjre/`。

- [ ] **Step 2: 为迁出的游戏包写 manifest**

`F:/ai/game_dev-gamepack/manifest.json` 使用：`format_version=1`、`title="催眠術ＲＥ"`、`entry="script/story.v31.graph.json"`、`font="font/NotoSansSC.otf"`、`bg_dir="gfx/bg/"`、`audio_dir="audio/"`、`framework_min="3.1.0"`、`assets` 为空对象。

- [ ] **Step 3: 写失败验证**

在 `source/main.cpp` 用文本检索确认 `kScriptPath` 与 `story.v31.graph.json` 已不存在（grep 无匹配）。若仍存在则视为失败。

- [ ] **Step 4: 接线 main.cpp**

删除 `kScriptPath`；构造 `FilesystemResourceProvider`；用 `LoadGamePack("romfs:/", provider, pack, err)` 加载清单（平台组装层指定 root，核心与表现层不含该常量）；用 `pack.manifest.font` 经 `JoinPath` 解析字体路径；用 `LoadGraphFromPack` 取得图后传给 `VnView`（`VnView::load` 签名本计划不变，改为接受已加载 `Graph` 的重载留到 M2）。若 `VnView` 仍需文件路径，则保留当前 `load(path)` 调用但路径来自 manifest，不出现硬编码剧本名。

- [ ] **Step 5: 验证 host 与 Switch 构建**

Run: host 测试命令；随后运行 Switch 构建命令。
Expected: host `0 个失败`；Switch 退出码 0，`game_dev.nro` 产出。此时 nro 不含游戏包数据，实机会在 manifest 加载处停止——这是 M1 的预期边界，真实包加载留到 M5 平台后端实现后验证。

- [ ] **Step 6: 同步开发指南**

修改 `docs/galgame-authoring-guide.md`：把“唯一入口写死在 main.cpp”改为“入口由游戏包 manifest 指定”；删除已不存在的 `vn.cpp`/`vn.h` 描述；把 §7/§8 中关于重复行剔除的过期说明删除；注明真实游戏数据已迁至独立游戏包目录。

- [ ] **Step 7: Commit**

`F:/ai/game_dev-gamepack/` 位于本仓库之外，不纳入 git；只提交仓库内改动：

```bash
git add -A romfs source/main.cpp docs/galgame-authoring-guide.md
git commit -m "refactor: move game data out and load entry from manifest"
```

---

