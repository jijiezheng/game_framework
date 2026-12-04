### Task 4: VnView 输入解耦与音频回调注入

**Files:**
- Modify: `source/vnview.h`、`source/vnview.cpp`
- Modify: `source/shellview.h`、`source/shellview.cpp`
- Test: `tests/test_vnview_contract.cpp`（由 `test_main.cpp` 追加 include；仅测平台无关回调注入的形状，不构造 SDL 对象）

**Interfaces:**
- Consumes: Task 2 `platform::InputMask`；Task 3 `SwitchBackend::rendererHandle()/loadFont()` 返回的 `void*` 句柄；既有 `presentation::Stage` 构造签名与 `presentation::ReadingPace`。
- Produces: 新 `VnView` 构造函数（签名见下）；`void VnView::update(platform::InputMask down, float dt)`；`ShellViewRenderer(void *ren, void *font)` 构造（内部 static_cast 到 SDL 类型）。

  ```cpp
  VnView(void *ren, void *font,
         ResolveAssetPathFn resolve_asset, void *resolve_context,
         presentation::PlaySeFn play_se, void *se_context,
         presentation::PlayBgmFn play_bgm, void *bgm_context,
         const presentation::ReadingSettings &reading_settings);
  ```
  `presentation::PlaySeFn` / `PlayBgmFn` 定义于 `source/presentation/cue.h` / `stage.h`（`PlayBgmFn` 含 asset_id/play/fade_ms/loop/context）。仍保留旧的 4 参构造（内部注入日志回调 + 默认 ReadingSettings）以免破坏既有用例。

- [ ] **Step 1: 写失败测试**

在 `tests/test_vnview_contract.cpp` 追加：
- `vnview_reading_pace_settings_default`：默认 `ReadingSettings()` 的 `text_speed==1 && !auto_advance`。
- `vnview_injected_callbacks_shape`：定义一个 `struct Shot { static void se(const std::string&,double,void*); static void bgm(const std::string&,bool,int,bool,void*); };`，断言两个函数指针可赋给 `presentation::PlaySeFn` / `PlayBgmFn` 且调用后记录到静态变量（验证签名兼容，不构造 VnView）。

- [ ] **Step 2: 验证 RED**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 编译失败（读取设置类型/回调签名引用未定义或形状不符）。

- [ ] **Step 3: 实现输入与回调解耦**

`vnview.h`：去掉 `<switch.h>` include；构造函数改为 Interfaces 所列 9 参签名并保留 4 参重载；`update` 改为 `void update(platform::InputMask down, float dt)`；新增成员 `presentation::ReadingPace mPace`。`vnview.cpp`：`update` 用 `down & platform::kInputConfirm/Cancel/Up/Down` 替换 `HidNpadButton_*`；每帧先 `mPace.observeInput(down != platform::kInputNone)`；`mStage.advanceTime(mPace.scaledDeltaMs(ms))`；仅在 `NeedAdvance` 且 `!finished()` 时用原始 `ms` 调 `mPace.shouldAutoAdvance(ms)`，命中则 `mStage.handle(StageInput::Advance)`；默认 4 参构造仍注入日志回调（保留 host 行为）。`configure` 用注入的 `ReadingSettings` 初始化 `mPace`。

`shellview.h/.cpp`：构造函数入参改 `void *ren, void *font` 并在初始化列表 `static_cast<SDL_Renderer*>` / `static_cast<TTF_Font*>`；`render` 逻辑不变，`font==nullptr` 时只清屏的既有保护不变。

- [ ] **Step 4: 验证 GREEN**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 两个新用例 PASS，187 既有用例全绿（总 189）。
Run: `grep -REn "switch.h|HidNpadButton|PadState" source/vnview.h source/vnview.cpp`
Expected: 无输出。

- [ ] **Step 5: Commit**

```bash
git add source/vnview.h source/vnview.cpp source/shellview.h source/shellview.cpp tests/test_vnview_contract.cpp tests/test_main.cpp
git commit -m "feat: decouple VnView input and inject audio callbacks"
```

---

