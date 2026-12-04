### Task 1: ReadingPace 平台无关纯逻辑

**Files:**
- Create: `source/presentation/reading_pace.h`（header-only）
- Modify: `tests/test_main.cpp`（追加 `#include "test_reading_pace.cpp"`）
- Test: `tests/test_reading_pace.cpp`

**Interfaces:**
- Consumes: 无（纯逻辑）。
- Produces:
  ```cpp
  namespace presentation {
  struct ReadingSettings {
      int text_speed;        // 0..3，默认 1
      bool auto_advance;     // 默认 false
      ReadingSettings();
      ReadingSettings(int speed, bool auto_);
  };
  class ReadingPace {
  public:
      explicit ReadingPace(const ReadingSettings &settings);
      void configure(const ReadingSettings &settings);
      int scaledDeltaMs(int delta_ms) const;   // 倍率 0.5/1.0/1.5/2.0，四舍五入到整数 ms
      void observeInput(bool had_input);        // true 时清零累计停留
      bool shouldAutoAdvance(int raw_delta_ms); // auto_advance 且累计 >= 阈值 → true 并清零
  };
  } // namespace presentation
  ```
  阈值：`speed 0/1/2/3 → 3000/1500/1000/750 ms`；`text_speed` 越界按 clamp 到 0..3 处理。

- [ ] **Step 1: 写失败测试**

在 `tests/test_reading_pace.cpp` 追加五个用例，均用 `TEST(name)` 宏：
- `reading_pace_speed_scales_delta`：`ReadingPace(ReadingSettings(0,false)).scaledDeltaMs(100)==50`；`(1,...)→100`；`(2,...)→150`；`(3,...)→200`。
- `reading_pace_speed_clamped`：`ReadingSettings(-5,false)` 与 `(9,false)` 构造后 `scaledDeltaMs(100)` 分别等于 `50` 与 `200`。
- `reading_pace_auto_advance_threshold`：`(1,true)` 依次断言 `shouldAutoAdvance(700)==false`（累计 700）、`shouldAutoAdvance(799)==false`（累计 1499）、`shouldAutoAdvance(1)==true`（累计 1500 命中并归零）、随后 `shouldAutoAdvance(1500)==true`（新一轮独立命中）。
- `reading_pace_input_resets_timer`：`(1,true)` 累计 `shouldAutoAdvance(1000)` 后 `observeInput(true)`，再 `shouldAutoAdvance(1000)` 返回 false，`shouldAutoAdvance(500)` 返回 true。
- `reading_pace_disabled_never_advances`：`(1,false)` 累计 `shouldAutoAdvance(10000)` 十次恒 false。

- [ ] **Step 2: 验证 RED**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 编译失败（头文件不存在、类型未定义）。

- [ ] **Step 3: 实现**

在 `source/presentation/reading_pace.h` 按 Interfaces 实现：内部保留 `settings_`（clamp 后的副本）与累计毫秒 `elapsed_`；`scaledDeltaMs` 用整数乘法加分母除法（`speed 0 → delta/2`、`1 → delta`、`2 → delta*3/2`、`3 → delta*2`）；阈值按 `3000/(1+speed)` 的等价整表（0→3000、1→1500、2→1000、3→750）；`shouldAutoAdvance` 累加**传入的原始 ms**，达到阈值返回 true 并把累计归零，`auto_advance==false` 恒 false 且不计累计。

- [ ] **Step 4: 验证 GREEN**

Run: 同 Step 2。
Expected: 五个新用例 PASS，178 个既有用例全绿（总 183）。

- [ ] **Step 5: Commit**

```bash
git add source/presentation/reading_pace.h tests/test_reading_pace.cpp tests/test_main.cpp
git commit -m "feat: add platform-independent reading pace logic"
```

---

