# Task 2 报告：样例剧本与完整流程冒烟测试

## 基本信息

- 工作目录：`F:/ai/game_dev`
- 分支：`sample-gamepack`
- BASE：`fe13d0e`
- 提交：`3354908 feat: add sample story graph and end-to-end smoke tests`
- 测试命令：host `cmake --build tests/build -j 4 && core_tests.exe`（每 shell 显式导出 `INCLUDE` / `LIB` / `MSYS_NO_PATHCONV=1`，见下方命令块）

## 变更文件清单

| 文件 | 动作 | 说明 |
| --- | --- | --- |
| `examples/sample_gamepack/script/story.graph.json` | 新建（131 行） | v3.1 样例图：5 节点、6 边、六模块 content、declarations、guard/effects |
| `tests/test_sample_pack.cpp` | 修改（+140/-1） | 追加 3 个真实 `CHECK` 用例及 3 个文件内辅助函数；补 core/presentation include |

未修改其它文件；未派发任何子代理。

## TDD 过程

### Step 1/2：先写失败测试，确认 RED

先在 `tests/test_sample_pack.cpp` 追加三个用例（全部为真实 `CHECK` 语句，无注释式断言），此时 `script/story.graph.json` 尚不存在。

执行命令：

```bash
cd /f/ai/game_dev && export MSYS_NO_PATHCONV=1 && export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um' && export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64' && cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

原始输出片段：

```text
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
[2/2] Linking CXX executable core_tests.exe
...
[PASS] sample_pack_assets_resolve_and_exist
  [ASSERT] F:\ai\game_dev\tests\test_sample_pack.cpp:99: loaded
[FAIL] sample_pack_flow_covers_choice_guard_and_ending (1 处断言失败)
  [ASSERT] F:\ai\game_dev\tests\test_sample_pack.cpp:85: loaded
[FAIL] sample_pack_graph_validates_clean (1 处断言失败)
  [ASSERT] F:\ai\game_dev\tests\test_sample_pack.cpp:161: loaded
[FAIL] sample_pack_hidden_choice_not_presented (1 处断言失败)
[PASS] sample_pack_manifest_loads
...
128 个测试，3 个失败，3 处断言失败
```

RED 判定：三个新用例均 `[FAIL]`，且每个只失败在 `loaded`（缺剧本文件）；原有 125 个用例全部 `[PASS]`。用例内 `if (!loaded) return;` 避免了加载失败后的级联误报。

### Step 3：实现样例图

按 brief 逐字段创建 `examples/sample_gamepack/script/story.graph.json`：

- 顶层：`version="3.1"`、`entry_node_id="SMP_01"`、`global_fallback_target_id="SMP_END"`、`declarations={flags:["took_path"], vars:{affinity:0}, collections:["items"]}`。
- 节点：`SMP_01`(presentation，六模块 content，fallback `SMP_END`)、`SMP_CHOICE`(presentation，`dialogue.text="SAMPLE choose"`，fallback `SMP_END`)、`SMP_ROUTER`(router，无 content，fallback `SMP_END`)、`SMP_02`(presentation，`dialogue.text="SAMPLE final line"`，fallback `SMP_END`)、`SMP_END`(terminal，`ending_id="END_SAMPLE"`，无 fallback)。
- `SMP_01.content` 全部使用 v3.1 字段：`dialogue.speaker/text`、`scene.background.assetId + transition`、`audio.bgm.assetId/policy/fadeMs/loop`、`audio.seList[0].assetId/onSkipPolicy/trigger{mode:"at_char",charIndex:3}`、`media.titleCard`、`interaction.choiceStyle="list"`、`systemFlags.saveEnabled=true`；未写任何旧式字段。
- 边：`e_sample_1`(auto)、`e_sample_take`(choice，priority 2，`locked_hint="OPEN"`，guard `flag took_path eq false`，effects `set_flag took_path=true` + `add_item items="sample_item"`)、`e_sample_lock`(choice，priority 1，`locked_hint="LOCKED"`，guard `var affinity ge 5`)、`e_sample_hidden`(choice，`visibility_guard` `flag took_path eq true`)、`e_sample_route`(auto，guard `flag took_path eq true`)、`e_sample_2`(auto)。比较符仅用 `eq`/`ge`；guard 均带 `default_value` JSON 标量。

告警规避：所有非终态节点均写 `fallback_target_id="SMP_END"`；`SMP_ROUTER` 只有一条带 guard 的 auto（非字面真）；各源节点恒真 auto 均不超过一条；两条有非字面真 guard 的 choice 均带 `locked_hint`；选项文案互不重复；无边指回入口。

### Step 4：确认 GREEN

同一命令再次执行（剧本是数据文件，无需重编译；测试二进制已在 RED 阶段包含新用例，故 Ninja 报 `no work to do`）：

```text
ninja: no work to do.
...
[PASS] sample_pack_flow_covers_choice_guard_and_ending
[PASS] sample_pack_graph_validates_clean
[PASS] sample_pack_hidden_choice_not_presented
[PASS] sample_pack_manifest_loads
...
128 个测试，0 个失败，0 处断言失败
```

GREEN 判定：三个新用例 `[PASS]`，总数 128/0/0。`sample_pack_graph_validates_clean` 同时断言 `!HasError()` 与 `issues.empty()`，后者成立说明无 `LOCKED_WITHOUT_HINT`、`ROUTER_WITHOUT_FALLBACK`、`MULTIPLE_UNCONDITIONAL_AUTO` 等任何告警。

### Step 5：提交

```bash
git add examples/sample_gamepack/script/story.graph.json tests/test_sample_pack.cpp
git commit -m "feat: add sample story graph and end-to-end smoke tests"
```

结果：`[sample-gamepack 3354908] feat: add sample story graph and end-to-end smoke tests`，2 files changed, 270 insertions(+), 1 deletion(-)。

## 自审发现（读自己的 diff）

1. **完整性**：brief 要求的 5 个固定节点、6 个固定边、固定字段值与断言项全部落地；三个用例均为真实 `CHECK`，第三个 `sample_pack_hidden_choice_not_presented` 已完整实现（既断言 `choices.size()==2`，又显式断言 `e_sample_hidden` 不在列表中）。
2. **测试有效性**：断言取自图的具体值与机器行为，不是空断言。RED 阶段三例仅因缺文件而失败、GREEN 阶段全通过，证明用例确实覆盖新增产物；流程用例逐段验证 NeedAdvance→NeedChoice→拒绝锁选项→保持 NeedChoice→effect 落地→router 分流→Ended 的完整链路。
3. **质量**：辅助函数置于匿名命名空间，与 `test_presentation.cpp` 无命名冲突；加载失败即 `return`，避免空图导致崩溃或级联误报；未在测试里硬编码 `content_raw` 文本，改用 `parseContent` 验证语义，与表现层契约一致。
4. **不过度构建**：只新增一个剧本文件、只改一个测试文件；未引入新依赖、未改 CMake、未改产品代码、未新增文档。
5. **校验告警**：`issues.empty()` 通过，确认零错误且零告警。

## 问题 / 注意事项（均非阻塞）

- `audio.seList[0].onSkipPolicy="play_all"` 已写入样例图，但 brief 列出的断言项未包含 `skip_policy`，测试未断言该字段；若后续希望六模块字段逐项锁定，可补 `SkipPolicy::PlayAll` 断言（本任务按 brief 未额外添加）。
- Git 提交时提示 LF 将在下次 checkout 转为 CRLF（仓库配置所致），仅行尾差异，不影响内容或测试结果。
- GREEN 运行的 `ninja: no work to do` 是预期现象：RED 阶段已编译含新用例的二进制，GREEN 阶段只新增 JSON 数据文件。
- 未派发任何子代理；自审由本人完成。

---

## 修复轮次 1：补齐 `content_raw` 原始串断言

### 修复内容

审查发现一处 spec 缺口：Review Focus 明确要求「断言原始串含 `seList` / `dialogue`」，原用例只对 `parseContent(step.content_raw)` 的解析结果断言，未对原始子串断言。按控制器裁定，仅补两行，不改产品行为，不做其它改动。

在 `tests/test_sample_pack.cpp` 的 `sample_pack_flow_covers_choice_guard_and_ending` 中，`CHECK(view.valid)` 之后新增：

```cpp
    // content 原样透传：原始串中必须保留 v3.1 字段名
    CHECK(step.content_raw.find("seList") != std::string::npos);
    CHECK(step.content_raw.find("dialogue") != std::string::npos);
```

使用 `!= std::string::npos` 而非 `!= 0`，确保字段出现在任意位置都能通过。本次仅改动该测试文件，未触碰 `story.graph.json` 或产品代码。

### 覆盖测试与命令

重新运行全量 host 套件（覆盖被修改的 `sample_pack_flow_covers_choice_guard_and_ending`）：

```bash
cd /f/ai/game_dev && export MSYS_NO_PATHCONV=1 && export INCLUDE='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/include;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/ucrt;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/shared;C:/Program Files (x86)/Windows Kits/10/Include/10.0.26100.0/um' && export LIB='H:/Program Files (x86)/VStudio/2022/VC/Tools/MSVC/14.44.35207/lib/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/ucrt/x64;C:/Program Files (x86)/Windows Kits/10/Lib/10.0.26100.0/um/x64' && cmake --build "F:/ai/game_dev/tests/build" -j 4 && "F:/ai/game_dev/tests/build/core_tests.exe"
```

原始输出片段：

```text
[1/2] Building CXX object CMakeFiles\core_tests.dir\test_main.cpp.obj
[2/2] Linking CXX executable core_tests.exe
...
[PASS] sample_pack_flow_covers_choice_guard_and_ending
[PASS] sample_pack_graph_validates_clean
[PASS] sample_pack_hidden_choice_not_presented
[PASS] sample_pack_manifest_loads
...
128 个测试，0 个失败，0 处断言失败
```

结果：128/0/0，被修改用例 PASS。新增两行直接锁定 `content_raw` 透传保留 v3.1 字段名，不再仅依赖 `parseContent` 解析成功来间接覆盖。

### 提交

修复单独提交：`7c31ab2 test: assert raw content keys in sample pack smoke test`；仅包含 `tests/test_sample_pack.cpp` 的两行断言与一行注释。
