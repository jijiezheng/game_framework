#include "test_harness.h"
#include "platform/web_input_map.h"
#include <string>

TEST(web_key_confirm_group) {
    CHECK(platform::InputMaskFromWebKey("Enter") == platform::kInputConfirm);
    CHECK(platform::InputMaskFromWebKey("Space") == platform::kInputConfirm);
    CHECK(platform::InputMaskFromWebKey("KeyZ") == platform::kInputConfirm);
}
TEST(web_key_cancel_group) {
    CHECK(platform::InputMaskFromWebKey("Escape") == platform::kInputCancel);
    CHECK(platform::InputMaskFromWebKey("Backspace") == platform::kInputCancel);
    CHECK(platform::InputMaskFromWebKey("KeyB") == platform::kInputCancel);
}
TEST(web_key_direction_group) {
    CHECK(platform::InputMaskFromWebKey("ArrowUp") == platform::kInputUp);
    CHECK(platform::InputMaskFromWebKey("KeyW") == platform::kInputUp);
    CHECK(platform::InputMaskFromWebKey("ArrowDown") == platform::kInputDown);
    CHECK(platform::InputMaskFromWebKey("KeyS") == platform::kInputDown);
    CHECK(platform::InputMaskFromWebKey("ArrowLeft") == platform::kInputLeft);
    CHECK(platform::InputMaskFromWebKey("KeyA") == platform::kInputLeft);
    CHECK(platform::InputMaskFromWebKey("ArrowRight") == platform::kInputRight);
    CHECK(platform::InputMaskFromWebKey("KeyD") == platform::kInputRight);
}
TEST(web_key_menu_and_plus) {
    CHECK(platform::InputMaskFromWebKey("KeyX") == platform::kInputMenu);
    CHECK(platform::InputMaskFromWebKey("Tab") == platform::kInputPlus);
}
TEST(web_key_unknown_is_none) {
    CHECK(platform::InputMaskFromWebKey("F13") == platform::kInputNone);
}
