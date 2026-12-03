# SDD ledger — plan: docs/superpowers/plans/2026-12-03-galgame-core.md

## 预检扫描表（shared files / interfaces）

| 涉及任务 | 共享物 | 发现 |
| --- | --- | --- |
| T1 ↔ T6 | `State.history` / `HistoryEntry` | T1 的 `State` 片段引用了 T6 才定义的 `HistoryEntry`，会编译失败 |
| T2 ↔ T3 | `DiagnosticBus` | T2 的 `EvaluateGuard` 以 `DiagnosticBus*` 为参数且要求 emit `guard_evaluated`，但 `diag.h` 归 T3 创建 |
| T6 内部 | `StepResult` 错误态 | "wrong state returns error" 测试存在两种写法（Ended+魔法串 / 显式 Status），不唯一 |
| T7 ↔ T4 | 槽位存档内容 | `Session` 含 `const Graph*`，无法序列化；存档应只存 State 与游标，图由剧本文件重建 |
| T1 ↔ T3/T6 | `Status` 枚举 | T1 定义的 `Status` 必须包含 T6/T7 用到的全部错误码，后续任务只引用不重定义 |

## 预检裁决

- Ruling: T1 的 `State` 不含 `history` 字段；该字段由 T6 随 `HistoryEntry` 一并追加。T1 测试不涉及 history — 原因：消除跨任务前向引用；代价：T1 的 State 结构比规格概念版少一个可选字段，T6 补齐。
- Ruling: 执行顺序调整为 T1 → T3 → T2 → T4 → T5 → T6 → T7 → T8（阶段编号不变）— 原因：T3 的 `DiagnosticBus` 必须先存在，T2 才能调用 `Emit`；规格 §4 的顺序本身是建议；代价：与规格建议的 M2/M5 次序不同，但职责边界不变。
- Ruling: `StepResult::Kind` 增加 `Error`，并带 `Status status` 字段；`SubmitAdvance`/`SubmitPlayerChoice` 在挂起态不匹配时返回 `Kind::Error` — 原因：消除魔法字符串与双写法歧义；代价：StepResult 多一个枚举值，T6 测试需断言 `status == Status::InvalidSessionState`。
- Ruling: 槽位存档只保存 `State`、当前节点游标、`silent_steps`、`suspend_kind`、`history`；`Graph` 由加载剧本重建，不序列化指针 — 原因：指针不可持久化；代价：加载存档时必须先加载对应剧本。
- Ruling: T1 定义的 `Status` 必须一次性包含 `Ok, InvalidStateRef, UnsupportedEffect, TypeMismatch, InvalidGraph, UnknownGuardKind, NodeNotFound, RewindTargetNotFound, InvalidSessionState`，后续不新增枚举值（如需新错误用已有码）— 原因：跨任务类型一致性；代价：T1 初期有未使用枚举值，无害。
- Ruling: 不创建额外 git worktree，直接在本工作树的 `feature/galgame-core` 分支执行 — 原因：SDD 脚本以仓库根为基准、分支已隔离 main、无并行实现者；代价：工作树共享，但无冲突。
- Ruling: 子智能体不显式指定 model（沿用会话默认）— 原因：工具约束禁止在未由用户指定模型时设置该参数；代价：无法按角色降本，流程其余不变。

## 进度

BASE = 5c1f2878e7559d8e70fccb37c260073b9f2ae46d

## 任务 1 裁决（来自 DONE_WITH_CONCERNS）

- Ruling: 接受集合专用 `Query(State, StateRef, std::set<std::string>&)` 重载；标量重载对 collection 返回 `TypeMismatch`，T2 的 `contains` 必须用集合重载 — 原因：`Value` 是标量 tagged struct，规格伪代码的集合返回值需独立接口；代价：Query 多一个重载，已在 T2 分派中说明。
- Ruling: 接受 MSVC 19.44 `/EHs-c- /GR-` 作为 host 测试证据；GCC `-fno-exceptions -fno-rtti` 证据改由 T8 的 aarch64 GCC 交叉编译步骤提供 — 原因：本机 MinGW 下载停滞，MSVC 已给出真实 9/9 PASS；代价：GCC host 运行证据缺失，如实记录。
- Ruling: 接受 `set_flag` 仅接受 Bool、`add_item` 仅接受 String 的严格类型规则（规格 `BOOLEAN(...)`  coercion 不采纳）— 原因：与"禁止静默吞错"一致；代价：剧本中 `0/1` 作 flag 值会返回 `TypeMismatch`，需在剧本 schema 约束中体现。
- Ruling: 接受 `ApplyAll` 全有或全无语义 — 原因：避免半应用状态污染确定性；代价：与伪代码逐条应用语义不同，已写入账本。
- Ruling: 下游使用 `Value(Type, bool, double, std::string)` 四参数构造或逐字段赋值，不用少参数聚合初始化 — 原因：`Value` 非聚合体；代价：T4 加载器需显式构造。

### 任务 1 审查收尾

- ⚠️ .gitignore 核实：根 `.gitignore` 已含 `build/`、`tests/build/`，已解决。
- ⚠️ GCC no-exceptions 证据：按裁决留待 T8 的 aarch64 GCC 交叉编译步骤覆盖。
- ⚠️ 完整编译告警：报告称已清理 D9025 并给出 9/9 PASS；作为延后 Minor 交最终审查甄别。
- Task 1: minor (deferred): `state.h` 未显式 include `<vector>`，依赖 `types.h` 传递包含。
- Task 1: minor (deferred): `state.cpp` 用裸 `size_t`，未 include `<cstddef>`。
- Task 1: minor (deferred): context 查询忽略 `default_value`，与 var 语义不对称，需固定语义或加注释。
- Task 1: minor (deferred): 测试大量用 `std::map::at()`，`-fno-exceptions` 下失败会 abort，诊断性下降。
- Task 1: minor (deferred): 缺"ApplyAll 多条 effect 全部成功且按顺序累积"的直接测试。
- Task 1: minor (deferred): CMake 直接列入源文件，未抽 core 静态库（可延后到 T2+）。
- Task 1: minor (deferred): `set_var`/`set_context` 允许存 Null，语义未固定。
- Task 1: complete (commits 5c1f287..e15d4e0, review clean)

## 任务 3 裁决（来自 DONE_WITH_CONCERNS）

- Ruling: 接受 `Subscribe(nullptr, ...)` 返回 `Status::InvalidStateRef` — 原因：Status 枚举已冻结不得新增，入口拒绝比运行时空指针崩溃更符合"禁止静默吞错"；代价：错误码语义略牵强，T2/T6 不得依赖该码判断参数错误来源。
- Task 3: minor (deferred): 分发期间新增订阅者会收到本轮事件；按 YAGNI 未加快照，如需"事件快照分发"语义另立任务。
- ⚠️ Value 接口跨任务核实：报告给出完整 GREEN 日志（编译无告警、12/12 PASS），`Value` 四参构造与字段由 T1 提供，已解决。
- Task 3: minor (deferred): 分发时每次重读 `listeners_.size()`，病态订阅者持续 Subscribe 可致单次 Emit 不返回；与已延后的"事件快照分发"语义一并处理。
- Task 3: minor (deferred): `CHECK(calls <= 8)` 紧接 `CHECK(calls == 8)` 断言冗余。
- Task 3: minor (deferred): `timestamp_ms` 无测试断言（恒 0 仍可通过）。
- Task 3: minor (deferred): `NowMs` 注释称"墙钟毫秒"但 `unsigned` 会约 49.7 天回绕，需注明低 32 位语义。
- Task 3: minor (deferred): 测试 `calls < 1000` 魔数仅作防爆栈兜底，需注释或常量化。
- Task 3: complete (commits e15d4e0..dd925c5, review clean)

## 任务 2 裁决（来自 DONE 时的疑虑，进入修复）

- Ruling: `cmp` 增加同类型 Bool 的 `Eq`/`Ne` 支持（Bool 与 Number/String 跨类型仍固定 false），并补测试 `guard_cmp_bool_flag` — 原因：flags 是核心状态之一，若 guard 无法判断 flag，T6 的条件分支与结局规则将不可用；代价：偏离"Bool 固定 false"的初始解读，需同步 T5 校验器对 bool 比较的接受。
- Ruling: `Guard::children` 从 `std::vector<Guard>` 改为 `std::vector<const Guard*>`，与 `child` 一样为非拥有指针；Guard 树的生命周期由持有者（T4 加载器的 guard_pool_、测试夹具的局部 vector）保证 — 原因：C++11 不允许 `vector<Guard>` 内嵌自身，GCC 严格模式/T8 交叉编译会失败；代价：构造 Guard 树时需先建池再连指针，T4/T5 分派必须说明。

### 任务 2 修复轮 1

- Task 2: fix round 1/5 (2 addressed, 0 open; commits cbdf84b..bfbb086) — 定向复审：Bool Eq/Ne 与 children 非拥有指针均 ADDRESSED，无新 Critical/Important。
- Task 2: minor (deferred): `test_guard.cpp:295-299` "未设置 flag 默认为 false" 未重置 `out`，若求值器不写 out 仍通过。
- Ruling: 同步计划与规格中的 `Guard.children` 为非拥有指针（提交 4ee8902），并重生成 T4/T5 简报 — 原因：复审范围外观察指出旧接口会让 T4/T5 照抄失败；代价：文档偏离原始大纲的 `List<Guard>` 表述，但属于 C++11 必然修正。
- Ruling: Guard 树节点必须地址稳定（用 `std::deque` / `reserve` / 独立分配），T4/T5 分派须显式说明 — 原因：非拥有指针在扩容时失效；代价：加载器构造稍复杂。

### 任务 2 审查收尾

- ⚠️ Query 语义核实：已确认 `state.cpp:109-115` 集合重载对非 collection ns 返回 `InvalidStateRef`、缺失集合返回空集；标量重载对 collection 返回 `TypeMismatch`、缺失 flag 默认 false（T1 测试覆盖）。已解决。
- Ruling: 接受 `contains` 非字符串 item 返回 false（不报 `TypeMismatch`）— 原因：字符串集合中不可能存在非字符串元素，false 是确定语义且不与"禁止静默吞错"冲突；代价：该行为由测试固定，T5 校验器不得把它当错误。
- ⚠️ 范围提示：审查包基线 e15d4e0 含 T3 的 dd925c5 提交，审查者已排除，不计为 T2 缺陷；后续 BASE 用当前 HEAD。
- Task 2: minor (deferred): `guard_eval_is_pure` 未对比带 diag / 无 diag 的返回值。
- Task 2: minor (deferred): 错误路径未断言 `out` 保持哨兵值。
- Task 2: minor (deferred): `cmp` 左侧 collection → `TypeMismatch` 无测试覆盖。
- Task 2: minor (deferred): `and`/`or` 结构重复，可合并。
- Task 2: minor (deferred): `NumberValue`/`StringValue` 在 test_guard.cpp 与 test_diag.cpp 重复，可下沉 test_harness.h。
- Task 2: minor (deferred): 空 children 恒等式、and/or 中 null 子节点未测。
- Task 2: complete (commits e15d4e0..bfbb086, 1 fix round, review clean)

## 模型通道裁决

- Ruling: 子代理统一使用官方 `minimax-cn-coding-plan/MiniMax-M3.1-Flash`（用户明示）— 原因：会话默认通道在任务 4 分派时报 "Free usage limit reached"；deepseek 通道报 "Insufficient Balance"；用户指定用官方 minimax。代价：官方通道若同样限额，需用户充值或改换通道。
- Ruling: 中止误发的 nvidia 通道 minimax 实例（ses_dc39ba492ffe3ZJ8OwBZ60Fw3R），要求其清理工作树后用官方通道重派任务 4 — 原因：避免两个实现者并行改同一批文件造成冲突；代价：一次额外往返。
- 通道探测结论：deepseek 报 Insufficient Balance；google 报 ECONNREFUSED；官方 minimax 通道可用。

## 任务 4 裁决（来自 DONE_WITH_CONCERNS）

- Ruling: `content` 透传要求放宽为**语义等价 + 键序保持**，删除 330 行原文扫描器，改用 `nlohmann::ordered_json` 解析 + `dump()`；测试改名 `loader_preserves_opaque_content_semantically` — 原因：330 行手写扫描器违反"最简实现"，且表现层不关心空白/转义形态；代价：不再是逐字节一致（规格 §5.1.1 已同步表述）。
- Ruling: 接受实现者定稿的剧本 JSON 编码（状态引用 ns/value、运算符 eq..ge、效果 op/key/value、条件树 kind+children/child/left+op+right/collection+item、结局 ending_id），并写入规格 §5.1.1 冻结 — 原因：规格未给 JSON 形状，必须有一份唯一约定以防 T5/T6/T8 漂移；代价：规格新增小节。
- Ruling: 接受加载器严格度（kind/mode 必填枚举、id 非空否则 `InvalidGraph`；effect.op 与 ns 不在加载期校验；未知 guard kind 返回 `UnknownGuardKind`） — 原因：防枚举写错后静默失效，同时避免与状态引擎重复定义枚举；代价：T5/T6/T8 的剧本夹具必须写全 kind/mode。
- Ruling: 接受 `Graph` 不可拷贝（仅可移动） — 原因：`Edge` 内 Guard 裸指针指向原图；代价：T5/T6/T7 不得按值复制 Graph。
- Ruling: 本期不改 `Makefile`（`SOURCES := source` 不含 `source/core/*.cpp`） — 原因：交付边界为"核心+单测"，Switch 接入另立阶段；T8 只做 GCC 语法/交叉编译校验；代价：Switch 侧尚未纳入核心。

### 任务 4 修复轮 1

- Task 4: fix round 1/5 (1 addressed, 0 open; commits a3d8675..7994268) — 定向复审：扫描器删除、ordered_json 透传、测试改名与断言、函数长度合规全部 ADDRESSED，无新 Critical/Important；复审另独立编译探针验证键序变异会让 4 处断言转红。
- Task 4: minor (deferred): 修复报告自检称 test_loader.cpp 最长函数 30 行，实测 `CheckMinimalEdge` 50 行；约束仍满足但自检口径不实。
- Task 4: minor (deferred): `ordered_json` 的成员查找为线性扫描（剧本规模下可忽略）。
- Ruling: 计划文档 `content` 透传措辞对齐为"语义等价、键序保持"（提交 a965d97）— 原因：复审指出计划与规格表述不一致；代价：无。

### 任务 4 审查收尾（⚠️ 逐条裁定）

- ⚠️ Switch 侧构建未含 `source/core/*.cpp`：Ruling: 本期不改 Makefile，T8 用 aarch64 GCC 直接交叉编译核心源码提供证据，Switch 接入另立阶段 — 原因：交付边界为"核心+单测"；代价：Switch 产物仍不含核心。
- ⚠️ `Graph` 不可拷贝/非聚合体：Ruling: 维持现状，T5/T6/T7 一律不得按值复制或聚合初始化 `Graph` — 原因：`Edge` 内 Guard 裸指针指向本图；代价：后续任务须用引用或移动。
- ⚠️ `label` 是否必填：Ruling: 加载器不拦空 label，非空校验归属 T5 校验器的 `CHOICE_MISSING_LABEL` — 原因：校验器才是"静态合法性"职责所在；代价：加载阶段仍允许空 label。
- ⚠️ `version` 未校验：Ruling: version 校验放在 T5 校验器，若 JSON 含 `version` 且不等于 `"3.1"` 报 ERROR `VERSION_MISMATCH`（复用 `InvalidGraph` 语义，不新增枚举），缺失则不报错 — 原因：校验期比加载期更合适，且 T4 加载器已冻结；代价：T5 增加一条检查。
- ⚠️ 规格 §5.1 示例 JSON 含 `"mode": "choice | auto"` 占位写法，照抄会被枚举校验拒绝：Ruling: 已把示例改为 `"mode": "choice"`（提交 2f86a3d） — 原因：避免 T8 示例剧本照抄失败；代价：无。
- Task 4: minor (deferred): `content` 显式 null 时 `content_raw` 为 `"null"` 而非空串，与 graph.h 自述的缺省语义分叉。
- Task 4: minor (deferred): `cmp` 缺 `op`/`right` 时静默取默认（`eq` / Null），剧本笔误加载期无声。
- Task 4: minor (deferred): 报告自审行数与最长函数统计不实（graph.h 实测 100 行、test_loader.cpp 442 行、CheckMinimalEdge 50 行）。
- Task 4: minor (deferred): `LoadGraph` 成功重载会替换 `out`，此前取得的 Guard 指针悬空，接口注释未提示。
- Task 4: minor (deferred): `Edge::priority` 取值用 `static_cast<int>`，超界静默截断。
- Task 4: minor (deferred): `graph.cpp` 623 行解析与字段读取同处一个编译单元；若 T5/T6 继续加字段解析，届时拆 `graph_parse.cpp`。
- Task 4: complete (commits 4ee8902..7994268, 1 fix round, review clean)

## 任务 5 状态（实现者中断，控制者核实性收尾）

- 环境事件：任务 5 实现子代理在提交前被 Token Plan 额度上限中断（错误码 2067），工作树留下未提交改动（validator.h/.cpp、test_validator.cpp、graph.h/.cpp 的 version 字段、CMakeLists）。
- 控制者核实：MSVC+Ninja 完整重建并运行套件 → 40 个测试 0 失败；逐行核对 `validator.cpp` 与规格 §8 三段检查一致；核对 `test_validator.cpp` 断言为具体值比较；确认无异常/RTTI、函数 ≤50 行、注释中文。
- 控制者补写报告 `task-5-report.md`（如实标注 RED 证据缺失，未臆造），并提交 `c55ae3d feat: M3 static graph validator`。
- Ruling: 任务 5 的实现由子代理产出、控制者只做核实与提交，不重写实现 — 原因：实现已完整且通过测试，重写会引入不必要风险；代价：缺少独立实现者的 RED 证据，已在报告中标注。
- Task 5: minor (deferred): `IsLiteralTrue` 对 `not` 节点返回 false，可能让 `ROUTER_WITHOUT_FALLBACK` 多报一次告警（告警非错误）。
- Ruling: `VERSION_MISMATCH` 采用宽松策略（version 缺失不报错，存在且非 "3.1" 才报错）— 原因：缺失 version 的旧剧本仍可用；代价：无法发现未标注版本的剧本。

### 任务 5 审查收尾（⚠️ 逐条裁定）

- ⚠️ 非字符串 version：`"version": 3` 在加载期返回 `InvalidGraph`（类型不符），不会走到 `VERSION_MISMATCH`：Ruling: 接受现状 — 原因：加载期类型错误比校验期语义错误更早暴露，且不新增错误路径；代价：数值版本剧本得到 InvalidGraph 而非 VERSION_MISMATCH。
- ⚠️ `Graph::version` 属简报清单外改动：Ruling: 已授权（分派时明确要求），确认通过 — 原因：不携带版本就无法做版本校验；代价：无。
- ⚠️ `ValidateGraph` 生产链路未接线（仅测试调用）：Ruling: 本期不接线到应用层 — 原因：交付边界为"核心+单测"，应用层接线属后续 Switch/PC 接入阶段；T8 集成测试必须对集成剧本跑一次 `ValidateGraph` 并断言 0 error。代价：现阶段校验器只在测试中被调用。
- ⚠️ 未用真实剧本回归：Ruling: 不回归 `romfs/script/story.json` — 原因：该文件是 v1 指令流格式，不适用 v3.1 图校验；改由 T8 集成剧本覆盖。代价：v1 剧本与 v3.1 图的迁移不在本期。
- Task 5: minor (deferred): `global_fallback_target_id` 从未被校验（节点级兜底有校验），悬空全局兜底会通过校验。
- Task 5: minor (deferred): 注释"第三段：分流确定性与静默环路提示"承诺了未实现的环路检测。
- Task 5: minor (deferred): 未知 guard kind 依赖"加载器已拦"的隐含前提，对手写 Graph 调用 `ValidateGraph` 会静默跳过。
- Task 5: minor (deferred): op/命名空间白名单在运行期（state.cpp）与校验期（validator.cpp）各写一份，存在漂移风险。
- Task 5: minor (deferred): 出边查找 O(E) 且被调用三次，整体 O(V·E)。
- Task 5: minor (deferred): 纯函数测试只比对计数，无法捕获"改写 Guard 但池大小不变"。
- Task 5: minor (deferred): 加载器新增的 `version` 类型不符 → `InvalidGraph` 无直接测试。
- Task 5: minor (deferred): 报告称 12 个用例实为 11 个；"not 条件导致误报"的措辞不准（该告警本就是正确的）。
- Task 5: complete (commits 2f86a3d..c55ae3d, review clean)

### 新增任务 T5b：校验器补强（控制者自建，排在 T6 之后派发）

范围（全部来自任务 5 审查的次要项中价值高、成本低者）：
1. 校验 `graph.global_fallback_target_id` 存在性 → ERROR `INVALID_GLOBAL_FALLBACK_TARGET`。
2. 未知 guard kind → 报 ERROR `INVALID_GUARD_KIND`（不再依赖加载器隐含前提）。
3. 纯函数测试补强：校验前后比对一条 guard 的 `kind`/`left.ns`/`left.key`。
4. 加载器测试补：`"version": 3` → `Status::InvalidGraph`。
5. 注释措辞修正：第三段不再声称"静默环路提示"。

## 任务 6 裁决（来自 DONE 时的疑虑）

- Ruling: 接受兜底链深度上限复用 `max_silent_steps`（默认 64） — 原因：规格未定义兜底互指的终止条件，上限可防无限递归；代价：兜底链超过 64 层会停在 `system_dead_end`。
- Ruling: 接受"会话已结算后再次 `StepUntilSuspendOrEnd` 返回 `Error`/`InvalidSessionState`"（非幂等返回 Ended）— 原因：显式报错优于重复返回终局，避免上层误判仍在进行；代价：调用方需自行缓存终局结果。
- Ruling: 接受 `SubmitPlayerChoice` 不额外校验 `visibility_guard` — 原因：规格的三条 assert 未含该项，可见性属表现层职责；代价：绕开表现层直接调用可提交不可见选项。
- Ruling: T7 的 checkpoint 采集点定为 `transition_taken` 事件（此时边 effects 已应用、目标节点未进入），`read_nodes` 累积由 T7 负责 — 原因：与 M6 快照时点定义一致；代价：T7 需订阅诊断事件。

### 任务 6 审查结果（需要修复）

审查结论：规格点名的行为分支全部正确实现，但有 1 个行为错误、3 类规格行为无测试锚点、1 处规格冲突未裁定。

裁决：
- Ruling: 兜底链跳数上限改为独立常量 `kMaxFallbackHops = 8`，不再复用 `max_silent_steps` — 原因：兜底跳数与静默连步是两个无关概念，耦合会在 `max_silent_steps=1` 这类合法配置下提前收尾；代价：多一个常量。
- Ruling: 结构性失败（guard 求值失败 / effects 应用失败 / 节点不存在）改为"返回显式 `Status` + 同时 emit 一条 `fallback_or_circuit_break` 诊断事件（携带失败原因）"，不进兜底链 — 原因：兼顾 §5.3-9 的可追踪要求与"硬错误不该被兜底掩盖"；代价：诊断事件类型复用兜底事件名，reason 需区分。规格 §5.3-9 已据此改写。
- Ruling: 接受实现对图级 `global_fallback_target_id` 的存在性检查（规格 §9 已同步补写该检查）— 原因：悬空全局兜底会跳到不存在的节点；代价：偏离原伪代码字面，但更安全且已写回规格。
- 修复范围（派发实现者）：独立兜底跳数常量 + 两级兜底链用例；visibility_guard 可见性过滤用例；"锁定选项 + 可用 auto ⇒ NeedAdvance"用例；`NO_AVAILABLE_AUTO_EDGE` 用例；结构性失败补诊断事件。
- 额外批准的小改（次要项中成本极低者）：`ResumeSuspended` 校验节点 kind 为 presentation；`MakeError` 携带出错时的 `session.state` 快照；删除与 `EvaluateGuard` 重复的空 guard 包装 `EvalOptional`。
- Task 6: minor (deferred): `SubmitPlayerChoice` 不校验 `visibility_guard`（属表现层职责，待规格补充说明）。
- Task 6: minor (deferred): `machine.cpp` 引入 `<json.hpp>` 仅用于诊断快照（`Value` 只支持标量），核心多一个第三方依赖。
- Task 6: minor (deferred): 报告行数/函数长度数字与实现不符（591 vs 615、37 vs 39）。

### 任务 5b 完成

- Task 5b: complete (commits c3260b2..7c3b768, 55/55 测试通过) — 新增 `INVALID_GLOBAL_FALLBACK_TARGET` 与 `INVALID_GUARD_KIND`；补 cmp 条件逐字段比对断言与 `"version": 3` → `InvalidGraph`；修正第三段注释。
- Ruling: `INVALID_GLOBAL_FALLBACK_TARGET` 的 subject 取字段名 `global_fallback_target_id`、detail 取悬空目标 id（与 `VERSION_MISMATCH` 同口径）— 原因：简报两处措辞可同值会歧义，采用既有 code 的统一口径；代价：与简报字面顺序不同，已由测试锁定。
- Task 5b: minor (deferred): 实现者自审发现手写 `Edge` 未初始化 `visibility_guard` 导致 0xC0000005，已显式初始化并抽出造边辅助函数（提示：后续任务手写 Edge 时必须全字段初始化）。
- Task 5b: minor (deferred): 简报称基线 40 个用例，实际基线已为 52 个（计划基线已过期）。

### 任务 6 修复轮 1 与完成

- Task 6: fix round 1/5 (8 addressed, 0 open; commits 4734814..3c31f01) — 定向复审逐条 ADDRESSED，且复审逐个推演了旧实现/变异下的失败点，确认新用例真实可转红，既有断言未被改松。
- Task 6: minor (deferred): `kMaxFallbackHops = 8` 把默认兜底链深度从 64 收窄到 8，9 级以上合法兜底链会以 `system_dead_end` 收尾；待按真实剧本最长兜底链复核。
- Task 6: minor (deferred): `fallback_or_circuit_break` 事件类型同时承载"兜底/熔断"与"硬错误"两类语义，订阅方需靠 `reason` 区分。
- Task 6: minor (deferred): `NODE_NOT_FOUND`/`INVALID_NODE_KIND`/`NODE_KIND_MISMATCH` 三条结构性失败路径无专属用例。
- Task 6: minor (deferred): 报告计数笔误（`MakeError` 调用点 18 处非 16、`EvaluateGuard` 直接调用 5 处非 4）。
- Task 6: complete (commits c55ae3d..3c31f01, 1 fix round, review clean)
- 环境核实：`include/json.hpp` 在 `__cpp_exceptions` 未定义时把 `JSON_THROW` 映射为 `std::abort()`，因此 `-fno-exceptions` 下不会编译进 `throw` 关键字 —— T8 的 GCC 交叉编译不会因此失败。

## 任务 7 裁决（来自 DONE_WITH_CONCERNS）

- Ruling: 接受 `RewindStore` 保持 `const` 引用、以等价语义实现"截断更晚快照"（拒绝晚于当前历史长度的步号 + 写新快照时物理丢弃更晚旧快照） — 原因：简报签名逐字为 const 引用，且等价语义已由 `manager_unknown_rewind_step_after_truncate_returns_error` 等用例钉住；代价：回溯"当场删除"不是物理行为，订阅方需靠错误码感知。
- Ruling: 接受 `SaveBackend::Load` 键不存在复用 `Status::NodeNotFound` — 原因：Status 枚举冻结且无通用 NotFound；代价：错误码语义偏窄，已在 `manager.h` 写明约定。
- Ruling: 接受简报外新增的 4 个 API（`LoadGlobalState`、带 `StepResult&` 的 `RewindToStep` 重载、`ReadNodeCollector`、`RewindRecorder`） — 原因：分别对应"全局状态持久化""回溯后台词交回表现层""核心累积 read_nodes""checkpoint 从 transition_taken 采集"四条裁决；代价：接口面比简报大，须在最终审查中确认无过度设计。
- Ruling: 接受 `CommitEndingToGlobal` 的读-改-写语义 — 原因：跨线合并不能丢数据；代价：全局存档损坏时结局提交会报错（不静默吞错，符合约束）。

### 任务 7 审查结果（需要修复）

审查结论：规格硬约束全部满足，快照时点/更早节点零重放/read_nodes 只来自 node_entered/跨线并集不丢/存档不含 Graph 五项关键不变量均核到真实代码路径并有可失败断言；剩余两条重要问题集中在存档加载的严格性。

裁决与修复范围（派发实现者）：
- Ruling: `variables`/`context` 的值必须是 bool/number/string/null 四种标量之一，其它形状返回 `InvalidSessionState`（null 是合法值，不得判非法）— 原因：与同文件 flags/collections/history 的严格校验对齐，消除"损坏存档静默降级为 Null"的吞错；代价：更严格的存档格式契约。
- Ruling: 补损坏存档测试（非 JSON 文本 / format 不符 / 缺 state / variables 含对象或数组 ⇒ `InvalidSessionState` 且 session 未被改写；并补 null 值合法的对照用例）— 原因：该规则原写在头文件却零断言覆盖；代价：无。
- 【批准的小改】`RecordCheckpoint` 校验 `step_index == state.history.size()`，不符返回错误码。
- 【批准的小改】`LoadSlotSave` 校验存档游标节点存在于 `session.graph`，否则返回错误且 session 不变。
- 【批准的小改】补"回溯到终点前一步 ⇒ Ended 且 ending_id 正确"的用例。
- Ruling: 维持 `RewindStore` 的 const 引用与等价语义（审查再次请求改签名，控制者驳回：简报签名逐字为 const，等价语义已有断言钉住）；改为在 `manager.h` 注释写明"有效回溯步号区间为 [0, history.size()]"— 代价：物理删除仍推迟到下一次写快照。
- Task 7: minor (deferred): State↔JSON 编解码在 machine.cpp 与 manager.cpp 各写一份且已分叉（共享 codec 抽取属较大重构）。
- Task 7: minor (deferred): `SaveBackend::Load` 的"键不存在"与"读失败"共用 `NodeNotFound`，平台层若误用会导致覆盖旧全局存档（静默数据丢失风险）。
- Task 7: minor (deferred): `DiagnosticBus` 无退订通道，`RewindRecorder` 持有裸指针依赖生命周期约定。
- Task 7: minor (deferred): 存档格式标记槽位与全局共用一个 tag。
- Task 7: minor (deferred): `doc["slot"]` 写而不读；`silent_steps` 读取无符号/范围校验。
- Task 7: minor (deferred): `manager.cpp` 564 行同时承担 JSON 编解码/槽位存档/回溯/两个事件收集器四件事。

### 任务 7 修复轮 1 与完成

- Task 7: fix round 1/5 (commits b8ead9e..cf14116) — 审查点名的修复范围已全部落地：`variables`/`context` 仅接受 bool/number/string/null 标量（对象、数组判 `InvalidSessionState`）、`RecordCheckpoint` 校验 `step_index == state.history.size()`、`LoadSlotSave` 校验游标节点存在于剧本且失败不改写 session、补"回溯到终点前一步 ⇒ Ended 且 ending_id 正确"用例。
- Task 7: 用例数 8 → 15（新增 3 个损坏存档用例、1 个 null 合法对照、1 个 checkpoint 步号不符、1 个未知游标节点、1 个终点回溯）。
- 环境证据（控制者实测，非实现者自述）：独立目录干净构建 MSVC 19.44 `/EHs-c- /GR-`，**81/81 PASS，0 断言失败**；`aarch64-none-elf-g++ 16.1.0 -std=c++11 -fno-exceptions -fno-rtti -Wall -Wextra` 交叉编译 `state/diag/guard/graph/validator/machine/manager` **7 个 TU 零告警**。T8 交叉编译证据由此补齐。
- 待办：本修复轮尚未复审；复审通过后方可标 `Task 7: complete`。
- Task 7: minor (deferred): `kMaxFallbackHops = 8` 收窄兜底链深度（承自任务 6），真实剧本最长兜底链仍未复核。

## 任务 8 完成（控制者核验补录）

- Task 8: complete (commits 893eedf, 收尾 cf14116) — `tests/test_integration.cpp` 两个用例覆盖计划点名的端到端场景：`presentation` → 2 条带 guard 的 `choice` → `presentation` 支线 → `router` → 2 个 `terminal` + `system_dead_end`；额外覆盖"回溯不重放更早节点 `entry_effects`"的集成路径。
- 验收实测（控制者 01:19 执行，非实现者自述）：
  - 独立目录干净构建 MSVC 19.44 `/EHs-c- /GR-`：**81/81 PASS，0 断言失败**。
  - `grep -rn "SDL2|switch.h" source/core/` 无命中；`throw|try|catch|dynamic_cast|typeid` 无命中。
  - `aarch64-none-elf-g++ 16.1.0 -std=c++11 -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic` 交叉编译 7 个核心 TU：**7/7 零告警**。
- 边界核实：`source/vn.cpp`、`source/main.cpp`、`Makefile` 自 `5c1f287` 之后零改动，符合"本期不接入 Switch 构建"的交付边界。
- 记录缺口（如实标注）：`task-8-report.md` 未产出；`893eedf` 提交信息含 "cross-compile check"，但该提交仅新增测试文件，交叉编译证据系 01:19 由控制者补测补录，非提交当时留痕。
- Task 8: minor (deferred): 集成测试断言 `fallback_or_circuit_break == 0`，端到端场景**未覆盖兜底链**；`MAX_SILENT_STEPS_EXCEEDED` 与两级兜底目前只有 M4 单测覆盖，无集成层验证。
- 计划状态：任务 1–8 全部有提交，代码侧无未完成项。

## 计划外修复：结构性失败与变量默认值（c96d119）

- 三处核心缺陷由控制者修复并提交（非 SDD 派发，用户裁定方案后执行）：
  1. `entry_effects` 重放：进入节点改用 `context.entered_node_id` 判定，结构性失败后重试不再重复应用（原违反 §5.3-4）。
  2. 结局规则求值失败被当作正常结算：`FinishTerminal` 返回 `Error` 时改为 `VisitOutcome::Failed`，不再置 `suspend_kind = Ended`；`RunMachine` 失败分支不再清挂起态，消费边失败时保留挂起态以便重试/改选。
  3. `declarations.vars` 默认值不生效：加载期把声明值回填到 guard 中未显式写 `default_value` 的 var 引用（§5.1/§5.2 歧义取 A 方案：加载期回填，`Query` 保持纯函数，不加 API）。
- 证据：先红后绿 —— 3 个新用例在旧实现下分别断言失败于 `test_loader.cpp:487`、`test_machine.cpp:1081`、`test_machine.cpp:1095`；修复后 **84/84 PASS**，无回归。`aarch64-none-elf-g++ 16.1.0 -Wall -Wextra -Wpedantic` 交叉编译 7/7 TU 零告警。
- 影响面：`Session.state.context` 新增 `entered_node_id` 键，随存档与快照自动携带。旧存档缺该键时按"未进入"处理，若上层对已挂起会话调用 `StepUntilSuspendOrEnd` 会重放一次 `entry_effects`；正常流程（挂起态只调 `SubmitAdvance`/`SubmitPlayerChoice`）不受影响。
- 仍待处理：`kMaxFallbackHops = 8` 的兜底链深度上限未按真实剧本复核；任务 7 修复轮复审未做。

### 兜底链深度复核与修复（17e7615）

- 复核方法：用独立探针（`F:\tmp\probe.cpp`，不进仓库）跑人工生成的 7/8/9/10 级兜底链剧本，实测边界。
- 复核结论（修复前）：7 跳、8 跳抵达 `end_chain`；**9 跳、10 跳被截断为 `system_dead_end`，停在 n8**。`kMaxFallbackHops = 8` 会截断合法长链，且 A→B→A 环要白跑 8 跳才被计数上限兜住，诊断上无法区分"环"与"链太长"。
- 修复：`HandleFallback` 增加已访问节点集合，同一节点第二次成为兜底起点即熔断（`FALLBACK_CYCLE_DETECTED`）；跳数上限 8 → 64，仅作超长异常链防御（`FALLBACK_HOP_LIMIT_EXCEEDED`）。
- 复核后实测：8/9/10 跳均抵达 `end_chain`（n8/n9/n10）。
- 证据：先红后绿 —— 2 个新用例在旧实现下失败于 `test_machine.cpp:1149/1150`、`test_machine.cpp:1175`；修复后 **86/86 PASS**；aarch64 GCC 16.1.0 交叉编译 7/7 TU 零告警。
- 残留：环检测的作用域是单次 `RunMachine` 调用（兜底链不跨调用），跨调用反复触发兜底仍只受各次调用内的上限约束；正常剧本不构成问题。

### 任务 7 遗留复审与修复（42c945f）

- 复审结论：功能层 15 个用例无问题，遗留问题集中在接口契约与对象生命周期。
- 已修 1（丢档风险）：`SaveBackend` 新增纯虚 `Exists(key, out)`。`CommitEndingToGlobal` 的读-改-写在 `Load` 报 `NodeNotFound` 时二次确认：存档存在却读不出来 ⇒ 返回 `InvalidSessionState` 且不写入。原实现会把"读失败"当成"无旧档"，用新数据覆盖旧全局存档。
- 已修 2（悬空回调）：`DiagnosticBus` 新增 `Unsubscribe`；`ReadNodeCollector` / `RewindRecorder` 析构自动退订，并提供显式 `Detach()`。原实现订阅后无解除通道，记录器先析构会导致总线回调到已销毁对象。
- 证据：先红后绿 —— `manager_global_read_failure_does_not_overwrite` 在旧实现下失败于 `test_manager.cpp:844/845`（返回 Ok 且 `save_calls == 1`，即真的覆盖了旧档）；修复后 **90/90 PASS**；aarch64 GCC 16.1.0 交叉编译 7/7 TU 零告警。
- ⚠️ 破坏性变更：`SaveBackend::Exists` 为纯虚函数，任何外部平台后端实现都必须补该方法。
- 未处理（记录在案）：`silent_steps` 读取无范围校验（`manager.cpp:564` 直接 `static_cast<int>`）；`doc["slot"]` 只写不读；槽位与全局共用同一个 `format` tag；`State`↔JSON 编解码在 `machine.cpp` 与 `manager.cpp` 各一份；`manager.cpp` 职责过多。

