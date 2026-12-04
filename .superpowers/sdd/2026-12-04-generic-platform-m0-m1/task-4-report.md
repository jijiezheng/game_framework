# Task 4 报告：真实游戏数据迁出与入口接线

- 分支：`platform-m0-m1`，起始 HEAD `6f454cb`
- 提交：`3e0d767 refactor: move game data out and load entry from manifest`
- 状态：DONE_WITH_CONCERNS（见「Concerns」；均为已知的 M1 边界，不阻塞本任务）

## 1. 迁出：先复制核对，后删除（安全顺序）

### 1.1 复制命令与目标

```bash
set -e; SRC=/f/ai/game_dev/romfs; DST=/f/ai/game_dev-gamepack
mkdir -p "$DST/script" "$DST/gfx/bg" "$DST/gfx/char" "$DST/font"
for rel in script/story.graph.json script/story.json script/story.v31.graph.json \
           gfx/bg/room.png gfx/bg/street.png gfx/char/girl.png font/NotoSansSC.otf; do
  cp -p "$SRC/$rel" "$DST/$rel"
done
```

输出：

```
COPY_DONE
/f/ai/game_dev-gamepack/font/NotoSansSC.otf
/f/ai/game_dev-gamepack/gfx/bg/room.png
/f/ai/game_dev-gamepack/gfx/bg/street.png
/f/ai/game_dev-gamepack/gfx/char/girl.png
/f/ai/game_dev-gamepack/script/story.graph.json
/f/ai/game_dev-gamepack/script/story.json
/f/ai/game_dev-gamepack/script/story.v31.graph.json
```

此前 `F:/ai/game_dev-gamepack/` 不存在，属于新建目录。

### 1.2 逐文件核对（数量 + 字节数 + SHA-256）

命令：

```bash
set -e; SRC=/f/ai/game_dev/romfs; DST=/f/ai/game_dev-gamepack
FILES="script/story.graph.json script/story.json script/story.v31.graph.json \
       gfx/bg/room.png gfx/bg/street.png gfx/char/girl.png font/NotoSansSC.otf"
count_src=$(find "$SRC" -type f ! -name .gitkeep | wc -l)
count_dst=$(find "$DST" -type f ! -name manifest.json | wc -l)
for rel in $FILES; do
  sb=$(stat -c %s "$SRC/$rel"); db=$(stat -c %s "$DST/$rel")
  sh=$(sha256sum "$SRC/$rel" | cut -d' ' -f1)
  dh=$(sha256sum "$DST/$rel" | cut -d' ' -f1)
  ... 逐项比较并打印 OK/MISMATCH ...
done
```

输出（核对通过后才执行删除）：

```
source_game_files=7 dest_game_files=7
FILE                              SRC_BYTES  DST_BYTES CHECKSUM_MATCH
script/story.graph.json             8223392    8223392 OK
  src_sha256=8a56c4831353a513f26a2694e87f5ff6b09adab09ee153be39652f533f420f69
  dst_sha256=8a56c4831353a513f26a2694e87f5ff6b09adab09ee153be39652f533f420f69
script/story.json                      1515       1515 OK
  src_sha256=cf5d2878446d490695ec674805984acd71328f659b2ed07f796b630ce45fdb6f
  dst_sha256=cf5d2878446d490695ec674805984acd71328f659b2ed07f796b630ce45fdb6f
script/story.v31.graph.json         1381583    1381583 OK
  src_sha256=5c19a106b6fbc9d425d3ed428583764eb3d2021af85534ea8b9bfc0655f99900
  dst_sha256=5c19a106b6fbc9d425d3ed428583764eb3d2021af85534ea8b9bfc0655f99900
gfx/bg/room.png                        4649       4649 OK
  src_sha256=00eb786aa536a60c4ccfb5caffd7023996cc260f009c05425be7d6b4cb62a4c9
  dst_sha256=00eb786aa536a60c4ccfb5caffd7023996cc260f009c05425be7d6b4cb62a4c9
gfx/bg/street.png                      9221       9221 OK
  src_sha256=114608d7b619f8ec5e0accc97cba1f01307f27955990cfe57f3b92bf30973a45
  dst_sha256=114608d7b619f8ec5e0accc97cba1f01307f27955990cfe57f3b92bf30973a45
gfx/char/girl.png                      7008       7008 OK
  src_sha256=90434212e2283bf4795d317449a8378c2641dbcd95046ec203f067d91e97e7d1
  dst_sha256=90434212e2283bf4795d317449a8378c2641dbcd95046ec203f067d91e97e7d1
font/NotoSansSC.otf                16437364   16437364 OK
  src_sha256=2c76254f6fc379fddfce0a7e84fb5385bb135d3e399294f6eeb6680d0365b74b
  dst_sha256=2c76254f6fc379fddfce0a7e84fb5385bb135d3e399294f6eeb6680d0365b74b
VERIFY_RESULT=PASS
```

### 1.3 删除原件

仅在 `VERIFY_RESULT=PASS` 后执行 `rm` 精确删除七个源文件（未使用通配符批量删除，未触碰 `H:/code/rea/smjre/`）。

输出：

```
---romfs after migration---
/f/ai/game_dev/romfs
/f/ai/game_dev/romfs/.gitkeep
/f/ai/game_dev/romfs/font
/f/ai/game_dev/romfs/gfx
/f/ai/game_dev/romfs/gfx/bg
/f/ai/game_dev/romfs/gfx/char
/f/ai/game_dev/romfs/script
/f/ai/game_dev/romfs/snd
```

实际输出中只有 `.gitkeep` 与空目录（含原先就存在的空目录 `romfs/snd`）；`romfs/.gitkeep` 已保留。`git status --short romfs` 显示 7 个 ` D`，无未跟踪残留。

事实更正：任务说明称 `story.json` 未跟踪，但实测 `git ls-files -v romfs` 中它是 `H romfs/script/story.json`（已跟踪）；`git status --short romfs` 迁出前为空。因此它作为删除被正常暂存/提交，不影响流程。

## 2. 游戏包 manifest

写入 `F:/ai/game_dev-gamepack/manifest.json`（仓库外，未纳入 git）：

```json
{
  "format_version": 1,
  "title": "催眠術ＲＥ",
  "entry": "script/story.v31.graph.json",
  "font": "font/NotoSansSC.otf",
  "bg_dir": "gfx/bg/",
  "audio_dir": "audio/",
  "framework_min": "3.1.0",
  "assets": {}
}
```

核对：

```
---manifest bytes---
7b 0a 20 20 22 66 6f 72 6d 61 74 5f 76 65 72 73   （无 BOM，UTF-8）
JSON_OK 催眠術ＲＥ script/story.v31.graph.json {}
```

## 3. 文本检索失败验证与接线

检索命令与结果（Step 3）：

```bash
cd /f/ai/game_dev && grep -rn -E 'kScriptPath|story\.v31\.graph\.json' source/ || echo CLEAN
```

```
CLEAN
```

`source/main.cpp` 接线要点（`source/main.cpp:91` 起）：

- `FilesystemResourceProvider provider;` + `LoadGamePack(root, provider, pack, err)`，`root` 为 `"romfs:/"`，仅由平台组装层 main 指定；
- 字体：`JoinPath(root, pack.manifest.font)` → `loadFont(font_path.c_str(), kFontSize)`；
- 剧本：`Graph graph;` + `LoadGraphFromPack(pack, provider, graph, err)` 校验/`JoinPath(root, pack.manifest.entry)` 得到路径，再 `view.load(script_path)`；`kScriptPath` 已删除，无硬编码剧本名；
- 失败路径写日志（`G2 MANIFEST_FAIL` / `G4 SCRIPT_FAIL`）并清理 SDL/资源；manifest 加载失败发生在字体加载之前，故该分支无法绘制带文字的错误屏，只写日志后退出。

## 4. 开发指南更新

`docs/galgame-authoring-guide.md`：

- §0：入口改为 manifest 指定；删除 `vn.cpp`/`vn.h` 描述；注明真实数据已迁至仓库外游戏包目录、当前 `.nro` 在 manifest 加载处停止是 M1 预期边界；
- §1：目录树拆成仓库内 `romfs/`（仅 `.gitkeep`）与外部 `F:/ai/game_dev-gamepack/`（含 manifest、剧本、图片、字体），更新 `Makefile` 的 `SOURCES` 与产物体积说明；
- §4.1/§4.2：图片与字体路径改为游戏包相对路径，说明由 manifest 字段指定；
- §5.1：校验器命令行路径改指 `F:/ai/game_dev-gamepack/script/story.v31.graph.json`；
- §7：删除第 16 条过期的重复行剔除说明，并去掉 §7⑥ 的过期“去重后”措辞；
- §8：编译步骤注明数据不在 `.nro`、内容变化后必须 `make clean && make`；实机验证步骤注明 M1 预期失败点。

## 5. Host 测试

命令（原样执行）：

```bash
export MSYS_NO_PATHCONV=1
export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um'
export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64'
cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

输出（完整保留末尾与关键行；构建阶段 `ninja: no work to do.`）：

```
ninja: no work to do.
[PASS] diag_no_subscribers_no_crash
[PASS] diag_reentrant_emit_stops_at_depth_limit
... 共 123 行 [PASS]，涵盖 manifest / resource_provider / gamepack / core / presentation ...
[PASS] validator_undeclared_symbol_ns_variants
[PASS] validator_unreachable_node_warning
[PASS] validator_version_mismatch_error
123 个测试，0 个失败，0 处断言失败
```

退出码 0，最后一行符合通过标准。

## 6. Switch 构建

命令（原样使用指定入口）：

```bash
"F:/devkitPro/usr/bin/bash.exe" -lc "cd /f/ai/game_dev && make clean >/dev/null && make 2>&1"
```

输出：

```
assets.cpp
main.cpp
textutil.cpp
vnview.cpp
diag.cpp
graph.cpp
guard.cpp
machine.cpp
manager.cpp
state.cpp
validator.cpp
manifest.cpp
filesystem_provider.cpp
game_pack.cpp
linking game_dev.elf
built ... game_dev.nacp
Visiting directories...
Calculating metadata...
Writing F:/ai/game_dev/romfs/.gitkeep to RomFS image...
built ... game_dev.nro
```

退出码 0；产物 `F:/ai/game_dev/game_dev.nro`，大小 9,501,701 字节。RomFS 镜像只写入 `.gitkeep`，即 nro 不含游戏包数据——符合 M1 预期。

## 7. 变更文件与提交

提交命令（仅 brief 指定路径）：

```bash
git add -A romfs source/main.cpp docs/galgame-authoring-guide.md
git commit -m "refactor: move game data out and load entry from manifest"
```

暂存清单核对结果（无 scratch / `.superpowers/` / zip / obj）：

```
M	docs/galgame-authoring-guide.md
D	romfs/font/NotoSansSC.otf
D	romfs/gfx/bg/room.png
D	romfs/gfx/bg/street.png
D	romfs/gfx/char/girl.png
D	romfs/script/story.graph.json
D	romfs/script/story.json
D	romfs/script/story.v31.graph.json
M	source/main.cpp
```

提交：`3e0d767 refactor: move game data out and load entry from manifest`（9 files changed, 59 insertions(+), 304595 deletions(-)）。

提交后 `git status --short` 只剩未跟踪的 `.superpowers/`、`.workbuddy*/`、`*.obj`、`galgame_framework_v31_source.zip` 等既有 scratch，未入库。`F:/ai/game_dev-gamepack/` 位于仓库外，未纳入 git。

未修改 `H:/code/rea/smjre/`，未修改 `docs/superpowers/specs/2026-12-03-galgame-framework-design.md`，未向 `tests/CMakeLists.txt` 添加 `graph_check` target。

## 8. Self-review

- 完整性：七个文件按原相对路径迁出，数量/大小/SHA-256 全一致后才删除；`.gitkeep` 保留；manifest 字段与 brief 逐项一致；main 三处接线（provider/包加载、字体、剧本入口）与文档同步完成；host + Switch 均通过。
- 质量：错误路径集中处理（单一 `G4 SCRIPT_FAIL` 分支），日志写入具体原因；未引入异常/RTTI，未新增平台耦合到 `source/core/` 或 `source/presentation/`；未新增测试文件，`tests/CMakeLists.txt` 未改动。
- YAGNI：没有为 M2 的 `VnView::load(Graph)` 重载做提前实现；没有增加 manifest 字段之外的抽象；只是把 `Graph` 加载用于入口图的校验。
- 测试卫生：未添加 `graph_check` target；没有把 scratch 文件暂存；提交路径严格限于 brief 的三项。

## 9. Concerns

1. M1 的已知边界：`VnView::load` 仍只接受路径，因此 `LoadGraphFromPack` 先解析一次图用于校验，`view.load(script_path)` 再从同一路径读一次，启动阶段存在一次重复的 1.38 MB 图加载。brief 明确把接受已加载 `Graph` 的重载留到 M2，本任务未越界实现。
2. 按计划预期，当前 `.nro` 不含 manifest/剧本/字体，实机会在 `LoadGamePack` 处停止（日志 `G2 MANIFEST_FAIL`）；该失败分支在字体加载之前，无法用 `renderFatal` 画带文字的错误屏。真实包加载需等 M5 平台后端。
3. 任务说明中「`story.json` 未跟踪」与实测不符（它已被跟踪并在本提交中作为删除提交）；已在本报告与流程中如实记录。
4. 迁移目标目录位于仓库外，不受 git 版本管理；其完整性只能靠本报告中的 SHA-256 记录核验。
