# SDD ledger — plan: F:/ai/game_dev/docs/superpowers/plans/2026-12-04-m5-platform-backend.md

Spec (binding authority): F:/ai/game_dev/docs/superpowers/specs/2026-12-04-m5-platform-backend-design.md
Branch: `m5-platform-backend`, base HEAD `8475aa9` (plan/spec commits already on main).
Fresh run: no prior ledger for this plan. Six tasks, sequential.

## Pre-flight scan (before Task 1)

### Task pairs sharing files / interfaces

| Pair | Produces → Consumes | Finding | Ruling |
|---|---|---|---|
| T1 ↔ T4 | `presentation::ReadingSettings` / `ReadingPace` → `VnView` 构造与 `update` | 一致；T1 的 `configure` 与 T4 的注入时机未明说 | `VnView` 构造时用注入的 `ReadingSettings` 初始化 `mPace`；运行中不再重配（设置改动下次进游戏生效，spec §5.5）。 |
| T2 ↔ T3/T4/T5 | `platform_backend.h` 的类型与签名 → 实现与 main | 签名清单一致 | 逐字使用，不重命名、不加默认实现。 |
| T3 ↔ T5 | `AudioSink` / `audio()` → main 的回调与 setVolumes | 计划只写 `setVolumes` 处 null 跳过，未写回调处 | Ruling: 音频不可用时 `audio()==nullptr`，main 的两个注入回调也必须无操作返回；静音继续不 Fatal（spec §5.2）。 |
| T3 ↔ T5 | `log()` → 替代 main 的 `logStep` | main 在 `backend.init()` 之前就有 fatal 日志（V1/V2/V3），删除 `logStep` 后可能丢启动失败原因 | Ruling: `SwitchBackend::log()` 必须在 init 之前可调用（直接 stdio 写 `logPath()`，不依赖 SDL/romfs 初始化）；main 所有 `logStep` 换为 `backend.log`。 |
| T4 ↔ T5 | `VnView(void*,void*,...9参)` / `update(InputMask,float)` / `ShellViewRenderer(void*,void*)` → main | 计划写 `mPace.scaledDeltaMs(ms)` 但未定义 ms 来源 | Ruling: `VnView::update` 从 `dt`（秒，float）算 `int ms = max(0, (int)(dt*1000.0f))`，供 scaledDeltaMs 与 shouldAutoAdvance 使用；main 仍传秒并保持既有 dt clamp。 |
| T4 ↔ T5 | 两者都触及 `vnview.cpp` / `shellview.cpp` | T5 Step 3 要检查 assets 依赖，可能与 T4 改动交叉 | Ruling: T5 只允许删除 `assetsInit/assetsShutdown/logStep` 的残留调用；不改 T4 新增的输入/句柄逻辑。 |
| T1/T3/T4 ↔ 各自 | 都追加 `tests/test_main.cpp` 的 include | 顺序追加，无冲突 | 按任务顺序各自追加自己的 include，不删他人行。 |

### Per-task self-consistency

| Task | Check | Ruling |
|---|---|---|
| T1 | 5 用例与实现阈值/倍率一致；178+5=183 | 通过。 |
| T2 | 纯接口无行为测试；review rubric 可能把「无测试」列为缺陷 | Ruling: plan-mandated；以 host 全量编译 + `grep -REn "SDL2/\|switch.h"` 无命中验收，不新增测试。 |
| T3 | Files 段只列新文件与测试，Step 5 的 `git add` 却含 `tests/CMakeLists.txt` | Ruling: Step 5 的 CMakeLists 是复制残留；**不修改也不 stage `tests/CMakeLists.txt`**。`switch_backend.cpp` 由 Makefile 的 `source/platform` 目录自动纳入 Switch 构建。 |
| T3 | 4 用例 + 183 = 187；Switch 编译在 main 未接线时验证 | 通过。 |
| T4 | 2 用例 + 187 = 189；保留 4 参构造供 host | 通过。 |
| T5 | 删除 `assets.*` 的 romfs/mixer 初始化与 `logStep`，但 assets 工具函数保留 | Ruling: 单一初始化点在 `SwitchBackend`；`assets.*` 只留 SDL 纹理/字体/音效工具，不保留 `assetsInit/assetsShutdown/logStep`。 |
| T6 | §14 文案写「Plus 返回标题后 BGM 停止」，spec §5.4 是「所有退出路径停止」 | Ruling: 文档按 spec 写全部退出路径，Plus 作为其中一例；进入游戏按快照播/停、读档恢复续播。 |

Ledger rules for the whole run: every Ruling above is carried into the relevant implementer dispatch. Deferred minors from task reviews go in this ledger and are triaged by the final reviewer.

## Controller rulings during execution

- Task 1: Ruling: 倍率取整以 Step 3 的整数字面公式为准（`delta/2`、`delta*3/2`），Interfaces 注释中的「四舍五入」是措辞不一致 — 代价：奇数 ms 少 1ms 时间，玩家不可感知；不追加奇偶用例。
- Task 1: Ruling: `configure()` 清零累计停留时间是合理新局语义，保留 — 代价：若将来在游戏中热切设置，停留计时会重置一次。
- Task 1: Ruling: Important（plan-mandated）「阈值用例未真正证明归零」按补断言处理：保留 brief 指定的全部断言，再追加 `shouldAutoAdvance(1499)==false` 与 `shouldAutoAdvance(1)==true` — 代价：多两条断言，不改生产代码。
- Task 1: minor (deferred): 极大 delta 的 `int` 溢出风险；`raw_delta_ms` 负值语义未定义。帧时长与实际输入都不会触及，最终审查再判定。
- Task 3: Ruling: `PlaySeFn` 的 `double volume` 是 cue 音量倍率（`SeCue::volume` 默认 1.0，见 `source/presentation/cue.h:21` / `content.h:279`），按 0..1 → 0..100 → SDL 0..128 映射；`setVolumes(se_volume)` 再乘全局设置。Task 5 必须原样透传 cue volume，不得再乘 100 — 代价：若数据包写 0..100 的 volume，会听感过大；契约以默认 1.0 为准。
- Task 3: minor (deferred): `Mix_FadeInMusic(..., 0)` 在 Switch 实机行为未验证（构建通过）；`TTF_Init` 失败按 Fatal 与 M4 一致；`hidExit()` 对称调用无害。
- Task 3: minor (deferred): `log_started_` 在 `fopen` 成功前翻转（首次写失败会 append 旧日志）；`hidInitialize()` 返回值未判定；`Mix_FadeInMusic` 返回值未判定但 `active_` 已更新。三者均不阻塞，最终审查再判定。
- Task 4: Ruling: brief Step 2 的「签名未定义」RED 无法复现（Task 1–3 接口已存在），实际 RED 为测试文件缺失的 C1083；两个 `vnview_*` 用例作为契约锁保留，不强求行为驱动 — 代价：签名形状变更时测试会失败，但实现内部的自动翻页门控仍需代码审查看守。
- Task 4: Ruling: `main.cpp` 的旧 `update(pad, dt)` 调用导致 Switch 全量编译失败属计划顺序（Task 5 负责接线），不作为本任务缺陷 — 代价：Task 4 之后仓库在 Switch 上不可完整构建，直到 Task 5 完成。
- Task 4: minor (deferred): 两个新用例只锁签名形状，不测 `update` 行为；回调 `void*` 上下文生命周期由调用方保证（设计使然）。
- Task 5: Ruling: `main.cpp` 的 fatal 绘制目前直接用 `SDL_*` / `TTF_Font*` / `wrapText`（`:62-74`），与「main 零 SDL 头」冲突。允许 Task 5 在 `source/shellview.h/.cpp` 增设一个平台适配层 fatal 屏函数（收 `void*` 句柄 + 文本，内部 static_cast 并复用现有 drawText/wrapText），main 只调它；不得靠头文件的传递包含继续使用 SDL 类型。扩展了 Task 5 的 Files 列表，但不改变游戏行为 — 代价：shellview 多一个函数，需 Switch 构建验证。
- Task 6: Ruling: 作者指南不止一处过时表述（`:25`、`:58`、`:642` 的「真实包加载留到 M5」以及 `:785-789` 表格的「M5 平台后端渲染/真实出声」）。实包加载自 M4 起由 `packs/index.json` 支持；M5 交付真实音频，逐字/立绘/video/淡入仍归后续。Task 6 必须同步修正这些行，不只新增 §14 — 代价：文档 diff 略大，无行为风险。
- Task 6: minor (deferred): 作者指南 `:793` 仍写 host 测试「现共 150」，与当前 189/189 口径不一致；最终审查判定 → 纳入修复波次。
- Final review: Ruling: Important「`loop=false` 的 BGM 自然结束后 `active_` 未清，同名重播被吞」必修 — 代价：多一个 `Mix_PlayingMusic()` 判定与一个纯逻辑用例。
- Final review: Ruling: Important「`main.cpp` 硬编码 `sdmc:` 写探针路径」必修，改为从 `backend.saveFilePath()` 派生 — 代价：探针文件名由后端路径决定，桌面/Web 后端需提供可写路径。
- Final review: Ruling: Minor「`LoadGraphFromPack` 失败且 err 空时静默退出」纳入修复波次，补默认错误文案 — 代价：文案固定为中文，无行为风险。
- Final review: minor (deferred): `Mix_VolumeChunk` 改缓存 chunk 全局音量（同资源不同 cue 音量重叠）；`log_started_` 先翻转；`Mix_OpenAudio` 失败未退订 SDL audio 子系统；`vnview` 两用例只锁签名形状。四项不阻塞合并，最终审查已列出。

## Task status

- Task 1: complete (commits 8475aa9..b52072b, review clean after 1 fix round)
- Task 2: complete (commits b52072b..cf76594, review clean)
- Task 3: complete (commits cf76594..4d50ec1, review clean)
- Task 4: complete (commits 4d50ec1..8280f87, review clean)
- Task 5: complete (commits 8280f87..e4e1306, review clean)
- Task 6: complete (commits e4e1306..32e8e34, review clean)
- Final review: clean after one fix wave (32e8e34..145b4a8, re-review all findings addressed).
- Final verification (controller): host 190/190 green; Switch default/sample/default EXIT=0, `romfs/` only `.gitkeep`.
- Final review: Ruling: 作者指南记 189 为 M5 交付基线，修复波次新增 1 例后实测 190；差异非阻塞，不再改文档 — 代价：读者若按「现共」字面理解会少算 1 个用例。

