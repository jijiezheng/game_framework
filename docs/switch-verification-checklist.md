# Switch 真机验证操作清单

> 用途：按本清单在 Switch 真机上逐项验收 M5 / M6 / M7a 的音频、存档恢复与背景过渡。
> host 单测已覆盖这些链路的**逻辑正确性**（218/218 通过），但**听感与手柄实操只能在真机确认**。
> 完成一项勾一项 `[x]`；任一项失败，记录现象（第 6 节）再反馈。

---

## ✅ 已备好的验证包 —— 直接用这个，不用自己构建

**`F:/ai/game_dev/game_dev-verify.nro`**（约 21.5 MB，已在 devkitPro 构建通过）
这是专门为本清单制作的验证包，已包含：

- 样例包的 BGM / SE / 背景 / 极小剧本；
- **可显示中文的菜单字体** `sample_zh.ttf`（修复前样例字体只有 95 个 ASCII 字形，真机菜单全空；现已换为覆盖全部菜单文案的 Noto Sans SC）；
- **两段真实可听辨的语音**：`voice_a`（440Hz，1.2 秒，挂 `SMP_01`）与 `voice_b`（660Hz，1.2 秒，挂 `SMP_02`），均设 `interruptPrevious=true`，可直接测听感与打断；
- 首节点 `crossfade / 400ms` 背景过渡。

仓库源码已还原到干净状态（验证用的语音 WAV 与剧本改动都已撤回），这个 nro 是留档副本，不会被日常构建覆盖。

**你只需一步**：把 `F:/ai/game_dev/game_dev-verify.nro` 拷到 SD 卡 `sd:/switch/game_dev.nro`，然后从第 2 节开始照做。

> 如想自己重建：见文末"附：自行重建验证包"。

---

## 0. 事实前提（解释为什么用 verify 包）

- 仓库自带的样例包 `examples/sample_gamepack` **没有真实语音 cue**：manifest 虽注册了 `voice_sample`（指向 0.05 秒的 `se_click.wav`），但样例剧本的 `audio` 只有 BGM 与 SE，没有 `voice` 字段，直接构建**听不到语音**。
- 真实包 `F:/ai/game_dev-gamepack` 同样无语音：`manifest.assets` 为空 `{}`，剧本无 `voice`，也没有 `audio/` 目录。
- 所以本清单改用上面准备好的 `game_dev-verify.nro`——它临时加入了可听辨的语音并已编进包，源码侧已还原。
- 另有一个已修复的问题：样例包原字体 `sample.otf` 只有 ASCII 字形，菜单中文画不出来（程序能启动但菜单全空）。verify 包已改用 `sample_zh.ttf`，并加了 `tests/test_font_coverage.cpp` 防止回归。若你手上的旧 verify 包仍显示空白菜单，请重新拷取当前文件。

---

## 2. 启动（每次上机）

- [ ] **2.1** 把 SD 卡插回 Switch，在 hbmenu 中**按住 R 键**再点开 `game_dev`（不按住 R 会导致 HID 权限不完整，按键与存档异常）。
- [ ] **2.2** 确认能进入标题菜单，看到六项：**新游戏 / 读取 / 鉴赏 / 设置 / 制作人员 / 退出**。若直接进入游戏或黑屏，记为失败并反馈。
- [ ] 按键约定（全程通用）：**A = 确认/推进**，**B = 跳到本节点末页**，**↑/↓ = 选择**，**+ = 游戏中返回标题**，**X = 游戏中打开存档**。

---

## 3. BGM / SE 验证（M5，样例包即可）

- [ ] **3.1** 标题选「新游戏」进入游戏。确认 **BGM `bgm_sample` 出声**（0.2 秒短的循环音，会反复轻响）。
- [ ] **3.2** 按 **A** 推进对话，触发第 3 个字符处的 **SE `se_click`**（短促点击声）。若按 A 只是逐字显示，再按一次 A 直到翻页，SE 在 `onSkipPolicy=play_all` 下会补播。
- [ ] **3.3** 按 **+** 返回标题，确认 **BGM 停止**。
- [ ] **3.4** 在标题选「读取」→ 若有存档，选「槽位 1 - 已保存」进入，确认 **BGM 继续播放**（不是重新从头淡入一遍）。此项与第 4 节存档验证合做即可。

---

## 4. 存档 / 读档 / 续播验证（M6，核心项）

- [ ] **4.1** 标题选「新游戏」，按 A 推进至少一页，让对话走到 **SAMPLE choose** 选项页（此时有多个选项）。
- [ ] **4.2** 按 **X** 打开存档菜单，确认显示三个槽位：`槽位 1 - 空` / `槽位 2 - 空` / `槽位 3 - 空`。
- [ ] **4.3** 用 ↑/↓ 选中「槽位 1」，按 **A** 保存。确认菜单关闭、回到游戏。
- [ ] **4.4** 按 **+** 返回标题 → 选「读取」→ 确认「槽位 1」显示 **已保存**（不再是"空"）。
- [ ] **4.5** 选中「槽位 1」按 A 读档，确认：
  - **回到刚才的对话位置**（SAMPLE choose 选项页），不是从第一句重来；
  - 背景是读档时那张，文字完整显示（读档路径按设计整页全显，不会逐字重放）；
  - **BGM 恢复播放**；
  - 按 A 仍能继续推进到 **SAMPLE final line** 直至结局（END_SAMPLE），无卡死、无黑屏。
- [ ] **4.6** 若出现 Fatal 画面并显示"读取存档失败"或"恢复后重建演出失败"，记为失败并抄下完整文案。

---

## 5. 语音听感验证（M6，用 verify 包）

verify 包里两条语音：`SMP_01` 是 `voice_a`（440Hz，约 1.2 秒），`SMP_02` 是 `voice_b`（660Hz，约 1.2 秒，音调更高，便于分辨是谁在响）。

- [ ] **5.1** 新游戏进入第一句（SAMPLE line one）时，确认**听到 voice_a 的低音（440Hz）约 1 秒**。
- [ ] **5.2** 推进到 "SAMPLE final line"（SMP_02）时，确认**听到 voice_b 的高音（660Hz）**；若上一句 voice_a 还没放完，应被立即打断、**两音不重叠**（`interruptPrevious=true`）。
- [ ] **5.3** 在设置页调低 SE 音量后重进游戏，确认**语音音量随之变小**（设计上语音复用 `se_volume`，无独立音量项）；调回后在 5.4 复核。
- [ ] **5.4** 结合第 4 节：在含语音的节点按 X 存档 → 回标题读档 → 确认**读档时不重播语音**（静默恢复），只有 BGM 续播。
- [ ] **5.5** 若语音无声：查 `sdmc:/game_dev.log` 是否有 `VOICE_LOAD_FAIL`（非 WAV 或路径未注册会静默跳过并记日志，不进 Fatal）。

---

## 6. 背景过渡验证（M7a，样例包即可）

- [ ] **6.1** 样例包第一个节点 `SMP_01` 的背景配了 `crossfade / 400ms`。因为是从"无背景"切入，没有旧图可交叉，新游戏进入时应看到背景**从底色（深蓝灰）在约 400ms 内渐显**到完整显示（crossfade 在首节点退化为淡入，符合设计）。
- [ ] **6.2** 推进到下一个换背景的节点时，确认是**渐变**而非硬切（样例包仅一张背景图，节点间 `assetId` 未变化则按设计**不触发**过渡；如需验证换背景 crossfade，需准备含两张不同 `assetId` 的包）。
- [ ] **6.3** 结合第 4 节读档：读档恢复时确认**不重放淡入**，背景直接完整显示，不闪一下渐显动画。

> 说明：M7a 的过渡只在**节点切换且 `assetId` 实际变化**时触发；同节点内重复配置不重放。样例包只有一张 `sample_bg.png`，所以能稳定验证的是"读档不重放过渡"这一项（6.3），以及首节点 fadein 的观感（6.1）。完整 crossfade 观感建议用含两张背景的自制小包。

---

## 7. 日志与失败记录

- [ ] **7.1** 日志位置：`sdmc:/game_dev.log`。每项失败时把相关片段抄下来（尤其 `VOICE_LOAD_FAIL`、`存档写入失败`、Fatal 文案）。
- [ ] **7.2** 记录以下信息一并反馈：
  - 失败项编号（如 4.5）；
  - 具体操作与按键顺序；
  - 实际现象 vs 期望现象；
  - 对应日志片段；
  - 手柄是否为 Pro/ Joy-Con、是否按住 R 进入。

---

## 附：自行重建验证包（可选）

verify 包是临时改动 + 构建 + 留档 + 还原的结果。若需重建：

1. 生成两段测试 WAV（Python 标准库即可），放到 `examples/sample_gamepack/audio/voice_a.wav`（440Hz）与 `voice_b.wav`（660Hz）。
2. 在 `examples/sample_gamepack/manifest.json` 的 `assets` 增加 `voice_a` / `voice_b` 指向这两个文件。
3. 在 `examples/sample_gamepack/script/story.graph.json` 的 `SMP_01.audio` 加 `"voice":{"assetId":"voice_a","interruptPrevious":true}`；`SMP_02.content` 加 `"audio":{"voice":{"assetId":"voice_b","interruptPrevious":true}}`。
4. devkitPro shell 执行：`make clean && make ROMFS=examples/sample_gamepack`。
5. 把 `game_dev.nro` 另存为 `game_dev-verify.nro`，再 `git checkout -- examples/sample_gamepack` 并删除两个临时 WAV，保持仓库干净。

---

## 附：host 已验证范围（无需真机重复）

以下逻辑正确性是 host 218/218 单测保证的，真机只需确认"实际听感/手感"：

- 存档往返与恢复顺序：`CommitSlotSave → attach → LoadSlotSave → StepUntilSuspendOrEnd → onAfterRestore`；
- 读档恢复静默：SE / 语音 / BGM 回调全程不重播；
- 语音回调注入、`interrupt_previous` 传递、assetId → 包内路径解析、音量映射（0..100 → 0..128）；
- 背景淡入 / crossfade 的 alpha 计算、时长钳制、读档抑制状态重置；
- 样例字体覆盖全部中文菜单文案（`tests/test_font_coverage.cpp`，修复前会失败）。
