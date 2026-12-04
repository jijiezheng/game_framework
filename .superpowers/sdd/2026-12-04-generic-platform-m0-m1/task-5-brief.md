### Task 5: 边界验收

**Files:**
- 无新增文件；只读检查。

**Interfaces:**
- Consumes: Task 1-4 的产物。

- [ ] **Step 1: grep 边界检查**

在 `F:/ai/game_dev` 执行：
```bash
grep -rn "story.v31.graph.json\|kScriptPath" source/ || echo CLEAN
grep -rn "lines\[\]\|legacy_lines\|joinLegacyLines" source/presentation/ || echo CLEAN
grep -rn "#include <SDL2\|#include <switch.h" source/core/ source/presentation/ || echo CLEAN
```
Expected: 三条均输出 `CLEAN`（`source/main.cpp` 与平台组装层允许出现 SDL/Switch 头，但不在 core/presentation）。

- [ ] **Step 2: 换包验证**

用 `tests/fixture_game` 与迁出的 `F:/ai/game_dev-gamepack` 分别作为 root 调用 `LoadGamePack`，两次均为 true 且框架源码无改动。把结果记入提交信息或验证日志。

- [ ] **Step 3: 全量测试与构建**

Run: host 测试命令 + Switch 构建命令。
Expected: `0 个失败`；Switch 构建退出码 0。

- [ ] **Step 4: Commit（仅记录验证结果）**

```bash
git add docs/galgame-authoring-guide.md
git commit -m "test: verify game-agnostic platform boundary" --allow-empty
```

---

## Self-Review Notes

- 设计 M0 的契约更新、数据迁出、文档拆分分别落在 Task 1、Task 4、Task 4 Step 6。
- 设计 M1 的 manifest 加载、`IResourceProvider`、assetId 解析、版本明确报错落在 Task 1-3。
- 设计 §2.1「框架仓库零真实游戏数据」由 Task 4 实现；§9 验收项「换包零修改」由 Task 5 Step 2 验证。
- M2 表现层平台解耦、M3 演出闭环、M4 壳层、M5 平台后端不在本计划，需另立计划。
- 所有函数签名在 Interfaces 块中只定义一次，后续任务按名引用。
