# 通用 Galgame 框架 v3.1 核心冻结版 — 六模块设计规格

> 本文档是**实现期防偏差基准**。任何实现若与本文语义冲突，以本文为准；要改本文必须先获得确认。
> 本文记录原始大纲，并补入已确认的环境约束与架构决定（标注「已确认决定」的部分）。

---

## 1. 意图与背景

当前仓库是 `source/vn.cpp` 的 **v1 指令流引擎**（`bg/show/hide/say/choice/goto/end`），剧情、表现、平台耦合在一个类里。

目标是把它重构成**数据驱动的通用 galgame 框架**：

- 同一个可执行文件，换 `romfs/script/` 下的剧本图 JSON 和素材，就能玩不同的游戏。
- 核心逻辑与剧情内容、立绘/背景名、台词字段、SDL/Switch 平台彻底解耦。
- 核心 6 模块必须是确定性、可快照、可回溯、可单测的纯逻辑。

## 2. 目标 / 非目标 / 反目标

**目标**

1. 按依赖从底向上拆成 6 个高内聚、低耦合模块（M1–M6）。
2. 核心与平台无关：同一份 C++ 核心既能在 PC 上跑单测，也能在 Switch 上跑游戏。
3. 表现层只消费核心输出的显式协议，核心对 `content` 一无所知。
4. 所有决策可复现：相同输入 + 相同状态 ⇒ 相同结果；无隐式副作用。
5. 存档、全局鉴赏、回溯跨线一致，回溯不重跑旧节点 `entryEffects`。

**非目标（本期不做）**

- 剧本编辑器、可视化节点编辑器 UI。
- 立绘/背景/音频/字体的具体渲染与资源管理实现细节（由 v3.1 表现层独立承担，不依赖旧引擎）。
- 联网、云存档、成就系统。
- 任何具体剧情内容（示例剧本仅用于验证）。

**反目标（出现即视为偏差）**

- 核心模块里出现立绘名、背景名、台词字段、字体、颜色、坐标等表现层概念。
- `Guard Evaluator` 读时钟、随机数、外部文件或修改 `state`。
- 回溯时重新执行旧节点的 `entryEffects`。
- `presentation` 节点在存在可用 `choice` 时偷偷走 `auto`。
- 无可用边或熔断静默发生，不产生诊断事件。

## 3. 约束与已确认决定

| 项 | 决定 | 来源 |
| --- | --- | --- |
| 运行目标 | PC + Switch 双目标；核心不 include `SDL2`/`switch.h` | 已确认（用户同意） |
| 语言 | C++11，核心无平台头；错误不用异常 | 已确认决定：工程已有 `-fno-exceptions -fno-rtti`，伪代码中的 `THROW` 在实现里映射为 `Status` 错误码 + 输出参数 |
| JSON | 复用 `include/json.hpp`（nlohmann，header-only，parse 用不抛异常接口） | 已确认决定：与现有代码一致 |
| 数据契约 | 剧本为图 JSON；`content` 为不透明对象，核心只透传 | 已确认决定（见 §5） |
| 目录 | `source/core/`（M1–M6 + 加载器）、`source/presentation/`、`source/platform/`、`tests/`、`romfs/script/` | 已确认决定 |
| 测试 | PC host 编译的单测，覆盖确定性/纯函数/校验/优先级/熔断/回溯 | 已确认决定 |
| 环境限制 | 当前机器有 Switch 交叉编译器（`F:\devkitPro\opt\devkitpro\devkitA64\bin`），未发现 PC 侧 C++ 编译器 | 已确认决定（如实记录，禁止谎报"测试通过"） |
| host 环境搭建 | 实现期由 agent 尝试安装 host C++ 编译器并**实际运行**单测；装不上则如实标注"已编写未运行" | 已确认决定（用户裁定） |
| presentation 粒度 | 每句台词 = 一个 `presentation` 节点；新增 `NeedAdvance` 挂起态与 `SubmitAdvance` API | 已确认决定（用户裁定，见 §5.2/§9） |
| 符号表 | 剧本 JSON 增加 `declarations`，M3 拦截未声明键引用 | 已确认决定（用户裁定，见 §5.1） |
| 交付边界 | 本期只交核心六模块 + host 单测；Switch 接入/表现层改造/剧本迁移另立阶段 | 已确认决定（用户裁定） |
| 全锁软锁 | 可见选项全不可选且无 auto 出边 ⇒ 走 `TriggerFallback` + 诊断事件，禁止静默挂死 | 已确认决定（用户裁定，见 §9） |
| 全局数据生产者 | 核心经 `node_entered` 累积 `read_nodes`；CG 由表现层显式上报；M6 合并两者 | 已确认决定（用户裁定，见 §11） |

**诊断时间戳约定**：`DiagnosticBus` 可以使用时钟写事件的 `timestamp_ms`，但该值**不得**进入任何决策路径；`Guard Evaluator` 与状态机不得读时钟/随机源。

---

## 4. 总体实施顺序建议

按依赖从底向上推进，尽早建立可验证闭环：

| 阶段 | 模块 | 核心产出 | 验收标准 |
| --- | --- | --- | --- |
| **M1** | State & Effect Engine | 状态读写、原子变更、不可变/快照基础 | 相同输入变更结果确定，无隐式副作用 |
| **M2** | Guard Evaluator | 逻辑组合与原子条件纯函数求值 | 同一 `State` 下反复求值结果恒定且无副作用 |
| **M3** | Static Graph Validator | 建图/加载期静态检查器 | 断链、死循环、缺兜底、非法引用能提前拦截 |
| **M4** | Narrative State Machine | 主运行循环、静默连续步进、`presentation` 优先级、兜底 | 完整跑通对话、选项、条件分支、多结局与熔断 |
| **M5** | Diagnostic Bus | 结构化诊断事件流 | 节点进入、转移决策、条件失败、熔断均可被订阅观察 |
| **M6** | Save, Rewind & Global Manager | 槽位存档、全局鉴赏/已读、历史回溯 | 回溯不重复触发 `entryEffects`，跨线数据不丢 |

> M5 虽列在 M4 之后，但 M4 的伪代码已引用 `emit(session.diag, ...)`。实现顺序建议为
> **M1 → M2 → M5（最小可订阅总线）→ M3 → M4 → M6**；上表阶段编号不变，仅调整落地次序，
> 以保证 M4 开发时诊断接口已可用。此调整为实现期建议，不改变模块职责边界。

---

## 5. 核心数据结构约定（实现前必须锁定）

> 本节为「已确认决定」中的 builder 级细节，按大纲语义推导，供实现时对齐，不得随意漂移。

### 5.1 剧本图 JSON（数据契约）

```json
{
  "version": "3.1",
  "entry_node_id": "n_start",
  "global_fallback_target_id": "n_bad_end",
  "declarations": {
    "flags": ["flag_a"],
    "vars": { "affinity": 0 },
    "collections": ["cg", "items"]
  },
  "nodes": [
    {
      "id": "n_start",
      "kind": "presentation",
      "content": { "...": "不透明对象，核心不解析" },
      "entry_effects": [],
      "fallback_target_id": null,
      "ending_id": null
    }
  ],
  "edges": [
    {
      "id": "e_1", "source_id": "n_start", "target_id": "n_next",
      "mode": "choice", "priority": 0, "decl_index": 0,
      "label": "选项文本（表现层用，核心只校验非空）",
      "locked_hint": "锁定时提示",
      "guard": null, "visibility_guard": null, "effects": []
    }
  ],
  "endings": [
    { "id": "end_true", "priority": 0, "decl_index": 0, "guard": null }
  ]
}
```

- `kind` 枚举：`presentation` / `router` / `action` / `terminal`。
- `mode` 枚举：`choice` / `auto`。
- `decl_index` 取声明顺序（数组下标），用于同 `priority` 时的稳定排序。
- `declarations` 是符号表：`flags` 列出合法 flag 键，`vars` 给出合法变量键及默认值，`collections` 列出合法集合键。M3 据此拦截"引用未声明键"；`context` 命名空间由运行时写入，不在此声明。

### 5.1.1 剧本 JSON 编码约定（已冻结，剧本作者与加载器必须一致）

- **状态引用**：`{"ns":"flag|var|collection|context","key":"...","default_value":<标量>}`（兼容 `"namespace"` 写法）。
- **操作数**：常量 `{"is_ref":false,"value":<标量>}`；引用 `{"is_ref":true,"ref":{状态引用}}`（兼容常量键 `"constant"`；只给 `ref` 未写 `is_ref` 时按引用处理）。
- **比较运算符**：`"eq"|"ne"|"lt"|"le"|"gt"|"ge"`。
- **效果**：`{"op":"set_flag|set_var|add_var|add_item|remove_item|set_context","key":"...","value":<标量>}`。
- **条件树**：`{"id":"...","kind":"and|or|not|cmp|contains"}`，其中 `and/or` 用 `"children":[...]`，`not` 用 `"child":{...}`，`cmp` 用 `"left":{状态引用},"op":"eq","right":{操作数}`，`contains` 用 `"collection":{状态引用},"item":{操作数}`。
- **结局规则**：`{"ending_id":"...","priority":<int>,"guard":{条件树}}`（兼容 `"id"` 写法）。
- **节点 kind**：`presentation|router|action|terminal`；**边 mode**：`choice|auto`，两者必填且必须是枚举值。
- **content 透传**：核心不解析 `content`；以字符串保存（语义等价、键序保持），表现层自行解析。

### 5.2 C++ 侧数据结构（概念约定，字段名以实现为准）

```text
StateRef      = { namespace: "flag"|"var"|"collection"|"context", key: String, default_value: Value }
Effect        = { op: "set_flag"|"set_var"|"add_var"|"add_item"|"remove_item"|"set_context",
                  key: String, value: Value }
Guard         = { id: String, kind: "and"|"or"|"not"|"cmp"|"contains",
                  children: List<Guard 引用>（非拥有指针；C++11 禁止 vector 自嵌入，树由持有者保活且地址稳定）, child: Guard 引用,
                  left: StateRef, right: Operand, op: CompareOp,
                  collection: StateRef, item: Operand }
Operand       = 常量 Value 或 StateRef
Node          = { id, kind, content: OpaqueJson, entry_effects: List<Effect>,
                  fallback_target_id: String?, ending_id: String? }
Edge          = { id, source_id, target_id, mode, priority, decl_index,
                  label, locked_hint, guard: Guard?, visibility_guard: Guard?, effects: List<Effect> }
EndingRule    = { id/ending_id, priority, decl_index, guard }
Graph         = { nodes: Map<id, Node>, edges: List<Edge>, entry_node_id,
                  global_fallback_target_id: String?, ending_registry: List<EndingRule> }
State         = { flags: Map<String, Bool>, variables: Map<String, Value>,
                  collections: Map<String, Set<String>>,
                  context: Map<String, Value>, history: List<HistoryEntry>（可选） }

Session       = { graph, state, diag, silent_steps, max_silent_steps }
ChoiceView    = { edge_id, label, selectable: Bool, locked_hint }
StepResult    = NeedAdvance{ node_id, content（不透明透传）, choices: List<ChoiceView> }
              | NeedChoice{ node_id, content（不透明透传）, choices: List<ChoiceView> }
              | Ended{ node_id, ending_id, final_state }
Status        = Ok | InvalidStateRef | UnsupportedEffect | UnknownGuardKind
              | RewindTargetNotFound | InvalidGraph | InvalidSessionState | ...（错误码，不使用异常）

核心对外协议（仅三个入口）：
  StepUntilSuspendOrEnd(session) -> StepResult   // 从当前节点推进到挂起或结束
  SubmitAdvance(session)         -> StepResult   // 玩家读完台词，沿 auto 边推进（仅 NeedAdvance 时合法）
  SubmitPlayerChoice(session, edge_id) -> StepResult // 玩家选择（仅 NeedChoice 时合法）
```

### 5.3 不变量

1. `Apply` / `ApplyAll` 返回新 `State`，不得原地修改入参（COW/克隆）。
2. `EvaluateGuard` 对传入 `state` 只读，返回 `Bool`；诊断 emit 不改变返回值。
3. 出边排序恒为 `(-priority, decl_index)` 升序，保证确定性。
4. 进入节点时应用 `entry_effects`；**只有**这条路径可以应用它。
5. `presentation` 存在可选项时优先挂起等待玩家，不自动走 `auto`。
6. 台词粒度：一个 `presentation` 节点 = 一句台词；`content` 不透明透传，核心不解析。
7. `NeedAdvance` / `NeedChoice` 均为挂起态，挂起期间不得修改 `state`；只有 `SubmitAdvance` / `SubmitPlayerChoice` 能恢复推进。
8. 回溯快照记录在"边 effects 已应用、目标节点尚未进入"的时点；回溯只重进目标节点一次（应用一次 `entryEffects`），绝不重放更早节点。
9. 所有不可恢复的结构性失败必须以显式 `Status` 上报，**并且**产生一条诊断事件（`fallback_or_circuit_break`，携带失败原因）；走兜底链或直接终止均可，但禁止静默挂死。

---

## 6. 模块一：状态模型与原子变更器（State & Effect Engine）

### 职责与边界

* 维护 `Flags`、`Variables`、`Collections`、`Context`（及可选 `History`）。
* 提供纯查询 `Query(ref)` 与原子状态更新 `Apply(effect)`。
* 严禁解析任何表现层 `content` 结构。

### 关键伪代码

```text
FUNCTION Query(state, ref):
  SWITCH ref.namespace:
    CASE "flag":
      RETURN state.flags.get_or_default(ref.key, FALSE)
    CASE "var":
      RETURN state.variables.get_or_default(ref.key, ref.default_value)
    CASE "collection":
      RETURN state.collections.get_or_default(ref.key, EMPTY_SET)
    CASE "context":
      RETURN state.context.get(ref.key)
    DEFAULT:
      THROW InvalidStateRefError(ref)

FUNCTION Apply(state, effect):
  // 复制或写时复制（COW），保证原 state 不被原地破坏
  next_state = clone_shallow_or_cow(state)

  SWITCH effect.op:
    CASE "set_flag":
      next_state.flags[effect.key] = BOOLEAN(effect.value)
    CASE "set_var":
      next_state.variables[effect.key] = effect.value
    CASE "add_var":
      curr = next_state.variables.get_or_default(effect.key, 0)
      next_state.variables[effect.key] = curr + effect.value
    CASE "add_item":
      next_state.collections[effect.key].add(effect.value)
    CASE "remove_item":
      next_state.collections[effect.key].remove(effect.value)
    CASE "set_context":
      next_state.context[effect.key] = effect.value
    DEFAULT:
      THROW UnsupportedEffectError(effect.op)

  RETURN next_state

FUNCTION ApplyAll(state, effects):
  curr_state = state
  FOR EACH eff IN effects:
    curr_state = Apply(curr_state, eff)
  RETURN curr_state
```

---

## 7. 模块二：纯函数条件求值器（Guard Evaluator）

### 职责与边界

* 接收 `guard` 与只读 `state`，返回布尔值。
* 强制纯函数：不修改 `state`，不读取外部时钟/随机源，不产生副作用。
* 配合 `DiagnosticBus` 可选输出求值明细（不改变返回值）。

### 关键伪代码

```text
FUNCTION EvaluateGuard(guard, state, diag_emit = NULL):
  // guard 为空或缺省，视为无条件可用
  IF guard IS NULL:
    RETURN TRUE

  SWITCH guard.kind:
    CASE "and":
      FOR EACH child IN guard.children:
        IF NOT EvaluateGuard(child, state, diag_emit):
          emit_if(diag_emit, "guard_evaluated", {guard_id: guard.id, result: FALSE, reason: "and_short_circuit"})
          RETURN FALSE
      emit_if(diag_emit, "guard_evaluated", {guard_id: guard.id, result: TRUE})
      RETURN TRUE

    CASE "or":
      FOR EACH child IN guard.children:
        IF EvaluateGuard(child, state, diag_emit):
          emit_if(diag_emit, "guard_evaluated", {guard_id: guard.id, result: TRUE, reason: "or_short_circuit"})
          RETURN TRUE
      emit_if(diag_emit, "guard_evaluated", {guard_id: guard.id, result: FALSE})
      RETURN FALSE

    CASE "not":
      res = NOT EvaluateGuard(guard.child, state, diag_emit)
      emit_if(diag_emit, "guard_evaluated", {guard_id: guard.id, result: res})
      RETURN res

    CASE "cmp":
      lhs = Query(state, guard.left)
      rhs = resolve_operand(guard.right, state) // 常量或另一个 StateRef
      res = compare_values(lhs, guard.op, rhs)
      emit_if(diag_emit, "guard_evaluated", {guard_id: guard.id, lhs: lhs, op: guard.op, rhs: rhs, result: res})
      RETURN res

    CASE "contains":
      col = Query(state, guard.collection)
      item = resolve_operand(guard.item, state)
      res = (item IN col)
      emit_if(diag_emit, "guard_evaluated", {guard_id: guard.id, result: res})
      RETURN res

    DEFAULT:
      THROW UnknownGuardKindError(guard.kind)
```

---

## 8. 模块三：静态图合法性校验器（Static Graph Validator）

### 职责与边界

* 在剧本加载、导出或构建阶段运行，提前发现结构性缺陷。
* 产出 `ValidationReport`（区分 `ERROR` 阻断级与 `WARNING` 告警级）。

### 关键伪代码

```text
FUNCTION ValidateGraph(graph, schema):
  report = NewReport()

  // 1. 入口与引用完整性检查
  IF graph.entry_node_id NOT IN graph.nodes:
    report.add_error("MISSING_ENTRY_NODE", graph.entry_node_id)

  FOR EACH node IN graph.nodes.values():
    IF node.fallback_target_id IS NOT NULL AND node.fallback_target_id NOT IN graph.nodes:
      report.add_error("INVALID_FALLBACK_TARGET", node.id, node.fallback_target_id)
    validate_effects(node.entry_effects, schema, report)

  FOR EACH edge IN graph.edges:
    IF edge.source_id NOT IN graph.nodes:
      report.add_error("INVALID_EDGE_SOURCE", edge.id, edge.source_id)
    IF edge.target_id NOT IN graph.nodes:
      report.add_error("INVALID_EDGE_TARGET", edge.id, edge.target_id)
    IF edge.mode == "choice" AND is_empty(edge.label):
      report.add_error("CHOICE_MISSING_LABEL", edge.id)
    validate_guard_refs(edge.guard, schema, report)
    validate_guard_refs(edge.visibility_guard, schema, report)
    validate_effects(edge.effects, schema, report)

  // 2. 可达性与非终结节点出口检查
  reachable = bfs_reachable_nodes(graph, graph.entry_node_id)
  FOR EACH node IN graph.nodes.values():
    IF node.id NOT IN reachable:
      report.add_warning("UNREACHABLE_NODE", node.id)
    outgoing = get_outgoing_edges(graph, node.id)
    IF node.kind != "terminal" AND len(outgoing) == 0 AND node.fallback_target_id IS NULL:
      report.add_error("DEAD_END_NON_TERMINAL", node.id)

  // 3. 分流确定性与静默环路提示
  FOR EACH node IN graph.nodes.values():
    IF node.kind == "router":
      auto_edges = filter_edges(get_outgoing_edges(graph, node.id), mode == "auto")
      has_unconditional = ANY(e.guard IS NULL OR is_literal_true(e.guard) FOR e IN auto_edges)
      IF NOT has_unconditional AND node.fallback_target_id IS NULL:
        report.add_warning("ROUTER_WITHOUT_FALLBACK", node.id)

  RETURN report
```

---

## 9. 模块四：确定性状态机与运行循环（Narrative State Machine）

### 职责与边界

* 驱动图执行：处理 `entryEffects`、静默连续步进（`router` / `action`）、`presentation` 的 `choice` 优先规则、结局结算与无可用边兜底。
* 与表现层通过显式交互协议沟通（挂起等待选择，或返回推进结果）。

### 关键伪代码

```text
// 排序辅助函数：priority 降序，同 priority 按声明顺序/稳定键升序
FUNCTION SortDeterministic(items):
  RETURN sort(items, key = (-item.priority, item.decl_index))

FUNCTION TriggerFallback(session, node, reason):
  emit(session.diag, "fallback_or_circuit_break", {
    node_id: node.id,
    reason: reason,
    state_snapshot: clone(session.state)
  })

  IF node.fallback_target_id IS NOT NULL AND node.fallback_target_id IN session.graph.nodes:
    session.state.context["current_node_id"] = node.fallback_target_id
    RETURN StepUntilSuspendOrEnd(session)

  IF session.graph.global_fallback_target_id IS NOT NULL:
    // 图级兜底同样要求目标存在，否则兜底链断裂，直接以 system_dead_end 收尾
    IF session.graph.global_fallback_target_id NOT IN session.graph.nodes:
      RETURN FinishTerminal(session, ending_override_id = "system_dead_end")
    session.state.context["current_node_id"] = session.graph.global_fallback_target_id
    RETURN StepUntilSuspendOrEnd(session)

  RETURN FinishTerminal(session, ending_override_id = "system_dead_end")

FUNCTION StepUntilSuspendOrEnd(session):
  WHILE TRUE:
    curr_id = session.state.context["current_node_id"]
    node = session.graph.nodes[curr_id]

    // 1. 进入节点：应用 entryEffects 并记录上下文与诊断
    session.state = ApplyAll(session.state, node.entry_effects)
    emit(session.diag, "node_entered", {node_id: node.id, kind: node.kind})

    // 2. 终局节点
    IF node.kind == "terminal":
      RETURN FinishTerminal(session, ending_override_id = node.ending_id)

    // 3. 静默节点（router / action）：连续内部流转
    IF node.kind == "router" OR node.kind == "action":
      session.silent_steps = session.silent_steps + 1
      IF session.silent_steps > session.max_silent_steps:
        RETURN TriggerFallback(session, node, "MAX_SILENT_STEPS_EXCEEDED")

      auto_candidates = [
        e FOR e IN get_outgoing(session.graph, node.id)
        WHERE e.mode == "auto" AND EvaluateGuard(e.guard, session.state, session.diag)
      ]
      sorted_auto = SortDeterministic(auto_candidates)

      IF len(sorted_auto) == 0:
        RETURN TriggerFallback(session, node, "NO_AVAILABLE_AUTO_EDGE")

      chosen = sorted_auto[0]
      session.state = ApplyAll(session.state, chosen.effects)
      append_history(session, chosen, chosen.target_id)
      session.state.context["current_node_id"] = chosen.target_id
      emit(session.diag, "transition_taken", {edge_id: chosen.id, target_id: chosen.target_id})
      CONTINUE

    // 4. 展示节点（presentation）：choice 优先于 auto；一句台词必挂起等待推进
    IF node.kind == "presentation":
      session.silent_steps = 0
      RETURN EnterPresentation(session, node)

// 展示节点挂起决策（用户裁定：逐句台词 + 全锁走兜底）
FUNCTION EnterPresentation(session, node):
  outgoing = get_outgoing(session.graph, node.id)

  visible_choices = []
  FOR EACH e IN SortDeterministic([x FOR x IN outgoing WHERE x.mode == "choice"]):
    is_visible = (e.visibility_guard IS NULL) OR EvaluateGuard(e.visibility_guard, session.state, session.diag)
    IF is_visible:
      is_selectable = EvaluateGuard(e.guard, session.state, session.diag)
      visible_choices.append({edge: e, selectable: is_selectable, locked_hint: e.locked_hint})

  selectable_choices = [c FOR c IN visible_choices WHERE c.selectable]

  // 有可选项：严格交由玩家选择（即使同时存在可用 auto 边）
  IF len(selectable_choices) > 0:
    RETURN NeedChoice{ node_id: node.id, content: node.content, choices: visible_choices }

  // 无可用 choice：台词仍需展示，挂起等待玩家「推进」；auto 边留到 SubmitAdvance 消费
  auto_candidates = SortDeterministic([
    e FOR e IN outgoing
    WHERE e.mode == "auto" AND EvaluateGuard(e.guard, session.state, session.diag)
  ])
  IF len(auto_candidates) > 0:
    RETURN NeedAdvance{ node_id: node.id, content: node.content, choices: visible_choices }

  // 可见但全锁，且无 auto：软锁 → 兜底 + 诊断（禁止静默挂死）
  IF len(visible_choices) > 0:
    RETURN TriggerFallback(session, node, "ALL_CHOICES_LOCKED")

  RETURN TriggerFallback(session, node, "NO_AVAILABLE_EXIT_ON_PRESENTATION")

// 玩家读完台词后推进（仅在 NeedAdvance 挂起态合法）
FUNCTION SubmitAdvance(session):
  IF session.suspend_kind != "need_advance": RETURN InvalidSessionState
  node = session.graph.nodes[session.state.context["current_node_id"]]
  auto_candidates = SortDeterministic([
    e FOR e IN get_outgoing(session.graph, node.id)
    WHERE e.mode == "auto" AND EvaluateGuard(e.guard, session.state, session.diag)
  ])
  IF len(auto_candidates) == 0:
    RETURN TriggerFallback(session, node, "NO_AVAILABLE_AUTO_EDGE_ON_ADVANCE")

  chosen = auto_candidates[0]
  session.suspend_kind = NONE
  session.state = ApplyAll(session.state, chosen.effects)
  append_history(session, chosen, chosen.target_id)
  session.state.context["current_node_id"] = chosen.target_id
  emit(session.diag, "transition_taken", {edge_id: chosen.id, target_id: chosen.target_id})
  RETURN StepUntilSuspendOrEnd(session)

FUNCTION SubmitPlayerChoice(session, chosen_edge_id):
  IF session.suspend_kind != "need_choice": RETURN InvalidSessionState
  edge = find_edge(session.graph, chosen_edge_id)
  assert edge.source_id == session.state.context["current_node_id"]
  assert edge.mode == "choice"
  assert EvaluateGuard(edge.guard, session.state, session.diag) == TRUE

  session.suspend_kind = NONE
  session.state = ApplyAll(session.state, edge.effects)
  append_history(session, edge, edge.target_id)
  session.state.context["current_node_id"] = edge.target_id
  emit(session.diag, "transition_taken", {edge_id: edge.id, target_id: edge.target_id})
  RETURN StepUntilSuspendOrEnd(session)

FUNCTION FinishTerminal(session, ending_override_id):
  matched_ending = ending_override_id
  IF matched_ending IS NULL:
    rules = SortDeterministic(session.ending_registry.rules)
    FOR EACH rule IN rules:
      IF EvaluateGuard(rule.guard, session.state, session.diag):
        matched_ending = rule.ending_id
        BREAK

  RETURN EndedResult(
    node_id: session.state.context["current_node_id"],
    ending_id: matched_ending,
    final_state: session.state
  )
```

---

## 10. 模块五：诊断事件总线与调试通道（Diagnostic Bus）

### 职责与边界

* 收集运行时关键事件，供编辑器节点高亮、自动化测试断言、问题排查使用。
* 事件分发应轻量且不反向污染状态机核心决策。

### 关键伪代码

```text
STRUCT DiagnosticEvent:
  timestamp_ms: Number
  event_type: Enum {
    "node_entered",
    "guard_evaluated",
    "transition_taken",
    "fallback_or_circuit_break",
    "rewind_applied"
  }
  payload: Map

CLASS DiagnosticBus:
  subscribers: List<Function(DiagnosticEvent)>

  FUNCTION Subscribe(listener):
    subscribers.append(listener)

  FUNCTION Emit(event_type, payload):
    IF len(subscribers) == 0:
      RETURN
    ev = DiagnosticEvent(now_ms(), event_type, payload)
    FOR EACH fn IN subscribers:
      safe_call(fn, ev) // 单个监听者异常不应中断主流程
```

---

## 11. 模块六：存档、全局鉴赏与回溯管理器（Save, Rewind & Global Manager）

### 职责与边界

* **槽位存档（Slot Save）**：保存单条线进度（当前节点、槽位 `State`、历史快照/轨迹）。
* **全局状态（Global State）**：独立保存已解锁结局、已见 CG、已读节点标记、系统设置。
* **回溯（Rewind）**：通过恢复历史快照（或按轨迹重放）回到指定历史节点/步骤，**不重新执行旧节点的 `entryEffects`**。

### 关键伪代码

```text
// 快照时点固定为：边 effects 已应用、current_node_id 已指向目标，但目标节点尚未进入
FUNCTION RecordCheckpoint(rewind_store, step_index, state):
  rewind_store.snapshots[step_index] = deep_clone(state)

FUNCTION RewindToStep(session, rewind_store, target_step_index):
  IF target_step_index NOT IN rewind_store.snapshots:
    RETURN RewindTargetNotFoundError

  // 直接恢复目标历史时间点的完整 State；更早节点的 entryEffects 绝不重放
  session.state = deep_clone(rewind_store.snapshots[target_step_index])
  session.silent_steps = 0
  session.suspend_kind = NONE
  truncate_history_after(session, target_step_index)

  emit(session.diag, "rewind_applied", {
    target_step_index: target_step_index,
    restored_node_id: session.state.context["current_node_id"]
  })

  // 目标节点尚未进入：统一走 StepUntilSuspendOrEnd，恰好应用一次目标 entryEffects。
  // presentation 返回 NeedAdvance/NeedChoice；router/action 自动推进
  RETURN StepUntilSuspendOrEnd(session)

FUNCTION CommitEndingToGlobal(global_state, ending_id, seen_cgs_from_presentation, read_nodes_from_core):
  global_state.unlocked_endings.add(ending_id)
  global_state.seen_cgs.union_update(seen_cgs_from_presentation)      // 表现层显式上报
  global_state.read_nodes.union_update(read_nodes_from_core)          // 核心从 node_entered 累积
  persist_global_save(global_state)
```

> 决议补充（用户裁定）：
> - 快照时点固定为「边 effects 已应用、目标节点尚未进入」。`RewindToStep` 恢复后只重进目标节点一次，**绝不重放更早节点**的 `entryEffects`。
> - `read_nodes` 由核心在 `node_entered` 时累积；`seen_cgs` 由表现层通过显式上报 API 提供；核心不解析 `content`。

---

## 12. 开发防偏差检查清单（落地自检）

* **不越界**：`Narrative State Machine` 和 `Guard Evaluator` 代码里是否出现了任何立绘名、背景名、台词字段？若出现，立即移入表现层/内容层。
* **不重算**：回溯是否直接恢复快照、只重进目标节点一次？更早节点的 `entryEffects` 是否零次重放？
* **不模糊**：`presentation` 既有可用 `choice` 又有可用 `auto` 时，是否严格先交由玩家选择？台词节点是否都停到 `NeedAdvance` 而不是瞬间跑完？
* **可追踪**：无可用边、全锁选项、静默步数熔断时，是否都发出了带上下文的诊断事件并走了兜底？

## 13. 验收映射（供写实现计划与测试）

| 模块 | 关键断言 |
| --- | --- |
| M1 | 同一 `state + effect` 重复 `Apply` 结果相同；原 `state` 不变；非法 `op/ref` 返回错误码 |
| M2 | 同一 `state + guard` 反复求值结果相同；求值前后 `state` 逐字段相等；短路语义正确 |
| M3 | 断链/缺兜底/非法引用（未声明键）/choice 空 label/不可达节点/死端 均按 ERROR/WARNING 正确产出 |
| M4 | 确定排序；静默步数熔断；逐句台词挂起；presentation choice 优先；全锁选项走兜底+诊断；多结局按规则命中 |
| M5 | 五类事件可订阅；单个订阅者出错不影响主流程；诊断不改变决策 |
| M6 | 回溯恢复快照且更早节点 `entryEffects` 零重放；read_nodes 由核心累积、CG 由表现层上报；跨线全局数据不丢 |

---

## 14. 决议记录（建造者检查已闭环）

独立建造者审阅提出的 6 个问题已全部由用户裁定，均采纳推荐项并写回本文：

1. presentation 粒度 ⇒ 每句台词一节点，新增 `NeedAdvance` / `SubmitAdvance`（§3/§5.2/§9）。
2. 符号表 ⇒ 剧本 JSON 增加 `declarations`，M3 拦截未声明键（§3/§5.1）。
3. 交付边界 ⇒ 本期只交核心六模块 + host 单测（§3）。
4. host 环境 ⇒ 实现期由 agent 尝试安装并实际运行单测，失败如实标注（§3）。
5. 全锁软锁 ⇒ 走 `TriggerFallback` + 诊断事件，禁止静默挂死（§3/§9）。
6. 全局数据 ⇒ 核心累积 `read_nodes`，表现层上报 CG，M6 合并（§3/§11）。

建造者可自行决定、无需用户拍板项：`Value` 的 C++11 表示、容器选型与确定性遍历、`cmp` 跨类型比较返回值、`ending_id` 为 null 时处理、快照全量 vs 关键点+重放、单测框架选型。

**状态：文档冻结，可用于编写实现计划。**
