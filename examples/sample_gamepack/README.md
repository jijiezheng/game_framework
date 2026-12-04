# 样例游戏包（sample_gamepack）

此包**仅用于验证 Galgame 框架的加载契约**（manifest 解析、资源解析与读取），不是游戏内容，也不含可玩的剧本。它是仓库内自包含的极简 fixture：`LoadGamePack` 只需读取 `manifest.json`，`LoadGraphFromPack` 才会读取 `entry` 指向的脚本。

`manifest.json` 固定值：`title=sample`、`format_version=1`、`entry=script/story.graph.json`、`font=font/sample.otf`；`assets` 包含 `bg_sample`、`bgm_sample`、`se_click`。其中 `script/story.graph.json` 由后续任务创建，本包暂不提供，不影响仅加载 manifest 的用例。

## 目录

```
examples/sample_gamepack/
├── manifest.json
├── README.md
├── font/sample.otf          # Noto Sans SC 子集（ASCII U+0020-007E）
├── font/OFL.txt             # SIL OFL 1.1 全文 + 版权声明
├── gfx/bg/sample_bg.png     # 64x36 纯色占位背景
└── audio/
    ├── se_click.wav         # 0.05 s / 8-bit / 单声道
    └── bgm_sample.wav       # 0.2 s / 8-bit / 单声道
```

## 资源来源

- `sample_bg.png`、`se_click.wav`、`bgm_sample.wav`：由 `tools/make_sample_assets.py` 用 Python 标准库生成（`zlib` + `struct` 写 PNG，`wave` 写 WAV），无第三方素材。
- `sample.otf`：从独立字体包 `F:/ai/game_dev-gamepack/font/NotoSansSC.otf` 只读子集化而来，未修改源文件。源字体版权 `© 2014-2021 Adobe (http://www.adobe.com/)`，`Noto is a trademark of Google Inc.`。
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

# 许可全文
curl -fsSL "https://raw.githubusercontent.com/notofonts/noto-cjk/main/Sans/LICENSE" \
  -o "F:/ai/game_dev/examples/sample_gamepack/font/OFL.txt"
# 随后在文件顶部补入上文“资源来源”中的版权声明
```
