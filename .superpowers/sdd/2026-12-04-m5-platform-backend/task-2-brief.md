### Task 2: PlatformBackend 接口与 semantic input

**Files:**
- Create: `source/platform/platform_backend.h`（header-only 接口）

**Interfaces:**
- Consumes: 无。
- Produces: 以下签名，Task 3–6 必须逐字使用：
  ```cpp
  namespace platform {
  enum InputBit {
      kInputNone=0, kInputConfirm=1<<0, kInputCancel=1<<1, kInputUp=1<<2,
      kInputDown=1<<3, kInputLeft=1<<4, kInputRight=1<<5, kInputPlus=1<<6
  };
  typedef unsigned InputMask;
  class AudioSink {
  public:
      virtual ~AudioSink() {}
      virtual void playBgm(const std::string &path, bool play, int fade_ms, bool loop) = 0;
      virtual void playSe(const std::string &path, double volume) = 0;
      virtual void setVolumes(int bgm_0_100, int se_0_100) = 0;
      virtual const std::string &activeBgmPath() const = 0;
  };
  class PlatformBackend {
  public:
      virtual ~PlatformBackend() {}
      virtual bool init() = 0;
      virtual void shutdown() = 0;
      virtual bool running() = 0;
      virtual InputMask pollInput() = 0;
      virtual unsigned nowMs() = 0;
      virtual void present() = 0;
      virtual void *rendererHandle() = 0;
      virtual void *loadFont(const std::string &path, int pt_size) = 0;
      virtual AudioSink *audio() = 0;
      virtual bool readFile(const std::string &path, std::string &out) = 0;
      virtual const std::string &saveFilePath() = 0;
      virtual const std::string &logPath() = 0;
      virtual void log(const char *message) = 0;
  };
  } // namespace platform
  ```
  接口头只含 `<string>`，不 include SDL / libnx / `<switch.h>`；所有平台对象以 `void*` 句柄暴露。

- [ ] **Step 1: 建立接口头（无新行为测试）**

创建 `source/platform/platform_backend.h`，逐字实现 Interfaces 中的枚举与两个抽象类；`AudioSink::activeBgmPath` 为 const 成员函数。

- [ ] **Step 2: 编译验证**

Run: `cmake --build tests/build -j 4 && ./tests/build/core_tests.exe`
Expected: 183/183 全绿（本任务纯新增头文件，不改既有行为）。
Run: `grep -REn "SDL2/|switch.h" source/platform/platform_backend.h`
Expected: 无输出。

- [ ] **Step 3: Commit**

```bash
git add source/platform/platform_backend.h
git commit -m "feat: define platform backend interface"
```

---

