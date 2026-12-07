// test_main.cpp —— 测试入口：按名称排序后依次执行用例
#include "test_harness.h"
// 表现层单测按仓库约定并入本翻译单元，不新增 CMake 源文件
#include "test_presentation.cpp"
// Stage 单测同样并入本翻译单元，不新增 CMake 源文件
#include "test_stage.cpp"
// 打字机纯逻辑单测同样并入本翻译单元；必须在 test_stage.cpp 之后以复用其 helper
#include "test_typewriter.cpp"
// 语音回调契约单测必须在 test_stage.cpp 之后以复用其 helper
#include "test_voice_contract.cpp"
// 存档读取 + 恢复静默端到端单测同样复用上述 helper，必须在其后并入
#include "test_restore_roundtrip.cpp"
// 行切分与行↔页映射纯逻辑单测同样并入本翻译单元，不新增 CMake 源文件
#include "test_block_lines.cpp"
// Stage 行游标接入单测同样并入本翻译单元，复用 test_stage.cpp 的 helper
#include "test_line_cursor.cpp"
// 句级事件 / 分段静默 / 恢复定位单测复用上述 helper，必须在其后并入
#include "test_line_cursor_restore.cpp"
// 光标音单测复用上述 helper；T1 一次性接在既定接线点，后续任务只读复用其 helper
#include "test_cursor_se.cpp"
// timed 核心节点单测与屏幕闪光单测由 T1 一次性接线，后续任务只读复用
#include "test_timed_node.cpp"
#include "test_screen_flash.cpp"
// 背景过渡纯逻辑单测同样并入本翻译单元，不新增 CMake 源文件
#include "test_background_fade.cpp"
// 立绘分层定位纯逻辑与解析单测同样并入本翻译单元，不新增 CMake 源文件；
// content 单测复用 test_stage.cpp 的 helper，必须在其后并入
#include "test_character_layout.cpp"
#include "test_character_content.cpp"
// 样例包字体覆盖度单测同样并入本翻译单元，不新增 CMake 源文件
#include "test_font_coverage.cpp"
// 平台无关选项渲染纯函数单测同样并入本翻译单元，不新增 CMake 源文件
#include "test_choice_render.cpp"
// 平台数据占位符替换与解析单测同样并入本翻译单元
#include "test_platform_bindings.cpp"
// 样例包单测同样并入本翻译单元，不新增 CMake 源文件
#include "test_sample_pack.cpp"
// 平台层文件 SaveBackend 单测同样并入本翻译单元
#include "test_file_save_backend.cpp"
// 平台无关 Shell 状态机单测同样并入本翻译单元
#include "test_shell.cpp"
// 平台无关阅读节奏单测同样并入本翻译单元
#include "test_reading_pace.cpp"
// Switch 后端可 host 测试的纯逻辑单测同样并入本翻译单元
#include "test_switch_backend_contract.cpp"
// Web 键码到 InputMask 的纯函数单测同样并入本翻译单元
#include "test_web_input_map.cpp"
// Web 虚拟路径与存档键纯函数单测同样并入本翻译单元
#include "test_web_path.cpp"
// Web 存档 localStorage 镜像的源码形状契约单测同样并入本翻译单元
#include "test_web_save_contract.cpp"
// WebBackend 平台中立头的源码形状契约单测同样并入本翻译单元
#include "test_web_backend_contract.cpp"
// 系统菜单纯函数单测同样并入本翻译单元，不新增 CMake 测试源文件
#include "test_system_menu.cpp"
// VnView 平台无关注入契约的单测同样并入本翻译单元
#include "test_vnview_contract.cpp"
// 对话框 manifest / 布局换算单测同样并入本翻译单元，不新增 CMake 测试源文件
#include "test_dialogue_box.cpp"
// 说话人名牌 manifest / 布局换算单测同样并入本翻译单元，不新增 CMake 测试源文件
#include "test_nameplate.cpp"
// 故事线布局纯函数单测同样并入本翻译单元，不新增 CMake 测试源文件
#include "test_storyline_layout.cpp"
// 包校验模块单测同样并入本翻译单元，不新增 CMake 测试源文件
#include "test_pack_validation.cpp"
// Fatal 屏无字体诊断显示单测同样并入本翻译单元
#include "test_fatal_display.cpp"
#include <algorithm>
#include <string>

int g_failures = 0;

int main() {
    std::vector<TestCase> &tests = TestRegistry();
    std::sort(tests.begin(), tests.end(), [](const TestCase &a, const TestCase &b) {
        return std::string(a.name) < std::string(b.name);
    });

    int failed_tests = 0;
    for (size_t i = 0; i < tests.size(); ++i) {
        const int before = g_failures;
        tests[i].fn();
        if (g_failures > before) {
            std::printf("[FAIL] %s (%d 处断言失败)\n", tests[i].name, g_failures - before);
            ++failed_tests;
        } else {
            std::printf("[PASS] %s\n", tests[i].name);
        }
    }

    std::printf("%d 个测试，%d 个失败，%d 处断言失败\n",
                static_cast<int>(tests.size()), failed_tests, g_failures);
    return failed_tests == 0 ? 0 : 1;
}
