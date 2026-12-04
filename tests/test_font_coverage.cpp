// test_font_coverage.cpp —— 样例包字体必须覆盖 shell 文案的全部字符
//
// 背景：样例包原字体只有 95 个拉丁字形，菜单文案是中文，
// TTF_RenderUTF8_Blended 对缺失字形渲染为空白，真机表现为「菜单全空」。
// 本测试直接解析 TTF cmap format 4，避免引入额外依赖。

#include "gamepack/game_pack.h"
#include "manifest/manifest.h"
#include "platform/filesystem_provider.h"

#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace fontcoverage {

static unsigned be16(const unsigned char *p) {
    return (static_cast<unsigned>(p[0]) << 8) | static_cast<unsigned>(p[1]);
}

static unsigned be32(const unsigned char *p) {
    return (be16(p) << 16) | be16(p + 2);
}

// 在 TTF/OTF 中查找 platform 3 / encoding 1 的 format 4 cmap 子表。
// 找不到返回 nullptr。
static const unsigned char *FindBmpCmap(const std::vector<unsigned char> &data,
                                        size_t *out_seg_count) {
    if (data.size() < 12) return nullptr;
    const unsigned num_tables = be16(&data[4]);
    const unsigned char *cmap = nullptr;
    for (unsigned i = 0; i < num_tables; ++i) {
        const size_t rec = 12 + static_cast<size_t>(i) * 16;
        if (rec + 16 > data.size()) return nullptr;
        if (data[rec] == 'c' && data[rec + 1] == 'm' &&
            data[rec + 2] == 'a' && data[rec + 3] == 'p') {
            const size_t off = be32(&data[rec + 8]);
            if (off + 4 > data.size()) return nullptr;
            cmap = &data[off];
            break;
        }
    }
    if (cmap == nullptr) return nullptr;

    const unsigned num_sub = be16(cmap + 2);
    for (unsigned i = 0; i < num_sub; ++i) {
        const unsigned char *enc = cmap + 4 + static_cast<size_t>(i) * 8;
        const unsigned platform = be16(enc);
        const unsigned encoding = be16(enc + 2);
        const size_t sub_off = be32(enc + 4);
        if (platform != 3 || encoding != 1) continue;
        const unsigned char *sub = cmap + sub_off;
        if (be16(sub) != 4) return nullptr;
        *out_seg_count = be16(sub + 6) / 2;
        return sub;
    }
    return nullptr;
}

// 用 cmap format 4 查字形；返回 0 表示缺字形。
static unsigned GlyphFor(const unsigned char *sub, size_t seg_count,
                         unsigned cp) {
    const unsigned char *end_codes = sub + 14;
    const unsigned char *start_codes = end_codes + seg_count * 2 + 2;
    const unsigned char *id_deltas = start_codes + seg_count * 2;
    const unsigned char *range_offsets = id_deltas + seg_count * 2;

    for (size_t i = 0; i < seg_count; ++i) {
        const unsigned end = be16(end_codes + i * 2);
        if (cp > end) continue;
        const unsigned start = be16(start_codes + i * 2);
        if (cp < start) return 0;
        const unsigned range_off = be16(range_offsets + i * 2);
        if (range_off == 0) {
            return (cp + be16(id_deltas + i * 2)) & 0xFFFFu;
        }
        const unsigned char *glyph = range_offsets + i * 2 + range_off +
                                     (cp - start) * 2;
        const unsigned gid = be16(glyph);
        if (gid == 0) return 0;
        return (gid + be16(id_deltas + i * 2)) & 0xFFFFu;
    }
    return 0;
}

static bool ReadFile(const char *path, std::vector<unsigned char> &out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::vector<unsigned char> buf((std::istreambuf_iterator<char>(f)),
                                   std::istreambuf_iterator<char>());
    out.swap(buf);
    return !out.empty();
}

} // namespace fontcoverage

TEST(sample_font_covers_shell_text) {
    // 字体路径取自样例包 manifest，不锁定具体文件名：
    // 文件是否存在、中文 cmap 是否覆盖由下方检查保证。
    GamePack pack;
    std::string err;
    FilesystemResourceProvider provider;
    CHECK(LoadGamePack("examples/sample_gamepack", provider, pack, err));
    CHECK(!pack.manifest.font.empty());
    if (pack.manifest.font.empty()) return;
    const std::string font_path = std::string("examples/sample_gamepack/") +
                                  pack.manifest.font;

    std::vector<unsigned char> data;
    CHECK(fontcoverage::ReadFile(font_path.c_str(), data));
    if (data.empty()) return;

    size_t seg_count = 0;
    const unsigned char *sub = fontcoverage::FindBmpCmap(data, &seg_count);
    CHECK(sub != nullptr);
    if (sub == nullptr) return;

    // shell.h 标题六项、存档菜单、设置提示与通用提示所用的全部非 ASCII 字符。
    const std::string required =
        "新游戏读取鉴赏设置制作人员退出保存返回已保存空数值切换自动推进"
        "确认取消槽位标题：　";
    for (size_t i = 0; i < required.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(required[i]);
        unsigned cp = c;
        size_t used = 1;
        if ((c & 0xE0) == 0xC0 && i + 1 < required.size()) {
            cp = ((c & 0x1F) << 6) |
                 (static_cast<unsigned char>(required[i + 1]) & 0x3F);
            used = 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < required.size()) {
            cp = ((c & 0x0F) << 12) |
                 ((static_cast<unsigned char>(required[i + 1]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(required[i + 2]) & 0x3F);
            used = 3;
        }
        const unsigned gid = fontcoverage::GlyphFor(sub, seg_count, cp);
        CHECK(gid != 0);
        i += used - 1;
    }
}
