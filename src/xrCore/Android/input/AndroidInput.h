#pragma once
#include <vector>
#include <array>
#include <functional>
#include <mutex>
#include <atomic>
#include <SDL3/SDL.h>

namespace AndroidInput {
    enum class KeyCode : int { Unknown = 0, MoveForward = SDL_SCANCODE_W, MoveBackward = SDL_SCANCODE_S, MoveLeft = SDL_SCANCODE_A, MoveRight = SDL_SCANCODE_D, Fire = SDL_SCANCODE_SPACE, Aim = SDL_SCANCODE_RMB, Reload = SDL_SCANCODE_R, Jump = SDL_SCANCODE_LSHIFT, Crouch = SDL_SCANCODE_LCTRL, Sprint = SDL_SCANCODE_LALT, Interact = SDL_SCANCODE_E, Inventory = SDL_SCANCODE_TAB, PDA = SDL_SCANCODE_P, NextWeapon = SDL_SCANCODE_1, PrevWeapon = SDL_SCANCODE_2, Back = SDL_SCANCODE_ESCAPE, Menu = SDL_SCANCODE_M };
    struct TouchPoint { int id = -1; float x = 0.0f, y = 0.0f, pressure = 1.0f; bool active = false; };
    struct VirtualJoystick { int touch_id = -1; float center_x = 0.0f, center_y = 0.0f, radius = 0.15f, deadzone = 0.15f, x = 0.0f, y = 0.0f; bool active = false; void Update(float tx, float ty); void Reset(); };
    struct VirtualButton { float x = 0.0f, y = 0.0f, width = 0.1f, height = 0.1f; KeyCode key_code = KeyCode::Unknown; int touch_id = -1; bool pressed = false, prev_pressed = false; bool Contains(float tx, float ty) const; void Update(float tx, float ty, bool down); };
    struct GamepadState { bool connected = false; SDL_Gamepad* sdl_gamepad = nullptr; std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> buttons{}; std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> prev_buttons{}; std::array<float, SDL_GAMEPAD_AXIS_COUNT> axes{}; float left_trigger = 0.0f, right_trigger = 0.0f; bool IsPressed(SDL_GamepadButton button) const; bool WasPressed(SDL_GamepadButton button) const; bool WasReleased(SDL_GamepadButton button) const; float GetAxis(SDL_GamepadAxis axis) const; };
    using KeyCallback = std::function<void(KeyCode key, bool pressed)>;
    using TouchCallback = std::function<void(int touch_id, float x, float y, bool down)>;
    using GamepadCallback = std::function<void(int device_index, bool connected)>;
    bool Initialize(); void Shutdown(); void Update();
    const bool* GetKeyboardState(int* num_keys = nullptr);
    bool IsKeyPressed(KeyCode key); bool IsKeyJustPressed(KeyCode key); bool IsKeyJustReleased(KeyCode key);
    int GetTouchCount() const; const TouchPoint* GetTouch(int index) const; const TouchPoint* GetTouchById(int touch_id) const;
    VirtualJoystick& GetLeftJoystick(); VirtualJoystick& GetRightJoystick();
    std::vector<VirtualButton>& GetVirtualButtons(); void AddVirtualButton(const VirtualButton& button); void RemoveVirtualButton(KeyCode key_code); void ClearVirtualButtons();
    int GetGamepadCount() const; GamepadState* GetGamepad(int index); GamepadState* GetGamepadById(SDL_JoystickID instance_id);
    void SetKeyCallback(KeyCallback callback); void SetTouchCallback(TouchCallback callback); void SetGamepadCallback(GamepadCallback callback);
    void StartTextInput(const char* initial_text = ""); void StopTextInput(); const char* GetInputText(); void ClearInputText();
    void GetMousePosition(float& x, float& y); bool IsMouseButtonPressed(int button); void SetMouseRelativeMode(bool enabled);
    void VibrateGamepad(int index, float low_freq, float high_freq, int duration_ms); void VibrateTouch(int duration_ms);
    void SetScreenSize(int width, int height); void GetScreenSize(int& width, int& height);
    enum class LayoutPreset { Standard, Modern, Custom }; void SetLayoutPreset(LayoutPreset preset); LayoutPreset GetLayoutPreset();
}
