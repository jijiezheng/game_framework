### Task 3: VnView 背景适配、main 接线与文档

**Files:**
- Modify: `source/vnview.h`（构造签名、资源解析回调类型、纹理缓存成员、`renderBackground`）
- Modify: `source/vnview.cpp`（BGM 日志回调、构造注入、背景加载/绘制/释放）
- Modify: `source/main.cpp`（构造资源解析回调上下文并注入 VnView）
- Modify: `docs/galgame-authoring-guide.md`（新增 M3 边界一节）
- Test: 无新增 host 用例；靠 Switch 默认构建与样例包构建验证。

**Interfaces:**
- Consumes: Task 1 的 `Stage::presentation()`；Task 2 的 `PlayBgmFn`；`manifest/manifest.h` 的 `ResolveAsset(const Manifest&, const std::string&, std::string&)` 与 `JoinPath(const std::string&, const std::string&)`（两者都在该头）；`assets.h` 的 `loadTexture` / `drawText`。
- Produces:
  - `typedef std::string (*ResolveAssetPathFn)(const std::string &asset_id, void *context);`（`vnview.h`）。
  - `VnView(SDL_Renderer *ren, TTF_Font *font, ResolveAssetPathFn resolve_asset, void *resolve_context);`（替换原两参数构造；`main.cpp` 是唯一调用方）。
  - `main.cpp` 内一个解析回调，把 `assetId` 经 `ResolveAsset(pack.manifest, ...)` 得到相对路径，再用 `JoinPath(root, rel)` 得到完整路径；上下文结构体持有 `const GamePack&` 与 root 字符串，生命周期覆盖 view。

- [ ] **Step 1: 修改 `vnview.h`**

新增 `ResolveAssetPathFn` typedef；构造签名改为三参数 + context；新增成员 `ResolveAssetPathFn mResolveAsset` / `void *mResolveContext` / `std::map<std::string, SDL_Texture*> mTextures`；新增 private `void renderBackground();`；新增析构 `~VnView()` 释放纹理缓存（不 close font/renderer，仍由 main 管理）。

- [ ] **Step 2: 修改 `vnview.cpp`**

新增 BGM 日志回调 `void playBgm(const std::string&, bool, int, bool, void*)`（打印 `VNView: BGM play/stop <asset>`，遵循假回调边界）。构造函数按新签名初始化三个新成员，并把 `playBgm, nullptr` 作为 Stage 的第 6/7 个参数传入。

`renderBackground()`：取 `mStage.presentation().background_asset_id`，空则直接返回；先查 `mTextures`，未命中则经 `mResolveAsset(asset_id, mResolveContext)` 得路径，非空则 `loadTexture(mRen, path.c_str())`，失败或路径空则记日志并返回（不崩溃）；命中纹理后用 `SDL_RenderCopyEx(mRen, tex, nullptr, nullptr, 0, nullptr, SDL_FLIP_NONE)` 铺满屏幕。

`render()` 在 `SDL_RenderClear` 之后调用 `renderBackground()`，但**错误画面分支优先**：先判 `Error` 走 `renderError(); return;`（保持黑底红字不变），再绘制背景，然后 `renderBody()` / `renderHud()` / 结局 / 选项。`renderBody` 保持用 `mStage.pageSize()` 作为绘制起点，HUD/选项/结局/错误画面逐字不变。

- [ ] **Step 3: 修改 `main.cpp`**

在 `GamePack pack` 加载成功后、`VnView` 构造前，定义解析上下文与回调（照 Interfaces）。保证 `Graph graph;` 仍在 `VnView view;` **之前**声明（M2 的裸指针生命周期契约）。传 `resolveAsset, &ctx` 给 VnView 构造函数。其余主循环与错误画面不变。

- [ ] **Step 4: host 回归**

Run: host 命令
Expected: 150 个用例、0 失败（host 不编译 `vnview.cpp` / `main.cpp`，此步确认无间接回归）。

- [ ] **Step 5: Switch 双重构建验证**

依次执行（顺序不可换，样例构建后必须恢复默认）：
```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=\${PIPESTATUS[0]}"
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make ROMFS=examples/sample_gamepack 2>&1 | tail -3; echo EXIT=\${PIPESTATUS[0]}"
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=\${PIPESTATUS[0]}"
```
Expected: 三条 EXIT=0；每条后 `git status --short romfs` 为空。样例包构建应把 `gfx/bg/sample_bg.png` 打进 RomFS（构建日志可见）。

- [ ] **Step 6: 更新作者指南**

在 `docs/galgame-authoring-guide.md` 末尾新增一节"演出快照与 M3 边界"，说明：Stage 快照的持续/一次性字段语义、BGM policy 三态、`onAfterRestore` 静默与重演规则；明确未实现项（逐字、角色立绘绘制、video、淡入、真实音频）及各自归属里程碑；说明背景图来自 manifest `assets` 映射的 `assetId`。

- [ ] **Step 7: 提交**

```bash
git add source/vnview.h source/vnview.cpp source/main.cpp docs/galgame-authoring-guide.md
git commit -m "feat: render background from stage snapshot and document M3 boundary"
```
