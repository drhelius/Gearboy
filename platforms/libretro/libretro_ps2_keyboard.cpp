/*
 * Gearboy - Nintendo Game Boy Emulator
 * Copyright (C) 2012  Ignacio Sanchez
 * Copyright (C) 2026  Nolan Baker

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

#include "libretro_ps2_keyboard.h"
#include "../../src/GearboyCore.h"
#include "../shared/ps2_keyboard_scancodes.h"
#include <cstring>

static retro_environment_t environ_cb = NULL;
static GearboyCore* ps2_keyboard_core = NULL;
static GB_PS2KeyboardMode ps2_keyboard_mode = GB_PS2KeyboardMode_Auto;
static LibretroPS2Keyboard ps2_keyboard;

static void RETRO_CALLCONV ps2_keyboard_event(bool down, unsigned keycode,
    uint32_t character, uint16_t modifiers)
{
    (void)character;
    (void)modifiers;
    if (ps2_keyboard_core && ps2_keyboard_core->IsPS2KeyboardEnabled())
        ps2_keyboard.KeyEvent(down, keycode);
}

void libretro_ps2_keyboard_init(retro_environment_t environment_callback)
{
    environ_cb = environment_callback;
    struct retro_keyboard_callback ps2_keyboard_callback = { ps2_keyboard_event };
    environ_cb(RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK, &ps2_keyboard_callback);
}

void libretro_ps2_keyboard_check_variables()
{
    struct retro_variable variable = { "gearboy_ps2_keyboard", NULL };
    const char* mode_value = environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &variable) ? variable.value : NULL;
    ps2_keyboard_mode = GB_PS2KeyboardMode_Auto;

    if (mode_value && strcmp(mode_value, "Disabled") == 0)
        ps2_keyboard_mode = GB_PS2KeyboardMode_Disabled;
    else if (mode_value && strcmp(mode_value, "Enabled") == 0)
        ps2_keyboard_mode = GB_PS2KeyboardMode_Enabled;
}

GB_PS2KeyboardMode libretro_ps2_keyboard_get_mode()
{
    return ps2_keyboard_mode;
}

bool libretro_ps2_keyboard_load(GearboyCore* core)
{
    ps2_keyboard_core = core;
    ps2_keyboard.Reset();
    return core && core->IsPS2KeyboardEnabled();
}

void libretro_ps2_keyboard_unload()
{
    ps2_keyboard_core = NULL;
    ps2_keyboard.Reset();
}

void libretro_ps2_keyboard_reset()
{
    ps2_keyboard.Reset();
}

void libretro_ps2_keyboard_update_input()
{
    if (ps2_keyboard_core && ps2_keyboard_core->IsPS2KeyboardEnabled())
        ps2_keyboard.UpdateInput(ps2_keyboard_core);
    else
        ps2_keyboard.Reset();
}

size_t libretro_ps2_keyboard_get_state_size()
{
    size_t size = 0;
    if (!ps2_keyboard_core->SaveState(NULL, size))
        return 0;

    return size + LibretroPS2Keyboard::k_state_size;
}

bool libretro_ps2_keyboard_save_state(void* data, size_t size)
{
    if (!data || size <= LibretroPS2Keyboard::k_state_size)
        return false;

    u8* state = (u8*)data;
    size_t capacity = size - LibretroPS2Keyboard::k_state_size;
    size_t core_size = capacity;
    if (!ps2_keyboard_core->SaveState(state + LibretroPS2Keyboard::k_state_size, core_size))
        return false;

    memcpy(state, "GBK1", 4);
    for (int i = 0; i < 4; i++)
        state[4 + i] = (u8)(core_size >> (i * 8));

    ps2_keyboard.SaveState(state + 8);
    if (core_size < capacity)
        memset(state + LibretroPS2Keyboard::k_state_size + core_size, 0, capacity - core_size);

    return true;
}

bool libretro_ps2_keyboard_load_state(const void* data, size_t size)
{
    if (!data || size < 4)
        return false;

    const u8* state = (const u8*)data;
    if (memcmp(state, "GBK1", 4) != 0)
    {
        if (!ps2_keyboard_core->LoadState(state, size))
            return false;

        ps2_keyboard.Reset();
        return true;
    }

    if (size <= LibretroPS2Keyboard::k_state_size)
        return false;

    u32 core_size = 0;
    for (int i = 0; i < 4; i++)
        core_size |= (u32)state[4 + i] << (i * 8);

    LibretroPS2Keyboard keyboard;
    if (core_size > size - LibretroPS2Keyboard::k_state_size || !keyboard.LoadState(state + 8))
        return false;

    if (!ps2_keyboard_core->LoadState(state + LibretroPS2Keyboard::k_state_size, core_size))
        return false;

    ps2_keyboard = keyboard;
    return true;
}

static uint8_t map_key(unsigned scancode)
{
    switch (scancode)
    {
        case RETROK_a: return PS2_SCANCODE_A;
        case RETROK_b: return PS2_SCANCODE_B;
        case RETROK_c: return PS2_SCANCODE_C;
        case RETROK_d: return PS2_SCANCODE_D;
        case RETROK_e: return PS2_SCANCODE_E;
        case RETROK_f: return PS2_SCANCODE_F;
        case RETROK_g: return PS2_SCANCODE_G;
        case RETROK_h: return PS2_SCANCODE_H;
        case RETROK_i: return PS2_SCANCODE_I;
        case RETROK_j: return PS2_SCANCODE_J;
        case RETROK_k: return PS2_SCANCODE_K;
        case RETROK_l: return PS2_SCANCODE_L;
        case RETROK_m: return PS2_SCANCODE_M;
        case RETROK_n: return PS2_SCANCODE_N;
        case RETROK_o: return PS2_SCANCODE_O;
        case RETROK_p: return PS2_SCANCODE_P;
        case RETROK_q: return PS2_SCANCODE_Q;
        case RETROK_r: return PS2_SCANCODE_R;
        case RETROK_s: return PS2_SCANCODE_S;
        case RETROK_t: return PS2_SCANCODE_T;
        case RETROK_u: return PS2_SCANCODE_U;
        case RETROK_v: return PS2_SCANCODE_V;
        case RETROK_w: return PS2_SCANCODE_W;
        case RETROK_x: return PS2_SCANCODE_X;
        case RETROK_y: return PS2_SCANCODE_Y;
        case RETROK_z: return PS2_SCANCODE_Z;
        case RETROK_1: return PS2_SCANCODE_1;
        case RETROK_2: return PS2_SCANCODE_2;
        case RETROK_3: return PS2_SCANCODE_3;
        case RETROK_4: return PS2_SCANCODE_4;
        case RETROK_5: return PS2_SCANCODE_5;
        case RETROK_6: return PS2_SCANCODE_6;
        case RETROK_7: return PS2_SCANCODE_7;
        case RETROK_8: return PS2_SCANCODE_8;
        case RETROK_9: return PS2_SCANCODE_9;
        case RETROK_0: return PS2_SCANCODE_0;
        case RETROK_ESCAPE: return PS2_SCANCODE_ESCAPE;
        case RETROK_BACKQUOTE: return PS2_SCANCODE_GRAVE;
        case RETROK_MINUS: return PS2_SCANCODE_MINUS;
        case RETROK_EQUALS: return PS2_SCANCODE_EQUALS;
        case RETROK_BACKSPACE: return PS2_SCANCODE_BACKSPACE;
        case RETROK_TAB: return PS2_SCANCODE_TAB;
        case RETROK_LEFTBRACKET: return PS2_SCANCODE_LEFTBRACKET;
        case RETROK_RIGHTBRACKET: return PS2_SCANCODE_RIGHTBRACKET;
        case RETROK_BACKSLASH: return PS2_SCANCODE_BACKSLASH;
        case RETROK_OEM_102: return PS2_SCANCODE_NONUSBACKSLASH;
        case RETROK_SEMICOLON: return PS2_SCANCODE_SEMICOLON;
        case RETROK_QUOTE: return PS2_SCANCODE_APOSTROPHE;
        case RETROK_RETURN: return PS2_SCANCODE_RETURN;
        case RETROK_LSHIFT: return PS2_SCANCODE_LSHIFT;
        case RETROK_RSHIFT: return PS2_SCANCODE_RSHIFT;
        case RETROK_LCTRL: return PS2_SCANCODE_LCTRL;
        case RETROK_LALT: return PS2_SCANCODE_LALT;
        case RETROK_SPACE: return PS2_SCANCODE_SPACE;
        case RETROK_COMMA: return PS2_SCANCODE_COMMA;
        case RETROK_PERIOD: return PS2_SCANCODE_PERIOD;
        case RETROK_SLASH: return PS2_SCANCODE_SLASH;
        case RETROK_F1: return PS2_SCANCODE_F1;
        case RETROK_F2: return PS2_SCANCODE_F2;
        case RETROK_F3: return PS2_SCANCODE_F3;
        case RETROK_F4: return PS2_SCANCODE_F4;
        case RETROK_F5: return PS2_SCANCODE_F5;
        case RETROK_F6: return PS2_SCANCODE_F6;
        case RETROK_F7: return PS2_SCANCODE_F7;
        case RETROK_F8: return PS2_SCANCODE_F8;
        case RETROK_F9: return PS2_SCANCODE_F9;
        case RETROK_F10: return PS2_SCANCODE_F10;
        case RETROK_F11: return PS2_SCANCODE_F11;
        case RETROK_F12: return PS2_SCANCODE_F12;
        case RETROK_CAPSLOCK: return PS2_SCANCODE_CAPSLOCK;
        case RETROK_SCROLLOCK: return PS2_SCANCODE_SCROLLLOCK;
        case RETROK_NUMLOCK: return PS2_SCANCODE_NUMLOCK;
        case RETROK_UP: return PS2_SCANCODE_UP;
        case RETROK_DOWN: return PS2_SCANCODE_DOWN;
        case RETROK_LEFT: return PS2_SCANCODE_LEFT;
        case RETROK_RIGHT: return PS2_SCANCODE_RIGHT;
        case RETROK_KP0: return PS2_SCANCODE_KP_0;
        case RETROK_KP1: return PS2_SCANCODE_KP_1;
        case RETROK_KP2: return PS2_SCANCODE_KP_2;
        case RETROK_KP3: return PS2_SCANCODE_KP_3;
        case RETROK_KP4: return PS2_SCANCODE_KP_4;
        case RETROK_KP5: return PS2_SCANCODE_KP_5;
        case RETROK_KP6: return PS2_SCANCODE_KP_6;
        case RETROK_KP7: return PS2_SCANCODE_KP_7;
        case RETROK_KP8: return PS2_SCANCODE_KP_8;
        case RETROK_KP9: return PS2_SCANCODE_KP_9;
        case RETROK_KP_PERIOD: return PS2_SCANCODE_KP_PERIOD;
        case RETROK_KP_DIVIDE: return PS2_SCANCODE_KP_DIVIDE;
        case RETROK_KP_MULTIPLY: return PS2_SCANCODE_KP_MULTIPLY;
        case RETROK_KP_MINUS: return PS2_SCANCODE_KP_MINUS;
        case RETROK_KP_PLUS: return PS2_SCANCODE_KP_PLUS;
        case RETROK_KP_ENTER: return PS2_SCANCODE_KP_ENTER;
        case RETROK_INSERT: return PS2_SCANCODE_INSERT;
        case RETROK_DELETE: return PS2_SCANCODE_DELETE;
        case RETROK_HOME: return PS2_SCANCODE_HOME;
        case RETROK_END: return PS2_SCANCODE_END;
        case RETROK_PAGEUP: return PS2_SCANCODE_PAGEUP;
        case RETROK_PAGEDOWN: return PS2_SCANCODE_PAGEDOWN;
        case RETROK_RCTRL: return PS2_SCANCODE_RCTRL;
        case RETROK_RALT: return PS2_SCANCODE_RALT;
        case RETROK_LMETA:
        case RETROK_LSUPER: return PS2_SCANCODE_LGUI;
        case RETROK_RMETA:
        case RETROK_RSUPER: return PS2_SCANCODE_RGUI;
        case RETROK_MENU: return PS2_SCANCODE_APPLICATION;
        default: return PS2_SCANCODE_UNKNOWN;
    }
}

static bool is_extended(unsigned scancode)
{
    switch (scancode)
    {
        case RETROK_UP:
        case RETROK_DOWN:
        case RETROK_LEFT:
        case RETROK_RIGHT:
        case RETROK_KP_DIVIDE:
        case RETROK_KP_ENTER:
        case RETROK_INSERT:
        case RETROK_DELETE:
        case RETROK_HOME:
        case RETROK_END:
        case RETROK_PAGEUP:
        case RETROK_PAGEDOWN:
        case RETROK_RCTRL:
        case RETROK_RALT:
        case RETROK_LMETA:
        case RETROK_LSUPER:
        case RETROK_RMETA:
        case RETROK_RSUPER:
        case RETROK_MENU:
            return true;
        default:
            return false;
    }
}

void LibretroPS2Keyboard::Reset()
{
    memset(pressed, 0, sizeof(pressed));
    memset(bytes, 0, sizeof(bytes));
    count = 0;
}

bool LibretroPS2Keyboard::Queue(const u8* sequence, unsigned size)
{
    if (size > k_queue_size - count)
        return false;

    memcpy(bytes + count, sequence, size);
    count += size;
    return true;
}

void LibretroPS2Keyboard::UpdateInput(GearboyCore* core)
{
    unsigned sent = 0;
    while (sent < count && core->QueuePS2KeyboardScanCode(bytes[sent]))
        sent++;

    if (sent)
    {
        count -= sent;
        memmove(bytes, bytes + sent, count);
    }
}

void LibretroPS2Keyboard::SaveState(u8* state) const
{
    static_assert(RETROK_LAST <= k_key_bytes * 8, "Keyboard state is too small");
    memset(state, 0, 1 + k_key_bytes + k_queue_size);
    state[0] = (u8)count;
    for (int i = 0; i < RETROK_LAST; i++)
    {
        if (pressed[i])
            state[1 + i / 8] |= 1 << (i % 8);
    }

    memcpy(state + 1 + k_key_bytes, bytes, count);
}

bool LibretroPS2Keyboard::LoadState(const u8* state)
{
    if (state[0] > k_queue_size)
        return false;

    count = state[0];
    for (int i = 0; i < RETROK_LAST; i++)
        pressed[i] = (state[1 + i / 8] & (1 << (i % 8))) != 0;

    memcpy(bytes, state + 1 + k_key_bytes, count);
    return true;
}

void LibretroPS2Keyboard::KeyEvent(bool down, unsigned keycode)
{
    if (keycode == RETROK_UNKNOWN || keycode >= RETROK_LAST || pressed[keycode] == down)
        return;

    // Print Screen and Pause have special Set 2 sequences.
    if (keycode == RETROK_PRINT || keycode == RETROK_PAUSE)
    {
        static const uint8_t print_down[] = { PS2_SCANCODE_EXTENDED, PS2_SCANCODE_LSHIFT, PS2_SCANCODE_EXTENDED, PS2_SCANCODE_PRINTSCREEN };
        static const uint8_t print_up[] = { PS2_SCANCODE_EXTENDED, PS2_SCANCODE_BREAK, PS2_SCANCODE_PRINTSCREEN, PS2_SCANCODE_EXTENDED, PS2_SCANCODE_BREAK, PS2_SCANCODE_LSHIFT };
        static const uint8_t pause[] = { PS2_SCANCODE_PAUSE_PREFIX, PS2_SCANCODE_LCTRL, PS2_SCANCODE_NUMLOCK, PS2_SCANCODE_PAUSE_PREFIX, PS2_SCANCODE_BREAK, PS2_SCANCODE_LCTRL, PS2_SCANCODE_BREAK, PS2_SCANCODE_NUMLOCK };
        if (keycode == RETROK_PRINT)
        {
            const uint8_t* sequence = down ? print_down : print_up;
            const unsigned size = down ? sizeof(print_down) : sizeof(print_up);
            if (!Queue(sequence, size))
                return;
        }
        else if (down && !Queue(pause, sizeof(pause)))
            return;

        pressed[keycode] = down;
        return;
    }

    const uint8_t code = map_key(keycode);
    if (!code)
        return;

    u8 sequence[3];
    unsigned size = 0;
    if (is_extended(keycode))
        sequence[size++] = PS2_SCANCODE_EXTENDED;
    if (!down)
        sequence[size++] = PS2_SCANCODE_BREAK;
    sequence[size++] = code;

    if (Queue(sequence, size))
        pressed[keycode] = down;
}
