// main.cpp —— v3.1 galgame 入口：SDL2 窗口 + 手柄 + 核心状态机
//
// 分层：本文件只做平台初始化与主循环，剧情推进交给 VnView（表现层适配器），
// VnView 把 Switch 输入映射为 Stage 的语义输入，Stage 再通过
// StepUntilSuspendOrEnd / SubmitAdvance / SubmitPlayerChoice 驱动核心。
// 核心对 SDL2 / libnx 一无所知。
#include <SDL2/SDL.h>
#include <switch.h>

#include <cstdio>
#include <string>
#include <vector>

#include "assets.h"
#include "gamepack/game_pack.h"
#include "manifest/manifest.h"
#include "platform/filesystem_provider.h"
#include "textutil.h"
#include "vnview.h"

namespace {

constexpr int kScreenW = 1280;
constexpr int kScreenH = 720;
constexpr int kFontSize = 30;

bool initVideo(SDL_Window **win, SDL_Renderer **ren) {
    logStep("V1 SDL_Init video");
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        logStep("V1 SDL_INIT_FAIL");
        return false;
    }
    *win = SDL_CreateWindow("galgame", 0, 0, kScreenW, kScreenH, 0);
    if (*win == nullptr) {
        logStep("V2 WINDOW_FAIL");
        return false;
    }
    *ren = SDL_CreateRenderer(*win, -1, SDL_RENDERER_SOFTWARE);
    if (*ren == nullptr) {
        *ren = SDL_CreateRenderer(*win, -1, SDL_RENDERER_ACCELERATED);
    }
    if (*ren == nullptr) {
        logStep("V3 RENDERER_FAIL");
        return false;
    }
    logStep("V4 VIDEO_OK");
    return true;
}

// 启动失败时把原因画在屏幕上，而不是直接退回 hbmenu（黑屏最难排查）
void renderFatal(SDL_Renderer *ren, TTF_Font *font, const std::string &message) {
    const std::vector<std::string> lines = wrapText(font, message, 1140);
    SDL_SetRenderDrawColor(ren, 20, 10, 10, 255);
    SDL_RenderClear(ren);
    int y = 200;
    for (size_t i = 0; i < lines.size(); ++i) {
        drawText(ren, font, lines[i].c_str(), 70, y, SDL_Color{255, 140, 140, 255});
        y += 44;
    }
    drawText(ren, font, "按 + 退出", 70, y + 44, SDL_Color{180, 180, 200, 255});
    SDL_RenderPresent(ren);
}

// 资源解析上下文：生命周期必须覆盖 VnView 的纹理缓存使用期
struct AssetResolveContext {
    const GamePack &pack;
    const std::string &root;

    AssetResolveContext(const GamePack &p, const std::string &r)
        : pack(p), root(r) {}
};

// assetId → manifest 相对路径 → 包根目录下的完整路径；未映射时返回空串
std::string resolveAssetPath(const std::string &asset_id, void *context) {
    const AssetResolveContext *ctx = static_cast<const AssetResolveContext *>(context);
    std::string relative;
    if (!ResolveAsset(ctx->pack.manifest, asset_id, relative) || relative.empty()) {
        return std::string();
    }
    return JoinPath(ctx->root, relative);
}

} // namespace

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    logStep("G1 start");

    SDL_Window *win = nullptr;
    SDL_Renderer *ren = nullptr;
    if (!initVideo(&win, &ren)) {
        return 1;
    }

    // 固件 20.x 必须先声明支持的手柄类型，否则所有按键都读成 0
    hidInitialize();
    hidSetSupportedNpadStyleSet(0x1FF);
    PadState pad;
    padInitializeDefault(&pad);

    if (!assetsInit()) {
        logStep("G2 ASSETS_FAIL");
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    // 游戏包根目录由平台组装层指定；入口与资源路径只从 manifest 读取
    const std::string root = "romfs:/";
    FilesystemResourceProvider provider;
    GamePack pack;
    std::string err;
    if (!LoadGamePack(root, provider, pack, err)) {
        logStep("G2 MANIFEST_FAIL");
        logStep(err.c_str());
        assetsShutdown();
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    const std::string font_path = JoinPath(root, pack.manifest.font);
    TTF_Font *font = loadFont(font_path.c_str(), kFontSize);
    if (font == nullptr) {
        logStep("G3 FONT_FAIL");
        assetsShutdown();
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    // 图由这里加载并校验，VnView::load 直接消费它，不再重复读文件 / 解析。
    // graph 必须先于 view 声明：局部对象按声明的逆序析构，
    // 这样 view（及其内部 Stage）先销毁，graph 生命周期完整覆盖 view（裸指针契约）。
    // 内层作用域让 view 在 font / renderer 销毁前析构：纹理生命周期必须短于 renderer。
    bool script_failed = false;
    {
        AssetResolveContext resolve_ctx(pack, root);
        Graph graph;
        VnView view(ren, font, resolveAssetPath, &resolve_ctx);
        if (!LoadGraphFromPack(pack, provider, graph, err) || !view.load(graph)) {
            // 停在错误画面上，方便实机上看清失败原因
            const std::string message = err.empty() ? view.lastError() : err;
            logStep("G4 SCRIPT_FAIL");
            logStep(message.c_str());
            while (appletMainLoop()) {
                padUpdate(&pad);
                if (padGetButtonsDown(&pad) & HidNpadButton_Plus) {
                    break;
                }
                renderFatal(ren, font, message);
            }
            script_failed = true;
        } else {
            logStep("G5 RUNNING");

            // 用 SDL 时钟计算真实帧间隔，并限制上限，避免切后台回来后一次性超时
            Uint32 last_ticks = SDL_GetTicks();

            while (appletMainLoop()) {
                padUpdate(&pad);

                const Uint32 now_ticks = SDL_GetTicks();
                float dt = static_cast<float>(now_ticks - last_ticks) / 1000.0f;
                last_ticks = now_ticks;
                if (dt > 0.1f) {
                    dt = 0.1f;
                }

                const u64 down = padGetButtonsDown(&pad);
                if (down & HidNpadButton_Plus) {
                    break;
                }

                view.update(&pad, dt);
                if (view.isFinished()) {
                    break;
                }

                view.render();
                SDL_RenderPresent(ren);
            }
        }
    } // view → graph → resolve_ctx 在此析构，早于下面的 SDL 资源释放

    TTF_CloseFont(font);
    assetsShutdown();
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return script_failed ? 1 : 0;
}
