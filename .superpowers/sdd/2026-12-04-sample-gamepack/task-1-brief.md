### Task 1: 样例包骨架与占位资源

**Files:**
- Create: `tests/test_sample_pack.cpp`
- Modify: `tests/test_main.cpp`（在 `test_presentation.cpp` 之后追加 `#include "test_sample_pack.cpp"`）
- Create: `examples/sample_gamepack/manifest.json`
- Create: `examples/sample_gamepack/README.md`
- Create: `tools/make_sample_assets.py`
- Create (generated): `examples/sample_gamepack/font/sample.otf`、`examples/sample_gamepack/font/OFL.txt`、`examples/sample_gamepack/gfx/bg/sample_bg.png`、`examples/sample_gamepack/audio/se_click.wav`、`examples/sample_gamepack/audio/bgm_sample.wav`

**Interfaces:**
- Consumes: `GamePack` / `LoadGamePack(root, provider, out, error)`、`Manifest` / `ResolveAsset(manifest, asset_id, path)`、`JoinPath(root, relative)`、`FilesystemResourceProvider::read(path, out)`。
- Produces: 包根 `examples/sample_gamepack`；manifest 固定值 `title="sample"`、`format_version=1`、`entry="script/story.graph.json"`、`font="font/sample.otf"`、`assets` 键 `bg_sample` / `bgm_sample` / `se_click`，分别指向 `gfx/bg/sample_bg.png` / `audio/bgm_sample.wav` / `audio/se_click.wav`。

- [ ] **Step 1: 写失败测试**

在 `tests/test_sample_pack.cpp` 写两个用例（文件由 `test_main.cpp` 直接包含，不加入 CMake）：

```cpp
TEST(sample_pack_manifest_loads) {
    FilesystemResourceProvider provider;
    GamePack pack;
    std::string error;
    CHECK(LoadGamePack("examples/sample_gamepack", provider, pack, error));
    CHECK(pack.manifest.format_version == 1);
    CHECK(pack.manifest.title == "sample");
    CHECK(pack.manifest.entry == "script/story.graph.json");
    CHECK(pack.manifest.font == "font/sample.otf");
}

TEST(sample_pack_assets_resolve_and_exist) {
    FilesystemResourceProvider provider;
    GamePack pack;
    std::string error;
    CHECK(LoadGamePack("examples/sample_gamepack", provider, pack, error));
    const char *ids[] = {"bg_sample", "bgm_sample", "se_click"};
    for (int i = 0; i < 3; ++i) {
        std::string path;
        CHECK(ResolveAsset(pack.manifest, ids[i], path));
        std::string bytes;
        CHECK(provider.read(JoinPath(pack.root, path), bytes));
        CHECK(!bytes.empty());
    }
    std::string font_bytes;
    CHECK(provider.read(JoinPath(pack.root, pack.manifest.font), font_bytes));
    CHECK(font_bytes.size() > 1024);
}
```

- [ ] **Step 2: 确认 RED**

Run: host 测试命令（见下方“验证命令”）。
Expected: `sample_pack_manifest_loads` 与 `sample_pack_assets_resolve_and_exist` 均为 `[FAIL]`，其余用例通过。缺包时 `LoadGamePack` 返回 false，不要先建包。

- [ ] **Step 3: 生成占位资源**

写 `tools/make_sample_assets.py`（只用 Python 标准库，`zlib` + `struct` 写 64×36 纯色 PNG，`wave` 写 0.05 s 8-bit SE 与 0.2 s BGM），运行它生成两个 WAV 与一个 PNG。

字体从独立包只读取源，执行：

```bash
"/d/Program Files/Python314/Scripts/pyftsubset" \
  "F:/ai/game_dev-gamepack/font/NotoSansSC.otf" \
  --unicodes=U+0020-007E --layout-features='*' \
  --output-file="F:/ai/game_dev/examples/sample_gamepack/font/sample.otf"
```

把 Noto CJK 的 OFL 1.1 许可全文与版权声明写入 `examples/sample_gamepack/font/OFL.txt`（来源：`https://raw.githubusercontent.com/notofonts/noto-cjk/main/Sans/LICENSE`）。不得修改独立包里的源字体。

- [ ] **Step 4: 写 manifest 与说明**

`examples/sample_gamepack/manifest.json` 固定为：

```json
{"format_version":1,"title":"sample","entry":"script/story.graph.json","font":"font/sample.otf","bg_dir":"gfx/bg/","audio_dir":"audio/","assets":{"bg_sample":"gfx/bg/sample_bg.png","bgm_sample":"audio/bgm_sample.wav","se_click":"audio/se_click.wav"},"framework_min":"3.1.0"}
```

`examples/sample_gamepack/README.md` 写明：此包只用于验证框架，不是游戏内容；含资源来源与再生成命令。

- [ ] **Step 5: 接入测试入口并确认 GREEN**

在 `tests/test_main.cpp` 的 `#include "test_presentation.cpp"` 后追加 `#include "test_sample_pack.cpp"`；运行 host 测试。
Expected: 两个新用例 `[PASS]`，总数比原来多 2，最后一行 `0 个失败`。

- [ ] **Step 6: 提交**

```bash
git add examples/sample_gamepack tests/test_sample_pack.cpp tests/test_main.cpp tools/make_sample_assets.py
git commit -m "feat: add minimal sample game pack with assets"
```

---

