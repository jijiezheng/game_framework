### Task 3: VnView 薄适配器、main 接线与文档

**Files:**
- Modify: `source/vnview.h`
- Modify: `source/vnview.cpp`
- Modify: `source/main.cpp`
- Modify: `docs/galgame-authoring-guide.md`

**Interfaces:**
- Consumes: Task 1/2 的 `presentation::Stage` 与 `StageLayout`；`StageInput` 枚举；`LoadGraphFromPack`（`gamepack/game_pack.h`）。
- Produces: `VnView(SDL_Renderer*, TTF_Font*)`、`bool load(const Graph&)`、`void update(const PadState*, float)`、`void render()`、`bool isFinished() const`、`const std::string& lastError() const`（签名与旧版一致，仅 `load` 参数换类型）。

- [ ] **Step 1: 改 `source/vnview.h`**

删除成员 `mGraph` / `mSession` / `mStep` / `mContent` / `mCues` / `mDisplay` / `mPage` / `mPageSize` / `mChoiceIndex` / `mFinished` / `mError` / `mNodeId`，删除私有方法 `applyStep` / `buildDisplay` / `pageCount` / `onLastPage` / `submitChoice`。新增 `presentation::Stage mStage`。`load` 参数改为 `const Graph &`。保留渲染私有方法名与全部绘制常量归属（常量仍在 `vnview.cpp`）。include 保留 SDL 与 `switch.h`；新增 `presentation/stage.h`。

- [ ] **Step 2: 改 `source/vnview.cpp`**

实现三个平台回调并注入 Stage：`MeasureTextFn` 用 `TTF_SizeUTF8`（对齐原 `wrapText` 的测宽方式）；`PlaySeFn` 保留现有 `playSe` 日志实现。`StageLayout` 传 `kTextW=1140` / `kBodyLines=14` / `kChoiceBodyLines=5`。

`load(const Graph&)` 调 `mStage.load(graph)`，错误时把 `mStage.error()` 作为 `lastError()` 返回 false。`update` 先 `mStage.advanceTime(static_cast<int>(dt*1000))`，再按 Review Focus 1 的顺序把 Switch 按键映射为 `handle` 调用（终态先判 `HidNpadButton_A` → `Dismiss`；非终态 B → `SkipToEnd` 并 return；NeedChoice 上下 → `ChoiceUp` / `ChoiceDown`，A → `Advance`；NeedAdvance A → `Advance`）。`isFinished()` / `lastError()` 转发 Stage。

`render()` 及五个渲染私有方法的数据源全部改为读 Stage 的 const 视图：`kind()` / `nodeId()` / `endingId()` / `displayLines()` / `page()` / `pageCount()` / `choices()` / `choiceIndex()` / `content()`；绘制坐标、颜色、HUD 文案、选项面板与结局/错误画面保持不变。删除 `ReadFile`、`StatusName` 与对 `assets.h` / `textutil.h` 的 include。

- [ ] **Step 3: 改 `source/main.cpp`**

删除 `script_path` 与 `view.load(script_path)` 的重复文件读取/解析；改为 `LoadGraphFromPack` 成功后 `view.load(graph)`（graph 是 main 的局部对象，生命周期覆盖 view）。错误画面分支保留（`err` 优先，其次 `view.lastError()`）。

- [ ] **Step 4: host 全量验证与静态检查**

按 Global Constraints 导出环境变量后运行 host 命令。预期：140 个用例、0 失败。另执行：

```bash
grep -rn '#include.*SDL\|#include.*switch.h\|#include.*libnx\|#include.*assets.h' source/presentation/ || echo CLEAN
grep -n 'ReadFile\|LoadGraph\|script_path' source/vnview.cpp source/main.cpp || echo CLEAN
```

预期两处都输出 CLEAN（`main.cpp` 仍有 `LoadGraphFromPack`，第二条命令若匹配到它属预期，需在报告中说明）。

- [ ] **Step 5: Switch 默认构建与样例包构建**

```bash
"F:/devkitPro/usr/bin/bash.exe" -lc 'cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=${PIPESTATUS[0]}'
"F:/devkitPro/usr/bin/bash.exe" -lc 'cd /f/ai/game_dev && make clean >/dev/null && make ROMFS=examples/sample_gamepack 2>&1 | tail -3; echo EXIT=${PIPESTATUS[0]}'
"F:/devkitPro/usr/bin/bash.exe" -lc 'cd /f/ai/game_dev && make clean >/dev/null && make 2>&1 | tail -3; echo EXIT=${PIPESTATUS[0]}'
```

预期三次 EXIT=0；最后 `git status --short romfs` 为空。三条命令顺序不可换：样例构建后必须恢复默认构建。

- [ ] **Step 6: 更新文档**

在 `docs/galgame-authoring-guide.md` 末尾新增 `## 11. 表现层边界（M2）`：说明 Stage 平台无关、只解释 content 与状态；VnView 只做按键映射 / 回调 / 绘制；presentation 目录零平台头；SE 仍是日志、scene / audio 渲染属 M3；新增 `tests/test_stage.cpp` 的跑法（host 命令按 Global Constraints）。不改 §10。

- [ ] **Step 7: 提交**

```bash
git add source/vnview.h source/vnview.cpp source/main.cpp docs/galgame-authoring-guide.md
git commit -m "refactor: reduce VnView to a thin Stage adapter"
```
