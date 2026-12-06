# T5 实施报告：文档与约束核对

- 分支：`feature/boot-presentation-capabilities`（基线 HEAD `a3ac11a`）
- 提交：`a4391b11b6bad6e87a0741a3df8a1ce47a16af0e`（`docs: document timed node, flash, transition color, map fade and stopSe`）
- 改动文件：`docs/galgame-authoring-guide.md`、`docs/framework-game-contract.md`、`docs/switch-verification-checklist.md`（仅文档；未改源码、测试、计划或设计稿）

## 1. 接线核验（只读）

命令：`grep -n 'test_timed_node.cpp\|test_screen_flash.cpp\|test_cursor_se.cpp' tests/test_main.cpp`

```
20:#include "test_cursor_se.cpp"
22:#include "test_timed_node.cpp"
23:#include "test_screen_flash.cpp"
```

两行 include 各出现一次、位置在 `test_cursor_se.cpp` 之后；`tests/test_main.cpp` 未改动。

## 2. 文档落点

- `docs/galgame-authoring-guide.md:106-113`：节点 kind 白名单补 `timed`（四个 → 五个）。
- `docs/galgame-authoring-guide.md:994-1059`：新增 §13.9，分五节说明 timed 逐页自动推进 / 选项降级 / 恢复抑制、`transition.color`、`screenEffects[flash]` 的颜色与 `immediate` 边界、`menuMap.fadeMs`、`stopSeOnEnter`；明确方向键 / 定时驱动、无鼠标、真机视觉需人工验收。
- `docs/galgame-authoring-guide.md:1071`（§14.1）：说明 timed 节点级定时与设置驱动自动翻页互斥。
- `docs/framework-game-contract.md:119-132`：新增 §3.4 解析契约表，覆盖五组字段的缺省、非法值降级、运行时语义、`format_version` 不变；原 §3.4 顺延为 §3.5。
- `docs/framework-game-contract.md:187`：§5.1 节点 kind 补 `timed`。
- `docs/switch-verification-checklist.md:97-115`：§7a 说明补验收边界；新增 7a.9–7a.14（白闪颜色、定时推进、贴图淡入、底色可配、停 SE 保留语音、读档后 timed 不跳走）。

## 3. 约束核对输出

```
$ grep -rn 'flash\|fadeMs\|screenEffects\|stopSeOnEnter\|timed.*delay' source/core/ || echo "core clean"
core clean

$ git diff d891fcd..HEAD --exit-code tests/CMakeLists.txt && echo "CMakeLists unchanged"
CMakeLists unchanged

$ grep -n 'format_version' source/manifest/manifest.cpp | head -3
77:    const json *version = FindMember(doc, "format_version");
79:        return Fail(ManifestStatus::UnsupportedVersion, "unsupported format_version", error);
92:    parsed.format_version = 1;
```

## 4. 测试结果

- 构建：`cmake --build tests/build -j 4` 成功（25/25；仅两处既有 C4530 警告）。
- 运行：`./tests/build/core_tests.exe` → `368 个测试，0 个失败，0 处断言失败`。
- Switch 真机未在本任务执行；闪光的实际颜色、淡入观感、停音听感按清单 §7a.9–7a.14 人工验收。

T5 完成，任务结束。
