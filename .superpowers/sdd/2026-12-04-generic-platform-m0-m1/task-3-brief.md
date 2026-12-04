### Task 3: Fixture 游戏包与 GamePack 加载器

**Files:**
- Create: `tests/fixture_game/manifest.json`
- Create: `tests/fixture_game_bad/manifest.json`（`entry` 指向不存在的 `script/missing.graph.json`）
- Create: `tests/fixture_game/script/story.graph.json`
- Create: `tests/fixture_game/audio/se_click.wav`（1 字节占位文件，仅验证路径解析，不解码）
- Create: `source/gamepack/game_pack.h`
- Create: `source/gamepack/game_pack.cpp`
- Create: `tests/test_gamepack.cpp`
- Modify: `tests/CMakeLists.txt`（追加 `test_gamepack.cpp` 与 `../source/gamepack/game_pack.cpp`）
- Modify: `Makefile`（`SOURCES` 追加 `source/gamepack`）

**Interfaces:**
- Consumes: `Manifest` / `LoadManifest` / `ResolveAsset` / `JoinPath`（Task 1）；`IResourceProvider::read`（Task 2）；`LoadGraph(const std::string&, Graph&)`。
- Produces:
  - `struct GamePack { std::string root; Manifest manifest; };`
  - `bool LoadGamePack(const std::string &root, const IResourceProvider &provider, GamePack &out, std::string &error);`
  - `bool LoadGraphFromPack(const GamePack &pack, const IResourceProvider &provider, Graph &out, std::string &error);`

- [ ] **Step 1: 创建 fixture 游戏包**

`tests/fixture_game/manifest.json` 内容固定为：
```json
{"format_version":1,"title":"fixture","entry":"script/story.graph.json","font":"font/test.ttf","bg_dir":"gfx/bg/","audio_dir":"audio/","assets":{"se_click":"audio/se_click.wav"},"framework_min":"3.1.0"}
```

`tests/fixture_game_bad/manifest.json` 内容固定为：
```json
{"format_version":1,"title":"bad-fixture","entry":"script/missing.graph.json"}
```

`tests/fixture_game/script/story.graph.json` 固定为最小图：`version="3.1"`；`entry_node_id="FIX_01"`；`global_fallback_target_id="FIX_END"`；节点 `FIX_01`（`presentation`，`content` 含 `dialogue.text` 为 `"第一行\n第二行"`，`fallback_target_id="FIX_END"`）与 `FIX_END`（`terminal`，`ending_id="END_FIXTURE"`）；一条 `mode="auto"` 边 `e_fix_auto` 从 `FIX_01` 到 `FIX_END`；`declarations` 三个空集合；`endings` 空数组。

- [ ] **Step 2: 写失败测试**

在 `tests/test_gamepack.cpp` 写 4 个用例：
- `gamepack_loads_fixture`：`LoadGamePack("tests/fixture_game", provider, out, err)` → true，`out.manifest.title=="fixture"`，`out.root=="tests/fixture_game"`。
- `gamepack_graph_preserves_content_raw`：`LoadGraphFromPack` → true；`step = StepUntilSuspendOrEnd(session)` 为 `NeedAdvance`；`step.node_id=="FIX_01"`；`step.content_raw` 包含 `"speaker"` 与 `"第一行"`（验证核心透传，不验证语义）。
- `gamepack_missing_script_reports_error`：`root="tests/fixture_game_bad"` → `LoadGamePack` 返回 true，`LoadGraphFromPack` 返回 false 且 `error` 非空。
- `gamepack_advances_to_ending`：`SubmitAdvance(session)` → `Ended`，`ending_id=="END_FIXTURE"`。

- [ ] **Step 3: 运行测试确认失败**

Run: host 测试命令。
Expected: 编译失败，`gamepack/game_pack.h` 不存在。

- [ ] **Step 4: 实现 GamePack 加载器**

`LoadGamePack`：读 `JoinPath(root, "manifest.json")` → `LoadManifest`；成功则填 `root` 与 `manifest`。`LoadGraphFromPack`：读 `JoinPath(pack.root, pack.manifest.entry)` → `LoadGraph`；任一失败填 `error` 并 false。不得解析 `content`。

- [ ] **Step 5: 运行测试确认通过**

Run: host 测试命令（必须从仓库 root 执行，fixture 路径为相对路径）。
Expected: `0 个失败`。

- [ ] **Step 6: Commit**

```bash
git add tests/fixture_game source/gamepack tests/test_gamepack.cpp tests/CMakeLists.txt Makefile
git commit -m "feat: add fixture game pack and manifest-driven loader"
```

---

