// GENERATED FILE - do not edit by hand. See tools/gen_cart_bureau.js

// the host's callbacks, for the UI and then for what main.tsx exports. load,
// update and unload are in main.cpp, which includes this last

#pragma once

// Mapped controller (keys and gamepad will trigger) callback for when a "button" is unpressed.
extern "C" __attribute__((export_name("buttonUp"))) void buttonUp(int32_t button, uint32_t player) {
  ui_buttonUp(button, player);
  call_cart("buttonUp", {JS_NewInt32(ctx, button), JS_NewUint32(ctx, player)});
}

// Mapped controller (keys and gamepad will trigger) callback for when a "button" is pressed.
extern "C" __attribute__((export_name("buttonDown"))) void buttonDown(int32_t button, uint32_t player) {
  ui_buttonDown(button, player);
  call_cart("buttonDown", {JS_NewInt32(ctx, button), JS_NewUint32(ctx, player)});
}

// Called when keys are unpressed.
extern "C" __attribute__((export_name("keyUp"))) void keyUp(int32_t key) {
  ui_keyUp(key);
  call_cart("keyUp", {JS_NewInt32(ctx, key)});
}

// Called when keys are pressed.
extern "C" __attribute__((export_name("keyDown"))) void keyDown(int32_t key) {
  ui_keyDown(key);
  call_cart("keyDown", {JS_NewInt32(ctx, key)});
}

// Called when mouse-button is pressed.
extern "C" __attribute__((export_name("mouseDown"))) void mouseDown(int32_t button) {
  ui_mouseDown(button);
  call_cart("mouseDown", {JS_NewInt32(ctx, button)});
}

// Called when mouse-button is released.
extern "C" __attribute__((export_name("mouseUp"))) void mouseUp(int32_t button) {
  ui_mouseUp(button);
  call_cart("mouseUp", {JS_NewInt32(ctx, button)});
}

// Called when mouse is moved.
extern "C" __attribute__((export_name("mouseMoved"))) void mouseMoved(float x, float y) {
  ui_mouseMoved(x, y);
  call_cart("mouseMoved", {JS_NewFloat64(ctx, x), JS_NewFloat64(ctx, y)});
}
