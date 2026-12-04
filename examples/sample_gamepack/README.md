# 样例游戏包（sample_gamepack）

此包**仅用于验证 Galgame 框架的加载与状态机契约**（manifest/资源/图加载与完整状态机契约），不是游戏内容，也不含真实剧本。它是仓库内自包含的极简 fixture：`LoadGamePack` 读取 `manifest.json`，`LoadGraphFromPack` 读取 `entry` 指向的剧本图，`ResolveAsset` 按 `assets` 映射定位资源；host 冒烟走完整流程（图校验、choice/guard/visibility_guard/effects、content 透传、结局）。

`manifest.json` 固定值：`title=sample`、`format_version=1`、`entry=script/story.graph.json`、`font=font/sample_zh.ttf`；`assets` 包含 `bg_sample`、`bgm_sample`、`se_click`，以及 `char_sample` / `cg_sample` / `voice_sample` 三条占位注册（分别复用包内已有的 `gfx/bg/sample_bg.png`、`gfx/bg/sample_bg.png`、`audio/se_click.wav`）。**这些占位仅用于演示 assetId 注册格式，保证资源路径可解析、不引入加载失败；真实游戏包必须替换为实际立绘 / CG / 语音资源。** `script/story.graph.json` 是随包提供的极小 v3.1 剧本图（5 节点 / 6 边），供 `LoadGraphFromPack` 与完整状态机冒烟测试使用。

## 目录

```
examples/sample_gamepack/
├── manifest.json
├── README.md
├── script/story.graph.json  # 极小 v3.1 剧本图（5 节点 / 6 边），host 冒烟走完整流程
├── font/sample.otf          # ASCII 子集（U+0020-007E），仅留作子集化示例，不用于菜单
├── font/sample_zh.ttf       # 菜单字体：Noto Sans SC 静态化，覆盖中文 shell 文案（10.6 MB）
├── font/OFL.txt             # SIL OFL 1.1 全文 + 版权声明
├── gfx/bg/sample_bg.png     # 64x36 纯色占位背景
└── audio/
    ├── se_click.wav         # 0.05 s / 8-bit / 单声道
    └── bgm_sample.wav       # 0.2 s / 8-bit / 单声道
```

## 资源来源

- `sample_bg.png`、`se_click.wav`、`bgm_sample.wav`：由 `tools/make_sample_assets.py` 用 Python 标准库生成（`zlib` + `struct` 写 PNG，`wave` 写 WAV），无第三方素材。
- `sample.otf`：从独立字体包 `F:/ai/game_dev-gamepack/font/NotoSansSC.otf` 只读子集化而来，未修改源文件。源字体版权 `© 2014-2021 Adobe (http://www.adobe.com/)`，`Noto is a trademark of Google Inc.`。**它只有 95 个 ASCII 字形，不含中文**：框架菜单文案是中文（`新游戏/读取/…`），用这个字体真机会得到「菜单全空」，因此 manifest 不再指向它，仅保留作子集化示例。
- `sample_zh.ttf`：由 Windows 随附的 `NotoSansSC-VF.ttf`（SIL OFL 1.1）用 fontTools `instantiateVariableFont(wght=400)` 静态化而来，与 `sample.otf` 同源同许可。覆盖 shell 全部中文文案，`tests/test_font_coverage.cpp` 会校验。
- `OFL.txt`：许可全文取自 `https://raw.githubusercontent.com/notofonts/noto-cjk/main/Sans/LICENSE`，并在顶部加入从源字体 name 表读取的版权声明。

## 再生成命令

在工作目录 `F:/ai/game_dev` 下执行（Python 3.14 与 fonttools/pyftsubset 为已核实可用的工具）：

```bash
# 占位 PNG 与两个 WAV
"/d/Program Files/Python314/python.exe" tools/make_sample_assets.py

# 字体子集（注意：输出目录须已存在）
mkdir -p examples/sample_gamepack/font
"/d/Program Files/Python314/Scripts/pyftsubset" \
  "F:/ai/game_dev-gamepack/font/NotoSansSC.otf" \
  --unicodes=U+0020-007E --layout-features='*' \
  --output-file="F:/ai/game_dev/examples/sample_gamepack/font/sample.otf"

# 菜单字体：可变字体静态化（wght=400，输出约 10.6 MB）
"/d/Program Files/Python314/python.exe" -c '
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
f=TTFont("C:/Windows/Fonts/NotoSansSC-VF.ttf")
instantiateVariableFont(f,{"wght":400},inplace=True)
f.save("F:/ai/game_dev/examples/sample_gamepack/font/sample_zh.ttf")
'

# 许可全文
curl -fsSL "https://raw.githubusercontent.com/notofonts/noto-cjk/main/Sans/LICENSE" \
  -o "F:/ai/game_dev/examples/sample_gamepack/font/OFL.txt"
# 随后在文件顶部补入上文“资源来源”中的版权声明
```
