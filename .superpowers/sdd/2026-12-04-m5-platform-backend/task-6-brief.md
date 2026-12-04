### Task 6: 文档同步与最终审查

**Files:**
- Modify: `docs/galgame-authoring-guide.md`（新增 §14：M5 边界与 Switch 实机验证步骤）
- Modify: `docs/superpowers/plans/2026-12-04-m5-platform-backend.md`（本计划的状态/结论注记，可选）

**Interfaces:**
- Consumes: 本计划 Task 1–5 的产出。

- [ ] **Step 1: 更新作者指南**

新增 §14，写明：M5 已交付 Switch 真后端（`switch.h`/hid/romfs/sdmc 只在 `source/platform/switch_backend.*`），BGM/SE 经 SDL_mixer 出声、`text_speed` 是节奏倍率（非逐字）、`auto_advance` 仅 NeedAdvance 生效、BGM 进出游戏各同步一次；桌面/Web 后端与逐字/立绘/video/淡入归 M6 或后续；实机验证步骤为「用 `make ROMFS=examples/sample_gamepack` 构建 → 拷贝 `.nro` → hbmenu 按住 R 启动 → 确认 BGM/SE 出声、Plus 返回标题后 BGM 停止、读档恢复后 BGM 继续」。同步修正正文里「真实包加载留到 M5」的过时表述为「M5 已支持，用 `packs/index.json` 挂载」。

- [ ] **Step 2: 全量复验**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 189/189 全绿。
Run: `"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean && make"`
Expected: EXIT=0。

- [ ] **Step 3: Commit**

```bash
git add docs/galgame-authoring-guide.md
git commit -m "docs: record M5 platform backend boundary and switch verification"
```
