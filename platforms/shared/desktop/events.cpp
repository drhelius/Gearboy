/*
 * Gearboy - Nintendo Game Boy Emulator
 * Copyright (C) 2012  Ignacio Sanchez

 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * any later version.

 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.

 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see http://www.gnu.org/licenses/
 *
 */

#include <SDL3/SDL.h>
#include "gearboy.h"
#include "config.h"
#include "gui.h"
#include "gui_actions.h"
#include "gui_notifications.h"
#include "emu.h"
#include "application.h"
#include "gamepad.h"
#include "../ps2_keyboard_scancodes.h"

#define EVENTS_IMPORT
#include "events.h"

static unsigned rewind_held = 0;
static bool keyboard_captured = false;
static bool captured_keys[SDL_SCANCODE_COUNT] = {};
static bool ps2_pressed[SDL_SCANCODE_COUNT] = {};
static unsigned ps2_reserved = 0;
static bool input_updated = false;
static Uint16 input_last_state[GEARBOY_MAX_GAMEPADS] = { };

static bool events_check_hotkey(const SDL_Event* event, const config_Hotkey& hotkey, bool allow_repeat);
static bool events_match_hotkey_scancode(const SDL_Event* event, const config_Hotkey& hotkey);
static Uint16 input_build_state(int controller);
static Uint16 input_filter_opposing_directions(int controller, Uint16 state);
static void input_apply_state(int controller, Uint16 before, Uint16 now);

static u16 ps2_map_key(SDL_Scancode scancode)
{
    switch (scancode)
    {
        case SDL_SCANCODE_A: return PS2_SCANCODE_A;
        case SDL_SCANCODE_B: return PS2_SCANCODE_B;
        case SDL_SCANCODE_C: return PS2_SCANCODE_C;
        case SDL_SCANCODE_D: return PS2_SCANCODE_D;
        case SDL_SCANCODE_E: return PS2_SCANCODE_E;
        case SDL_SCANCODE_F: return PS2_SCANCODE_F;
        case SDL_SCANCODE_G: return PS2_SCANCODE_G;
        case SDL_SCANCODE_H: return PS2_SCANCODE_H;
        case SDL_SCANCODE_I: return PS2_SCANCODE_I;
        case SDL_SCANCODE_J: return PS2_SCANCODE_J;
        case SDL_SCANCODE_K: return PS2_SCANCODE_K;
        case SDL_SCANCODE_L: return PS2_SCANCODE_L;
        case SDL_SCANCODE_M: return PS2_SCANCODE_M;
        case SDL_SCANCODE_N: return PS2_SCANCODE_N;
        case SDL_SCANCODE_O: return PS2_SCANCODE_O;
        case SDL_SCANCODE_P: return PS2_SCANCODE_P;
        case SDL_SCANCODE_Q: return PS2_SCANCODE_Q;
        case SDL_SCANCODE_R: return PS2_SCANCODE_R;
        case SDL_SCANCODE_S: return PS2_SCANCODE_S;
        case SDL_SCANCODE_T: return PS2_SCANCODE_T;
        case SDL_SCANCODE_U: return PS2_SCANCODE_U;
        case SDL_SCANCODE_V: return PS2_SCANCODE_V;
        case SDL_SCANCODE_W: return PS2_SCANCODE_W;
        case SDL_SCANCODE_X: return PS2_SCANCODE_X;
        case SDL_SCANCODE_Y: return PS2_SCANCODE_Y;
        case SDL_SCANCODE_Z: return PS2_SCANCODE_Z;
        case SDL_SCANCODE_1: return PS2_SCANCODE_1;
        case SDL_SCANCODE_2: return PS2_SCANCODE_2;
        case SDL_SCANCODE_3: return PS2_SCANCODE_3;
        case SDL_SCANCODE_4: return PS2_SCANCODE_4;
        case SDL_SCANCODE_5: return PS2_SCANCODE_5;
        case SDL_SCANCODE_6: return PS2_SCANCODE_6;
        case SDL_SCANCODE_7: return PS2_SCANCODE_7;
        case SDL_SCANCODE_8: return PS2_SCANCODE_8;
        case SDL_SCANCODE_9: return PS2_SCANCODE_9;
        case SDL_SCANCODE_0: return PS2_SCANCODE_0;
        case SDL_SCANCODE_ESCAPE: return PS2_SCANCODE_ESCAPE;
        case SDL_SCANCODE_GRAVE: return PS2_SCANCODE_GRAVE;
        case SDL_SCANCODE_MINUS: return PS2_SCANCODE_MINUS;
        case SDL_SCANCODE_EQUALS: return PS2_SCANCODE_EQUALS;
        case SDL_SCANCODE_BACKSPACE: return PS2_SCANCODE_BACKSPACE;
        case SDL_SCANCODE_TAB: return PS2_SCANCODE_TAB;
        case SDL_SCANCODE_LEFTBRACKET: return PS2_SCANCODE_LEFTBRACKET;
        case SDL_SCANCODE_RIGHTBRACKET: return PS2_SCANCODE_RIGHTBRACKET;
        case SDL_SCANCODE_NONUSBACKSLASH: return PS2_SCANCODE_NONUSBACKSLASH;
        case SDL_SCANCODE_NONUSHASH:
        case SDL_SCANCODE_BACKSLASH: return PS2_SCANCODE_BACKSLASH;
        case SDL_SCANCODE_SEMICOLON: return PS2_SCANCODE_SEMICOLON;
        case SDL_SCANCODE_APOSTROPHE: return PS2_SCANCODE_APOSTROPHE;
        case SDL_SCANCODE_RETURN: return PS2_SCANCODE_RETURN;
        case SDL_SCANCODE_LSHIFT: return PS2_SCANCODE_LSHIFT;
        case SDL_SCANCODE_RSHIFT: return PS2_SCANCODE_RSHIFT;
        case SDL_SCANCODE_LCTRL: return PS2_SCANCODE_LCTRL;
        case SDL_SCANCODE_LALT: return PS2_SCANCODE_LALT;
        case SDL_SCANCODE_SPACE: return PS2_SCANCODE_SPACE;
        case SDL_SCANCODE_COMMA: return PS2_SCANCODE_COMMA;
        case SDL_SCANCODE_PERIOD: return PS2_SCANCODE_PERIOD;
        case SDL_SCANCODE_SLASH: return PS2_SCANCODE_SLASH;
        case SDL_SCANCODE_F1: return PS2_SCANCODE_F1;
        case SDL_SCANCODE_F2: return PS2_SCANCODE_F2;
        case SDL_SCANCODE_F3: return PS2_SCANCODE_F3;
        case SDL_SCANCODE_F4: return PS2_SCANCODE_F4;
        case SDL_SCANCODE_F5: return PS2_SCANCODE_F5;
        case SDL_SCANCODE_F6: return PS2_SCANCODE_F6;
        case SDL_SCANCODE_F7: return PS2_SCANCODE_F7;
        case SDL_SCANCODE_F8: return PS2_SCANCODE_F8;
        case SDL_SCANCODE_F9: return PS2_SCANCODE_F9;
        case SDL_SCANCODE_F10: return PS2_SCANCODE_F10;
        case SDL_SCANCODE_F11: return PS2_SCANCODE_F11;
        case SDL_SCANCODE_F12: return PS2_SCANCODE_F12;
        case SDL_SCANCODE_PRINTSCREEN: return PS2_SCANCODE_PRINTSCREEN;
        case SDL_SCANCODE_PAUSE: return PS2_SCANCODE_PAUSE;
        case SDL_SCANCODE_CAPSLOCK: return PS2_SCANCODE_CAPSLOCK;
        case SDL_SCANCODE_SCROLLLOCK: return PS2_SCANCODE_SCROLLLOCK;
        case SDL_SCANCODE_NUMLOCKCLEAR: return PS2_SCANCODE_NUMLOCK;
        case SDL_SCANCODE_UP: return PS2_SCANCODE_UP;
        case SDL_SCANCODE_DOWN: return PS2_SCANCODE_DOWN;
        case SDL_SCANCODE_LEFT: return PS2_SCANCODE_LEFT;
        case SDL_SCANCODE_RIGHT: return PS2_SCANCODE_RIGHT;
        case SDL_SCANCODE_KP_0: return PS2_SCANCODE_KP_0;
        case SDL_SCANCODE_KP_1: return PS2_SCANCODE_KP_1;
        case SDL_SCANCODE_KP_2: return PS2_SCANCODE_KP_2;
        case SDL_SCANCODE_KP_3: return PS2_SCANCODE_KP_3;
        case SDL_SCANCODE_KP_4: return PS2_SCANCODE_KP_4;
        case SDL_SCANCODE_KP_5: return PS2_SCANCODE_KP_5;
        case SDL_SCANCODE_KP_6: return PS2_SCANCODE_KP_6;
        case SDL_SCANCODE_KP_7: return PS2_SCANCODE_KP_7;
        case SDL_SCANCODE_KP_8: return PS2_SCANCODE_KP_8;
        case SDL_SCANCODE_KP_9: return PS2_SCANCODE_KP_9;
        case SDL_SCANCODE_KP_PERIOD: return PS2_SCANCODE_KP_PERIOD;
        case SDL_SCANCODE_KP_DIVIDE: return PS2_SCANCODE_KP_DIVIDE;
        case SDL_SCANCODE_KP_MULTIPLY: return PS2_SCANCODE_KP_MULTIPLY;
        case SDL_SCANCODE_KP_MINUS: return PS2_SCANCODE_KP_MINUS;
        case SDL_SCANCODE_KP_PLUS: return PS2_SCANCODE_KP_PLUS;
        case SDL_SCANCODE_KP_ENTER: return PS2_SCANCODE_KP_ENTER;
        case SDL_SCANCODE_INSERT: return PS2_SCANCODE_INSERT;
        case SDL_SCANCODE_DELETE: return PS2_SCANCODE_DELETE;
        case SDL_SCANCODE_HOME: return PS2_SCANCODE_HOME;
        case SDL_SCANCODE_END: return PS2_SCANCODE_END;
        case SDL_SCANCODE_PAGEUP: return PS2_SCANCODE_PAGEUP;
        case SDL_SCANCODE_PAGEDOWN: return PS2_SCANCODE_PAGEDOWN;
        case SDL_SCANCODE_RCTRL: return PS2_SCANCODE_RCTRL;
        case SDL_SCANCODE_RALT: return PS2_SCANCODE_RALT;
        case SDL_SCANCODE_LGUI: return PS2_SCANCODE_LGUI;
        case SDL_SCANCODE_RGUI: return PS2_SCANCODE_RGUI;
        case SDL_SCANCODE_APPLICATION: return PS2_SCANCODE_APPLICATION;
        default: return PS2_SCANCODE_UNKNOWN;
    }
}

bool events_is_keyboard_captured(void)
{
    return keyboard_captured;
}

static void ps2_key_event(SDL_Scancode scancode, bool down)
{
    if (scancode <= SDL_SCANCODE_UNKNOWN || scancode >= SDL_SCANCODE_COUNT || ps2_pressed[scancode] == down)
        return;

    u16 key = ps2_map_key(scancode);
    if (!key)
        return;

    u8 sequence[k_ps2_max_sequence];
    unsigned size = ps2_key_sequence(key, down, sequence);
    unsigned release_size = ps2_release_size(key);
    unsigned reserved = down ? ps2_reserved + release_size : ps2_reserved - release_size;

    if (size && !emu_queue_ps2_scan_codes(sequence, size, reserved))
        return;

    ps2_reserved = reserved;
    ps2_pressed[scancode] = down;
}

void events_set_keyboard_capture(bool capture)
{
    if (capture == keyboard_captured || (capture && !emu_ps2_keyboard_is_enabled()))
        return;

    keyboard_captured = capture;
    if (capture)
    {
        events_set_shortcut(-1, config_HotkeyIndex_Rewind, false);

        const char* hotkey = config_hotkeys[config_HotkeyIndex_CaptureKeyboard].str;
        char detail[96];
        snprintf(detail, sizeof(detail), "%s to release", hotkey);
        gui_notify(gui_NotificationInfo, ICON_MD_KEYBOARD, "Keyboard captured", hotkey[0] ? detail : NULL, "keyboard");
    }
    else
    {
        for (int i = 0; i < SDL_SCANCODE_COUNT; i++)
        {
            if (ps2_pressed[i])
                ps2_key_event((SDL_Scancode)i, false);
        }

        gui_notify(gui_NotificationInfo, ICON_MD_KEYBOARD, "Keyboard released", NULL, "keyboard",
            gui_NotificationDurationShort);
    }
}

void events_reset_ps2_keys(void)
{
    memset(ps2_pressed, 0, sizeof(ps2_pressed));
    ps2_reserved = 0;
    events_set_keyboard_capture(false);
}

void events_set_shortcut(int controller, int hotkey, bool pressed)
{
    if (hotkey == config_HotkeyIndex_Rewind)
    {
        unsigned source = 1u << (controller + 1);
        unsigned previous = rewind_held;
        rewind_held = pressed ? previous | source : previous & ~source;

        if (!previous && rewind_held)
            gui_action_rewind_pressed();
        else if (previous && !rewind_held)
            gui_action_rewind_released();
        return;
    }

    if (!pressed)
        return;

    for (int i = 0; i < GUI_HOTKEY_MAP_COUNT; i++)
    {
        if (gui_hotkey_map[i].config_index == hotkey)
        {
            gui_shortcut(gui_hotkey_map[i].shortcut);
            return;
        }
    }
}

void events_release_rewind(void)
{
    if (rewind_held)
    {
        rewind_held = 0;
        gui_action_rewind_released();
    }
}

void events_shortcuts(const SDL_Event* event)
{
    if (event->type != SDL_EVENT_KEY_DOWN && event->type != SDL_EVENT_KEY_UP)
        return;

    SDL_Scancode scancode = event->key.scancode;
    if (scancode <= SDL_SCANCODE_UNKNOWN || scancode >= SDL_SCANCODE_COUNT)
        return;

    if (event->type == SDL_EVENT_KEY_UP)
    {
        captured_keys[scancode] = false;
        ps2_key_event(scancode, false);

        if (events_match_hotkey_scancode(event, config_hotkeys[config_HotkeyIndex_Rewind]))
            events_set_shortcut(-1, config_HotkeyIndex_Rewind, false);

        return;
    }

    if (event->key.repeat && captured_keys[scancode])
        return;

    captured_keys[scancode] = keyboard_captured;
    if (keyboard_captured)
    {
        if (events_check_hotkey(event, config_hotkeys[config_HotkeyIndex_CaptureKeyboard], false))
            gui_shortcut(gui_ShortcutCaptureKeyboard);
        else if (!event->key.repeat)
            ps2_key_event(scancode, true);

        return;
    }

    if (events_check_hotkey(event, config_hotkeys[config_HotkeyIndex_Rewind], false))
    {
        events_set_shortcut(-1, config_HotkeyIndex_Rewind, true);
        return;
    }

    // Check special case hotkeys first
    if (events_check_hotkey(event, config_hotkeys[config_HotkeyIndex_Quit], false))
    {
        application_trigger_quit();
        return;
    }

    // Check all hotkeys mapped to gui shortcuts
    for (int i = 0; i < GUI_HOTKEY_MAP_COUNT; i++)
    {
        if (events_check_hotkey(event, config_hotkeys[gui_hotkey_map[i].config_index], gui_hotkey_map[i].allow_repeat))
        {
            if (gui_hotkey_map[i].shortcut == gui_ShortcutCaptureKeyboard)
            {
                if (!emu_ps2_keyboard_is_enabled())
                    continue;

                captured_keys[scancode] = true;
            }

            gui_shortcut(gui_hotkey_map[i].shortcut);
            return;
        }
    }

    // Fixed hotkeys for debug copy/paste/select operations
    int key = event->key.scancode;
    SDL_Keymod mods = event->key.mod;

    if (event->key.repeat == 0 && key == SDL_SCANCODE_A && (mods & CONFIG_PRIMARY_KMOD))
    {
        gui_shortcut(gui_ShortcutDebugSelectAll);
        return;
    }

    if (event->key.repeat == 0 && key == SDL_SCANCODE_C && (mods & CONFIG_PRIMARY_KMOD))
    {
        gui_shortcut(gui_ShortcutDebugCopy);
        return;
    }

    if (event->key.repeat == 0 && key == SDL_SCANCODE_V && (mods & CONFIG_PRIMARY_KMOD))
    {
        gui_shortcut(gui_ShortcutDebugPaste);
        return;
    }

    // ESC to exit fullscreen
    if (event->key.repeat == 0 && key == SDL_SCANCODE_ESCAPE)
    {
        if (config_emulator.fullscreen && !config_emulator.always_show_menu && !emu_is_video_recording())
        {
            config_emulator.fullscreen = false;
            application_trigger_fullscreen(false);
        }
    }
}

void events_handle_emu_event(const SDL_Event* event)
{
    if (gui_in_use)
        return;

    switch (event->type)
    {
        case SDL_EVENT_MOUSE_MOTION:
        {
            if ((config_emulator.tilt_source == 1) && (event->motion.xrel != 0.0f || event->motion.yrel != 0.0f))
            {
                int sen_x = MAX(config_emulator.mouse_sensitivity_x, 1);
                int sen_y = MAX(config_emulator.mouse_sensitivity_y, 1);

                float relx = -event->motion.xrel * ((float)sen_x / 200.0f);
                float rely = -event->motion.yrel * ((float)sen_y / 200.0f);

                if (config_emulator.mouse_invert_x)
                    relx = -relx;
                if (config_emulator.mouse_invert_y)
                    rely = -rely;

                emu_set_accelerometer(relx, rely, false);
            }

            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        {
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP:
        {
            break;
        }
    }
}

void events_emu(void)
{
    if (input_updated || gui_in_use)
        return;
    input_updated = true;

    SDL_PumpEvents();

    for (int controller = 0; controller < GEARBOY_MAX_GAMEPADS; controller++)
    {
        Uint16 now = input_filter_opposing_directions(controller, input_build_state(controller));
        Uint16 before = input_last_state[controller];

        if (now != before)
            input_apply_state(controller, before, now);

        input_last_state[controller] = now;

        if (controller > 0)
            continue;

        if (config_emulator.tilt_source == 2)
        {
            SDL_Gamepad* sdl_controller = gamepad_controller[controller];
            if (IsValidPointer(sdl_controller) && SDL_GamepadHasSensor(sdl_controller, SDL_SENSOR_ACCEL))
            {
                if (!SDL_GamepadSensorEnabled(sdl_controller, SDL_SENSOR_ACCEL))
                    SDL_SetGamepadSensorEnabled(sdl_controller, SDL_SENSOR_ACCEL, true);

                float accel[3] = {};
                if (SDL_GetGamepadSensorData(sdl_controller, SDL_SENSOR_ACCEL, accel, 3))
                {
                    float gx = accel[0] / SDL_STANDARD_GRAVITY;
                    float gz = accel[2] / SDL_STANDARD_GRAVITY;

                    if (gx > -0.05f && gx < 0.05f)
                        gx = 0.0f;
                    if (gz > -0.05f && gz < 0.05f)
                        gz = 0.0f;

                    int sen_x = MAX(config_emulator.sensor_sensitivity_x, 1);
                    int sen_y = MAX(config_emulator.sensor_sensitivity_y, 1);

                    gx *= (float)sen_x / 5.0f;
                    gz *= (float)sen_y / 5.0f;

                    if (config_emulator.sensor_invert_x)
                        gx = -gx;
                    if (config_emulator.sensor_invert_y)
                        gz = -gz;

                    emu_set_accelerometer(gx, gz, true);
                }
            }
        }

        // Analog stick tilt
        if (config_emulator.tilt_source == 3)
        {
            SDL_Gamepad* sdl_controller = gamepad_controller[controller];
            if (IsValidPointer(sdl_controller))
            {
                Sint16 rawx = SDL_GetGamepadAxis(sdl_controller, (SDL_GamepadAxis)config_input.gamepad_x_axis);
                Sint16 rawy = SDL_GetGamepadAxis(sdl_controller, (SDL_GamepadAxis)config_input.gamepad_y_axis);
                float ax = (float)rawx / 32768.0f;
                float ay = (float)rawy / 32768.0f;
                int sen_x = MAX(config_emulator.analog_sensitivity_x, 1);
                int sen_y = MAX(config_emulator.analog_sensitivity_y, 1);
                ax *= -(float)sen_x / 8.0f;
                ay *= -(float)sen_y / 8.0f;
                if (config_emulator.analog_invert_x)
                    ax = -ax;
                if (config_emulator.analog_invert_y)
                    ay = -ay;
                emu_set_accelerometer(ax, ay, true);
            }
        }
    }
}

void events_sync_input(void)
{
    SDL_PumpEvents();

    static const Uint16 all_keys = Left_Key | Right_Key | Up_Key | Down_Key | A_Key | B_Key | Start_Key | Select_Key;

    for (int controller = 0; controller < GEARBOY_MAX_GAMEPADS; controller++)
    {
        Uint16 now = input_filter_opposing_directions(controller, input_build_state(controller));
        input_apply_state(controller, all_keys, 0);
        input_apply_state(controller, 0, now);
        input_last_state[controller] = now;
    }
}

void events_reset_input(void)
{
    input_updated = false;
}

bool events_input_updated(void)
{
    return input_updated;
}

static bool input_key_pressed(const bool* state, SDL_Scancode key)
{
    return key > SDL_SCANCODE_UNKNOWN && key < SDL_SCANCODE_COUNT && state[key] && !captured_keys[key];
}

static Uint16 input_build_state(int controller)
{
    if (controller < 0 || controller >= GEARBOY_MAX_GAMEPADS)
        return 0;

    SDL_Keymod mods = SDL_GetModState();
    if (!keyboard_captured && (mods & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT | SDL_KMOD_ALT | SDL_KMOD_GUI)))
        return 0;

    Uint16 ret = 0;

    if (controller == 0 && !keyboard_captured)
    {
        const bool* keyboard_state = SDL_GetKeyboardState(NULL);
        if (input_key_pressed(keyboard_state, config_input.key_left))
            ret |= Left_Key;
        if (input_key_pressed(keyboard_state, config_input.key_right))
            ret |= Right_Key;
        if (input_key_pressed(keyboard_state, config_input.key_up))
            ret |= Up_Key;
        if (input_key_pressed(keyboard_state, config_input.key_down))
            ret |= Down_Key;
        if (input_key_pressed(keyboard_state, config_input.key_a))
            ret |= A_Key;
        if (input_key_pressed(keyboard_state, config_input.key_b))
            ret |= B_Key;
        if (input_key_pressed(keyboard_state, config_input.key_start))
            ret |= Start_Key;
        if (input_key_pressed(keyboard_state, config_input.key_select))
            ret |= Select_Key;
    }

    SDL_Gamepad* sdl_controller = gamepad_controller[controller];

    if (IsValidPointer(sdl_controller) && config_input.gamepad)
    {
        if (gamepad_get_button(sdl_controller, config_input.gamepad_a))
            ret |= A_Key;
        if (gamepad_get_button(sdl_controller, config_input.gamepad_b))
            ret |= B_Key;
        if (gamepad_get_button(sdl_controller, config_input.gamepad_start))
            ret |= Start_Key;
        if (gamepad_get_button(sdl_controller, config_input.gamepad_select))
            ret |= Select_Key;

        // Use D-Pad (forced when analog tilt is active)
        if (config_input.gamepad_directional == 0 || config_input.gamepad_directional == 2 ||
            config_emulator.tilt_source == 3)
        {
            if (SDL_GetGamepadButton(sdl_controller, SDL_GAMEPAD_BUTTON_DPAD_LEFT))
                ret |= Left_Key;
            if (SDL_GetGamepadButton(sdl_controller, SDL_GAMEPAD_BUTTON_DPAD_RIGHT))
                ret |= Right_Key;
            if (SDL_GetGamepadButton(sdl_controller, SDL_GAMEPAD_BUTTON_DPAD_UP))
                ret |= Up_Key;
            if (SDL_GetGamepadButton(sdl_controller, SDL_GAMEPAD_BUTTON_DPAD_DOWN))
                ret |= Down_Key;
        }
        // Use analog sticks
        if ((config_input.gamepad_directional == 1 || config_input.gamepad_directional == 2) &&
            config_emulator.tilt_source != 3)
        {
            const int STICK_DEAD_ZONE = 8000;
            const int rawx = SDL_GetGamepadAxis(sdl_controller, (SDL_GamepadAxis)config_input.gamepad_x_axis);
            const int rawy = SDL_GetGamepadAxis(sdl_controller, (SDL_GamepadAxis)config_input.gamepad_y_axis);

            const int x = config_input.gamepad_invert_x_axis ? -rawx : rawx;
            const int y = config_input.gamepad_invert_y_axis ? -rawy : rawy;

            if (x < -STICK_DEAD_ZONE)
                ret |= Left_Key;
            else if (x > STICK_DEAD_ZONE)
                ret |= Right_Key;

            if (y < -STICK_DEAD_ZONE)
                ret |= Up_Key;
            else if (y > STICK_DEAD_ZONE)
                ret |= Down_Key;
        }
    }

    return ret;
}

static Uint16 input_filter_opposing_directions(int controller, Uint16 state)
{
    if (config_input.allow_up_down)
        return state;

    Uint16 previous = input_last_state[controller];

    if ((state & Up_Key) && (state & Down_Key))
    {
        if (previous & Up_Key)
            state = (Uint16)(state & ~Down_Key);
        else if (previous & Down_Key)
            state = (Uint16)(state & ~Up_Key);
        else
            state = (Uint16)(state & ~Down_Key);
    }

    if ((state & Left_Key) && (state & Right_Key))
    {
        if (previous & Left_Key)
            state = (Uint16)(state & ~Right_Key);
        else if (previous & Right_Key)
            state = (Uint16)(state & ~Left_Key);
        else
            state = (Uint16)(state & ~Right_Key);
    }

    return state;
}

static void input_apply_state(int controller, Uint16 before, Uint16 now)
{
    Uint16 pressed  = now & (Uint16)(~before);
    Uint16 released = before & (Uint16)(~now);

    if ((pressed | released) == 0)
        return;

    static const Uint16 keys[] = {
        Left_Key, Right_Key, Up_Key, Down_Key, A_Key, B_Key, Start_Key, Select_Key
    };

    for (unsigned i = 0; i < 8; i++)
    {
        Uint16 key = keys[i];
        if (pressed & key)  emu_key_pressed((Gameboy_Keys)key, controller);
        if (released & key) emu_key_released((Gameboy_Keys)key, controller);
    }
}

static bool events_check_hotkey(const SDL_Event* event, const config_Hotkey& hotkey, bool allow_repeat)
{
    if (event->type != SDL_EVENT_KEY_DOWN)
        return false;

    if (!allow_repeat && event->key.repeat != 0)
        return false;

    if (event->key.scancode != hotkey.key)
        return false;

    SDL_Keymod mods = event->key.mod;
    SDL_Keymod expected = hotkey.mod;

    SDL_Keymod mods_normalized = (SDL_Keymod)0;
    if (mods & (SDL_KMOD_LCTRL | SDL_KMOD_RCTRL)) mods_normalized = (SDL_Keymod)(mods_normalized | SDL_KMOD_CTRL);
    if (mods & (SDL_KMOD_LSHIFT | SDL_KMOD_RSHIFT)) mods_normalized = (SDL_Keymod)(mods_normalized | SDL_KMOD_SHIFT);
    if (mods & (SDL_KMOD_LALT | SDL_KMOD_RALT)) mods_normalized = (SDL_Keymod)(mods_normalized | SDL_KMOD_ALT);
    if (mods & (SDL_KMOD_LGUI | SDL_KMOD_RGUI)) mods_normalized = (SDL_Keymod)(mods_normalized | SDL_KMOD_GUI);

    SDL_Keymod expected_normalized = (SDL_Keymod)0;
    if (expected & (SDL_KMOD_LCTRL | SDL_KMOD_RCTRL | SDL_KMOD_CTRL)) expected_normalized = (SDL_Keymod)(expected_normalized | SDL_KMOD_CTRL);
    if (expected & (SDL_KMOD_LSHIFT | SDL_KMOD_RSHIFT | SDL_KMOD_SHIFT)) expected_normalized = (SDL_Keymod)(expected_normalized | SDL_KMOD_SHIFT);
    if (expected & (SDL_KMOD_LALT | SDL_KMOD_RALT | SDL_KMOD_ALT)) expected_normalized = (SDL_Keymod)(expected_normalized | SDL_KMOD_ALT);
    if (expected & (SDL_KMOD_LGUI | SDL_KMOD_RGUI | SDL_KMOD_GUI)) expected_normalized = (SDL_Keymod)(expected_normalized | SDL_KMOD_GUI);

    return mods_normalized == expected_normalized;
}

static bool events_match_hotkey_scancode(const SDL_Event* event, const config_Hotkey& hotkey)
{
    return event->key.scancode == hotkey.key;
}
