#include "AndroidInput.h"
#include <android/log.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <mutex>

#define LOG_TAG "IXRayInput"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {
    int g_screen_width = 1920, g_screen_height = 1080;
    std::array<bool, SDL_NUM_SCANCODES> g_key_state{}, g_prev_key_state{};
    struct TouchPointInternal : public AndroidInput::TouchPoint { int sdl_finger_id = -1; };
    std::vector<TouchPointInternal> g_touches; std::mutex g_touch_mutex;
    AndroidInput::VirtualJoystick g_left_joystick, g_right_joystick;
    std::vector<AndroidInput::VirtualButton> g_virtual_buttons;
    AndroidInput::LayoutPreset g_layout = AndroidInput::LayoutPreset::Standard;
    struct GamepadEntry { SDL_Gamepad* gamepad = nullptr; SDL_JoystickID instance_id = -1; AndroidInput::GamepadState state; };
    std::vector<GamepadEntry> g_gamepads; std::mutex g_gamepad_mutex;
    AndroidInput::KeyCallback g_key_callback; AndroidInput::TouchCallback g_touch_callback; AndroidInput::GamepadCallback g_gamepad_callback;
    std::string g_input_text; bool g_text_input_active = false;
    float g_mouse_x = 0.0f, g_mouse_y = 0.0f; std::array<bool, 8> g_mouse_buttons{}; bool g_mouse_relative = false;
    void SetupLayout(AndroidInput::LayoutPreset preset) { g_virtual_buttons.clear(); if (preset == AndroidInput::LayoutPreset::Standard) { float bs = 0.12f, m = 0.03f; g_virtual_buttons.push_back({1-m-bs, 1-m-bs, bs, bs, AndroidInput::KeyCode::Fire}); g_virtual_buttons.push_back({1-m-bs, 1-2*m-2*bs, bs, bs, AndroidInput::KeyCode::Aim}); g_virtual_buttons.push_back({m, 1-m-bs, bs, bs, AndroidInput::KeyCode::Reload}); g_virtual_buttons.push_back({m, 1-2*m-2*bs, bs, bs, AndroidInput::KeyCode::Jump}); g_virtual_buttons.push_back({m+bs+m, 1-m-bs, bs, bs, AndroidInput::KeyCode::Crouch}); g_virtual_buttons.push_back({m+bs+m, 1-2*m-2*bs, bs, bs, AndroidInput::KeyCode::Sprint}); g_virtual_buttons.push_back({0.5f-bs*0.5f, 1-m-bs, bs, bs, AndroidInput::KeyCode::Interact}); g_virtual_buttons.push_back({m, m, bs*0.8f, bs*0.8f, AndroidInput::KeyCode::Inventory}); g_virtual_buttons.push_back({1-m-bs*0.8f, m, bs*0.8f, bs*0.8f, AndroidInput::KeyCode::PDA}); g_virtual_buttons.push_back({0.5f-bs-m, 1-m-bs, bs, bs, AndroidInput::KeyCode::NextWeapon}); g_virtual_buttons.push_back({0.5f+m, 1-m-bs, bs, bs, AndroidInput::KeyCode::PrevWeapon}); } g_left_joystick = {.center_x=0.15f, .center_y=0.85f, .radius=0.15f}; g_right_joystick = {.center_x=0.85f, .center_y=0.85f, .radius=0.15f}; }
} // namespace

namespace AndroidInput {
    bool Initialize() {
        if (SDL_InitSubSystem(SDL_INIT_GAMEPAD) < 0) return false;
        int count = 0; SDL_JoystickID* joysticks = SDL_GetJoysticks(&count);
        if (joysticks) { for (int i = 0; i < count; ++i) if (SDL_IsGamepad(joysticks[i])) { SDL_Gamepad* gp = SDL_OpenGamepad(joysticks[i]); if (gp) { std::lock_guard<std::mutex> lock(g_gamepad_mutex); GamepadEntry e; e.gamepad = gp; e.instance_id = SDL_GetGamepadID(gp); e.state.connected = true; e.state.sdl_gamepad = gp; g_gamepads.push_back(std::move(e)); } } SDL_free(joysticks); }
        SetupLayout(g_layout); SDL_SetEventEnabled(SDL_EVENT_FINGER_DOWN, true); SDL_SetEventEnabled(SDL_EVENT_FINGER_UP, true); SDL_SetEventEnabled(SDL_EVENT_FINGER_MOTION, true); return true;
    }
    void Shutdown() { std::lock_guard<std::mutex> lock(g_gamepad_mutex); for (auto& e : g_gamepads) if (e.gamepad) SDL_CloseGamepad(e.gamepad); g_gamepads.clear(); SDL_QuitSubSystem(SDL_INIT_GAMEPAD); }
    void Update() { g_prev_key_state = g_key_state; const bool* sdl_keys = SDL_GetKeyboardState(nullptr); if (sdl_keys) for (int i = 0; i < SDL_NUM_SCANCODES; ++i) g_key_state[i] = sdl_keys[i]; for (auto& btn : g_virtual_buttons) btn.prev_pressed = btn.pressed; g_left_joystick.Update(g_left_joystick.x, g_left_joystick.y); g_right_joystick.Update(g_right_joystick.x, g_right_joystick.y); std::lock_guard<std::mutex> lock(g_gamepad_mutex); for (auto& e : g_gamepads) if (e.gamepad) { e.state.prev_buttons = e.state.buttons; for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; ++i) e.state.buttons[i] = SDL_GetGamepadButton(e.gamepad, (SDL_GamepadButton)i); for (int i = 0; i < SDL_GAMEPAD_AXIS_COUNT; ++i) e.state.axes[i] = SDL_GetGamepadAxis(e.gamepad, (SDL_GamepadAxis)i) / 32767.0f; e.state.left_trigger = e.state.axes[SDL_GAMEPAD_AXIS_LEFT_TRIGGER]; e.state.right_trigger = e.state.axes[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER]; } }
    const bool* GetKeyboardState(int* num_keys) { if (num_keys) *num_keys = SDL_NUM_SCANCODES; return g_key_state.data(); }
    bool IsKeyPressed(KeyCode key) { int sc = (int)key; return sc >= 0 && sc < SDL_NUM_SCANCODES && g_key_state[sc]; }
    bool IsKeyJustPressed(KeyCode key) { int sc = (int)key; return sc >= 0 && sc < SDL_NUM_SCANCODES && g_key_state[sc] && !g_prev_key_state[sc]; }
    bool IsKeyJustReleased(KeyCode key) { int sc = (int)key; return sc >= 0 && sc < SDL_NUM_SCANCODES && !g_key_state[sc] && g_prev_key_state[sc]; }
    int GetTouchCount() const { std::lock_guard<std::mutex> lock(g_touch_mutex); return g_touches.size(); }
    const TouchPoint* GetTouch(int index) const { std::lock_guard<std::mutex> lock(g_touch_mutex); return (index >= 0 && index < (int)g_touches.size()) ? &g_touches[index] : nullptr; }
    const TouchPoint* GetTouchById(int touch_id) const { std::lock_guard<std::mutex> lock(g_touch_mutex); for (const auto& t : g_touches) if (t.id == touch_id) return &t; return nullptr; }
    void VirtualJoystick::Update(float tx, float ty) { if (!active) { x = y = 0; return; } float dx = (tx - center_x) / radius, dy = (ty - center_y) / radius; float dist = sqrtf(dx*dx + dy*dy); if (dist > 1) { dx /= dist; dy /= dist; dist = 1; } if (dist < deadzone) x = y = 0; else { x = dx; y = dy; } }
    void VirtualJoystick::Reset() { active = false; touch_id = -1; x = y = 0; }
    VirtualJoystick& GetLeftJoystick() { return g_left_joystick; }
    VirtualJoystick& GetRightJoystick() { return g_right_joystick; }
    std::vector<VirtualButton>& GetVirtualButtons() { return g_virtual_buttons; }
    void AddVirtualButton(const VirtualButton& b) { g_virtual_buttons.push_back(b); }
    void RemoveVirtualButton(KeyCode kc) { g_virtual_buttons.erase(std::remove_if(g_virtual_buttons.begin(), g_virtual_buttons.end(), [kc](const VirtualButton& b){ return b.key_code == kc; }), g_virtual_buttons.end()); }
    void ClearVirtualButtons() { g_virtual_buttons.clear(); }
    bool VirtualButton::Contains(float tx, float ty) const { return tx >= x && tx <= x+width && ty >= y && ty <= y+height; }
    void VirtualButton::Update(float tx, float ty, bool down) { prev_pressed = pressed; if (down && Contains(tx, ty)) { touch_id = -1; pressed = true; } else if (!down && pressed) { pressed = false; touch_id = -1; } }
    int GetGamepadCount() const { std::lock_guard<std::mutex> lock(g_gamepad_mutex); return g_gamepads.size(); }
    GamepadState* GetGamepad(int index) { std::lock_guard<std::mutex> lock(g_gamepad_mutex); return (index >= 0 && index < (int)g_gamepads.size()) ? &g_gamepads[index].state : nullptr; }
    GamepadState* GetGamepadById(SDL_JoystickID id) { std::lock_guard<std::mutex> lock(g_gamepad_mutex); for (auto& e : g_gamepads) if (e.instance_id == id) return &e.state; return nullptr; }
    bool GamepadState::IsPressed(SDL_GamepadButton b) const { int i = (int)b; return i >= 0 && i < SDL_GAMEPAD_BUTTON_COUNT && buttons[i]; }
    bool GamepadState::WasPressed(SDL_GamepadButton b) const { int i = (int)b; return i >= 0 && i < SDL_GAMEPAD_BUTTON_COUNT && buttons[i] && !prev_buttons[i]; }
    bool GamepadState::WasReleased(SDL_GamepadButton b) const { int i = (int)b; return i >= 0 && i < SDL_GAMEPAD_BUTTON_COUNT && !buttons[i] && prev_buttons[i]; }
    float GamepadState::GetAxis(SDL_GamepadAxis a) const { int i = (int)a; return i >= 0 && i < SDL_GAMEPAD_AXIS_COUNT ? axes[i] : 0; }
    void SetKeyCallback(KeyCallback cb) { g_key_callback = std::move(cb); }
    void SetTouchCallback(TouchCallback cb) { g_touch_callback = std::move(cb); }
    void SetGamepadCallback(GamepadCallback cb) { g_gamepad_callback = std::move(cb); }
    void StartTextInput(const char* t) { g_text_input_active = true; g_input_text = t ? t : ""; SDL_StartTextInput(nullptr); }
    void StopTextInput() { g_text_input_active = false; SDL_StopTextInput(); }
    const char* GetInputText() { return g_input_text.c_str(); }
    void ClearInputText() { g_input_text.clear(); }
    void GetMousePosition(float& x, float& y) { x = g_mouse_x; y = g_mouse_y; }
    bool IsMouseButtonPressed(int b) { return b >= 0 && b < 8 ? g_mouse_buttons[b] : false; }
    void SetMouseRelativeMode(bool en) { g_mouse_relative = en; SDL_SetWindowRelativeMouseMode(nullptr, en); }
    void VibrateGamepad(int index, float lf, float hf, int dur) { std::lock_guard<std::mutex> lock(g_gamepad_mutex); if (index >= 0 && index < (int)g_gamepads.size() && g_gamepads[index].gamepad) SDL_RumbleGamepad(g_gamepads[index].gamepad, (Uint16)(lf*65535), (Uint16)(hf*65535), (Uint32)dur); }
    void VibrateTouch(int dur) {}
    void SetScreenSize(int w, int h) { g_screen_width = w; g_screen_height = h; }
    void GetScreenSize(int& w, int& h) { w = g_screen_width; h = g_screen_height; }
    void SetLayoutPreset(LayoutPreset p) { g_layout = p; SetupLayout(p); }
    LayoutPreset GetLayoutPreset() { return g_layout; }
}
extern "C" void AndroidInput_HandleSDLEvent(const SDL_Event* event) {
    using namespace AndroidInput;
    switch (event->type) {
        case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: { SDL_Scancode sc = event->key.scancode; bool down = event->type == SDL_EVENT_KEY_DOWN; if (sc < SDL_NUM_SCANCODES) { g_key_state[sc] = down; if (g_key_callback) g_key_callback((KeyCode)sc, down); } break; }
        case SDL_EVENT_FINGER_DOWN: { std::lock_guard<std::mutex> lock(g_touch_mutex); int fid = event->tfinger.fingerId; float tx = event->tfinger.x, ty = event->tfinger.y; bool handled = false; for (auto& btn : g_virtual_buttons) if (btn.Contains(tx, ty)) { btn.touch_id = fid; btn.pressed = true; handled = true; int sc = (int)btn.key_code; if (sc >= 0 && sc < SDL_NUM_SCANCODES) { g_key_state[sc] = true; if (g_key_callback) g_key_callback(btn.key_code, true); } break; } if (!handled) { float dx = tx - g_left_joystick.center_x, dy = ty - g_left_joystick.center_y; if (dx*dx + dy*dy <= g_left_joystick.radius*g_left_joystick.radius) { g_left_joystick.active = true; g_left_joystick.touch_id = fid; handled = true; } else { dx = tx - g_right_joystick.center_x; dy = ty - g_right_joystick.center_y; if (dx*dx + dy*dy <= g_right_joystick.radius*g_right_joystick.radius) { g_right_joystick.active = true; g_right_joystick.touch_id = fid; handled = true; } } } TouchPointInternal tp; tp.id = fid; tp.x = tx; tp.y = ty; tp.pressure = event->tfinger.pressure; tp.active = true; tp.sdl_finger_id = fid; g_touches.push_back(std::move(tp)); if (g_touch_callback) g_touch_callback(fid, tx, ty, true); break; }
        case SDL_EVENT_FINGER_UP: { std::lock_guard<std::mutex> lock(g_touch_mutex); int fid = event->tfinger.fingerId; float tx = event->tfinger.x, ty = event->tfinger.y; for (auto& btn : g_virtual_buttons) if (btn.touch_id == fid) { btn.touch_id = -1; btn.pressed = false; int sc = (int)btn.key_code; if (sc >= 0 && sc < SDL_NUM_SCANCODES) { g_key_state[sc] = false; if (g_key_callback) g_key_callback(btn.key_code, false); } } if (g_left_joystick.touch_id == fid) g_left_joystick.Reset(); if (g_right_joystick.touch_id == fid) g_right_joystick.Reset(); auto it = std::find_if(g_touches.begin(), g_touches.end(), [fid](const TouchPointInternal& t){ return t.id == fid; }); if (it != g_touches.end()) g_touches.erase(it); if (g_touch_callback) g_touch_callback(fid, tx, ty, false); break; }
        case SDL_EVENT_FINGER_MOTION: { std::lock_guard<std::mutex> lock(g_touch_mutex); int fid = event->tfinger.fingerId; float tx = event->tfinger.x, ty = event->tfinger.y; auto it = std::find_if(g_touches.begin(), g_touches.end(), [fid](const TouchPointInternal& t){ return t.id == fid; }); if (it != g_touches.end()) { it->x = tx; it->y = ty; it->pressure = event->tfinger.pressure; } if (g_left_joystick.active && g_left_joystick.touch_id == fid) g_left_joystick.Update(tx, ty); if (g_right_joystick.active && g_right_joystick.touch_id == fid) g_right_joystick.Update(tx, ty); for (auto& btn : g_virtual_buttons) if (btn.touch_id == fid && !btn.Contains(tx, ty)) { btn.pressed = false; int sc = (int)btn.key_code; if (sc >= 0 && sc < SDL_NUM_SCANCODES) { g_key_state[sc] = false; if (g_key_callback) g_key_callback(btn.key_code, false); } } if (g_touch_callback) g_touch_callback(fid, tx, ty, true); break; }
        case SDL_EVENT_GAMEPAD_ADDED: { SDL_Gamepad* gp = SDL_OpenGamepad(event->gdevice.which); if (gp) { std::lock_guard<std::mutex> lock(g_gamepad_mutex); GamepadEntry e; e.gamepad = gp; e.instance_id = SDL_GetGamepadID(gp); e.state.connected = true; e.state.sdl_gamepad = gp; g_gamepads.push_back(std::move(e)); if (g_gamepad_callback) g_gamepad_callback(g_gamepads.size()-1, true); } break; }
        case SDL_EVENT_GAMEPAD_REMOVED: { std::lock_guard<std::mutex> lock(g_gamepad_mutex); auto it = std::find_if(g_gamepads.begin(), g_gamepads.end(), [event](const GamepadEntry& e){ return e.instance_id == event->gdevice.which; }); if (it != g_gamepads.end()) { int idx = it - g_gamepads.begin(); if (it->gamepad) SDL_CloseGamepad(it->gamepad); g_gamepads.erase(it); if (g_gamepad_callback) g_gamepad_callback(idx, false); } break; }
        case SDL_EVENT_TEXT_INPUT: if (g_text_input_active) g_input_text += event->text.text; break;
        case SDL_EVENT_MOUSE_MOTION: g_mouse_x = event->motion.x; g_mouse_y = event->motion.y; break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: { int b = event->button.button - 1; bool down = event->type == SDL_EVENT_MOUSE_BUTTON_DOWN; if (b >= 0 && b < 8) g_mouse_buttons[b] = down; break; }
    }
}
