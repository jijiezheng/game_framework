# 立绘分层定位与缩放（Character Layout）设计稿

> 2026-12-06。需求源：`H:/code/rea/smjre/docs/PROLOGUE_PORT_REPORT.md` §6.1 第 1 条。
> 用户已裁决三项分叉：**归一化 0..1 坐标** / **字符串枚举 anchor** /
> **character 内嵌 layers 数组**。本轮只改框架，不改包侧生成器。

## 1. 背景与根因

- `source/presentation/content.h:34-40` 的 `CharacterSpec` 仅有
  `slot / actor_id / appearance_id / motion / dimmed`，无任何定位、缩放、
  锚点或层序字段。
- `source/vnview.cpp:505-542` 的 `renderCharacters()` 对每张立绘固定等比缩放到
  720 高、水平居中、底部对齐，`std::map<slot>` 去重后每张纹理一次绘制。
- 一手证据（`res_map.py`、`PROLOGUE_PORT_REPORT.md` §4）：原作一帧立绘 =
  400×768 body 层 + 140×133 face 层，face 按 `_SPRSET` 的 `(x,y)`（例 `(127,115)`）
  叠在 body 上，各角色另有自己的屏幕位置；序章 262 条 `sprite` 指令、79 个图层文件。
- 包侧当前用纯标准库 PNG 预合成为单张 RGBA，`有脸`已还原，但**层间偏移与角色位置
  无法等价表达**。预合成是迁移器职责，框架应提供可表达该结构的契约。

## 2. 目标 / 非目标

**目标**
1. 扩展 `CharacterSpec`：`x/y`（归一化 0..1）、`scale`、`anchor`（字符串枚举）、
   `z`（层序），并内嵌 `layers[]`。
2. `renderCharacters()` 按字段计算每层目标矩形并绘制，不再写死居中 720 高。
3. 几何计算下沉到平台无关纯逻辑，host 可单测；SDL 层只消费矩形。
4. 严格向后兼容：未声明新字段的既有包渲染结果不变。

**非目标**
- 不改包侧 `build_prologue_gamepack.py` / `build_boot_gamepack.py`（用户后续自行改）。
- 不做 motion 动画、不做立绘过渡淡入淡出、不改 CG / 背景 / 字卡逻辑。
- 不改核心层（`source/core/`）、不改 `format_version`、不动存档结构。
- 不做纹理旋转、裁剪矩形、逐层 alpha 动画等未取证能力。

## 3. 契约语义

### 3.1 数据结构（`content.h`）

```cpp
enum class Anchor {
    TopLeft, Top, TopRight,
    Left, Center, Right,
    BottomLeft, Bottom, BottomRight,
};

struct CharacterLayerSpec {
    std::string asset_id;                 // 纹理 assetId；空则跳过该层
    bool transform_present = false;       // 四字段是否整组声明（all-or-nothing）
    double x = 0.0;                       // 归一化 0..1（屏幕宽比例）
    double y = 0.0;                       // 归一化 0..1（屏幕高比例）
    double scale = 1.0;                   // 相对纹理原始像素的倍数
    Anchor anchor = Anchor::Center;
};

struct CharacterSpec {
    std::string slot;                     // 快照去重键（既有语义不变）
    std::string actor_id;                 // 既有
    std::string appearance_id;            // 既有
    std::string motion;                   // 既有，仍不消费
    bool dimmed = false;                  // 既有
    bool transform_present = false;       // 角色级 x/y/scale/anchor 是否声明
    double x = 0.5;
    double y = 1.0;
    double scale = 1.0;
    Anchor anchor = Anchor::Bottom;
    int z = 0;                            // 跨角色绘制顺序，小者先画，可为负
    std::vector<CharacterLayerSpec> layers;
};
```

**设计取舍说明**：用户要求"角色 x/y/scale/anchor/z"，故变换主字段放在角色级；
同时按选定分叉内嵌 `layers[]`。body 层通常不声明变换、直接继承角色级位置；
face 层声明整组变换覆盖，表达 `_SPRSET` 偏移。层内绘制顺序 = 数组顺序（后者在上），
跨角色顺序 = `(z, slot)` 字典序。层级变换采用 **all-or-nothing**：
`transform_present=false` 时四字段全部继承角色级，避免部分覆盖带来的歧义。

### 3.2 JSON 形状

```json
{
  "scene": {
    "characters": [
      {
        "slot": "1",
        "actorId": "ゆかり・通常１（昼）・私服・にっこり",
        "appearanceId": "CH01_01_01_003_01__CH01_01_01_102_01",
        "x": 0.30, "y": 1.0, "scale": 1.0, "anchor": "bottom", "z": 5,
        "layers": [
          { "assetId": "CH01_01_01_003_01" },
          { "assetId": "CH01_01_01_102_01",
            "x": 0.42, "y": 0.72, "scale": 1.0, "anchor": "topleft" }
        ]
      }
    ]
  }
}
```

- `anchor` 合法字面（严格小写）：`topleft/top/topright/left/center/right/
  bottomleft/bottom/bottomright`；其它一律视为未声明。
- `x/y`：数值且有限才生效，钳到 `[0,1]`；非有限/非数值 → 未声明（回退默认）。
- `scale`：数值且有限且 `>0` 才生效，钳到 `[0.01,100]`；否则未声明（回退 1.0）。
- `z`：整数，先按 64 位读取再窄化到 `int`；非法 → 0。
- `layers`：非数组 → 空；元素非对象 → 跳过；`assetId` 空 → 该层跳过绘制。

### 3.3 回退路径（向后兼容，硬约束）

| 条件 | 行为 |
|---|---|
| `layers` 空且 `transform_present=false` | **旧路径**：单纹理、`appearanceId` 优先于 `actorId`、等比缩放到 720 高、水平居中、底部对齐 |
| `layers` 空且 `transform_present=true` | 合成一个虚拟层：`asset_id = appearanceId ? appearanceId : actorId`，变换取角色级 |
| `layers` 非空 | 逐层绘制；每层变换取 `transform_present ? 层级 : 角色级` |

该表保证现有 boot / prologue 包（无任何新字段）画面逐像素不变。

### 3.4 几何公式（纯逻辑）

- `dst_w = round(tex_w * scale)`，`dst_h = round(tex_h * scale)`，全程 `long long`，
  钳到 `[0, INT_MAX]`；`tex_w<=0 || tex_h<=0` → 该层不绘制。
- anchor 分数：`topleft=(0,0)`、`top=(0.5,0)`、`topright=(1,0)`、
  `left=(0,0.5)`、`center=(0.5,0.5)`、`right=(1,0.5)`、
  `bottomleft=(0,1)`、`bottom=(0.5,1)`、`bottomright=(1,1)`。
- 锚点屏幕坐标 `(x*screen_w, y*screen_h)`；
  `dst.x = round(x*screen_w - ax*dst_w)`，`dst.y = round(y*screen_h - ay*dst_h)`，
  各自钳到 `int` 范围。**允许负坐标**（原作角色可高于/宽于屏幕）。

## 4. 各层改动

### 4.1 `source/presentation/content.h`
- 新增 `Anchor` 枚举、`parseAnchor(text)`（严格小写、未知返回 false）、
  `CharacterLayerSpec`、`CharacterSpec` 的 7 个新字段。
- `detail` 增安全读数 helper：`normalized()`（有限性 + `[0,1]` 钳位）、
  `positiveScale()`（有限 + `>0` + `[0.01,100]` 钳位），沿用 `parseIntComponent`
  的先 64 位后窄化模式，禁止 `static_cast<int>(double)` 直转。
- `detail::parseScene()` 的 characters 循环填充新字段；`transform_present` 仅在
  **至少一项**声明有效时置 true。

### 4.2 `source/presentation/character_layout.h`（新增，header-only 纯逻辑）
- 依赖 `<cmath> <limits> <vector>` 与 `content.h`；**零 SDL / libnx / switch.h**。
- `struct Rect { int x, y, w, h; }`。
- `Rect layerRect(int tex_w, int tex_h, double x, double y, double scale,
  Anchor anchor, int screen_w, int screen_h)`：按 §3.4 计算，非法输入返回
  全 0 矩形（调用方跳过）。
- `bool characterLess(const CharacterSpec &a, const CharacterSpec &b)`：
  先比 `z`，再比 `slot`，保证确定性（同 slot 不会同时存在于快照）。
- `std::vector<CharacterLayerSpec>` 不在此复制；VnView 直接遍历快照层数组。

### 4.3 `source/presentation/stage.h`
- 无需改代码：`StagePresentation` 直接存 `CharacterSpec`，按 `slot` 覆盖/追加的
  既有逻辑自动携带新字段与 layers。补测试锁定"layers 随 slot 覆盖完整替换"。

### 4.4 `source/vnview.cpp`（唯一平台相关改动）
- `renderCharacters()` 改为：按 `characterLess` 排序 → 逐角色逐层 →
  解析 `asset_id`（层优先；旧路径用 appearanceId/actorId）→ `textureForAsset`
  → `SDL_QueryTexture` → `layerRect` → `SDL_RenderCopyEx`。
- `dimmed` 沿用 `SDL_SetTextureAlphaMod(tex,128)` 并在绘制后恢复 255。
- 保留纹理缓存 / 负缓存与静默跳过日志约定；不新增成员状态。
- 源码形状单测锁定"按 z 排序""调用 layerRect""层级 assetId 优先"。

### 4.5 测试（host，`tests/` 直接由 `test_main.cpp` include）
- 新增 `tests/test_character_layout.cpp`：anchor 解析 9 值 + 非法/大写回退、
  `layerRect` 各锚点精确坐标、scale 钳位、超长数字、负坐标、`characterLess`。
- 新增 `tests/test_character_content.cpp`：`parseContent` 对新字段的解析、缺省
  回退、非法值保护、layers 顺序、Stage 快照 slot 覆盖携带 layers。
- VnView 接线形状断言并入 `test_vnview_contract.cpp`。
- 不改 `tests/CMakeLists.txt`（项目约定）。

## 5. 边界与风险

- **确定性**：跨角色 `(z,slot)`、层内数组顺序，均为稳定序；不依赖 map 插入顺序。
- **数值安全**：所有 `double → int` 先判有限与范围；`long long` 中间量防乘积溢出；
  与 `fadeMs` / `autoDelayMs` 的既有修复同构。
- **负坐标**：SDL_Rect 允许负值裁剪，原作角色超出屏幕属预期，不做夹紧。
- **快照恢复**：`CharacterSpec` 是持续字段，读档后由快照直接还原，无过渡重放问题。
- **包侧职责**：预合成可停用或保留；新字段缺省时旧包行为不变，可分包灰度迁移。
- **未取证项**：`motion` 仍不消费；`layer_show`/`offset` 指令未映射，不在本轮范围。

## 6. 验证计划

1. host 全量测试通过（当前基线 382/382，本轮预计新增约 30 条）。
2. Switch clean build（唯一入口：`"F:/devkitPro/usr/bin/bash.exe" -lc
   "cd /f/ai/game_dev && make"`）EXIT=0。
3. 真机验收清单新增一项：启用新字段的包中，body/face 层位置、缩放与层序与原作
   截图对照；旧包回归确认居中底对齐不变。
4. 文档同步：`docs/galgame-authoring-guide.md`、`docs/framework-game-contract.md`、
   `docs/switch-verification-checklist.md`。
