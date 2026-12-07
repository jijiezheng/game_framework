// web_input_map.h —— 浏览器 KeyboardEvent.code 到 InputMask 的纯映射（header-only）
#pragma once
#include "platform/platform_backend.h"
#include <string>

namespace platform {

// 将 DOM KeyboardEvent.code 映射为既有输入位；未知键返回 kInputNone。
// 纯函数：只读参数、无状态、无平台依赖，宿主端与 WASM 端可共用。
inline InputMask InputMaskFromWebKey(const std::string &code) {
    if (code == "Enter" || code == "Space" || code == "KeyZ") {
        return kInputConfirm;
    } else if (code == "Escape" || code == "Backspace" || code == "KeyB") {
        return kInputCancel;
    } else if (code == "ArrowUp" || code == "KeyW") {
        return kInputUp;
    } else if (code == "ArrowDown" || code == "KeyS") {
        return kInputDown;
    } else if (code == "ArrowLeft" || code == "KeyA") {
        return kInputLeft;
    } else if (code == "ArrowRight" || code == "KeyD") {
        return kInputRight;
    } else if (code == "KeyX") {
        return kInputMenu;
    } else if (code == "Tab") {
        return kInputPlus;
    }
    return kInputNone;
}

} // namespace platform
