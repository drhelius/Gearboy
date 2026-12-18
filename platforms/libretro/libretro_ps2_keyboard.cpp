/*
 * Gearboy - Nintendo Game Boy Emulator
 * Copyright (C) 2012  Ignacio Sanchez
 * Copyright (C) 2026  Nolan Baker (Q*Bert Reynolds)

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
#include "../../src/common.h"
#include "../shared/ps2_keyboard_scancodes.h"
#include <cstring>

static const unsigned k_queue_size = 128;
static const unsigned k_key_bytes = 64;
static const unsigned k_key_offset = 9;
static const unsigned k_queue_offset = k_key_offset + k_key_bytes;
static const unsigned k_state_size = k_queue_offset + k_queue_size;

static_assert(RETROK_LAST <= k_key_bytes * 8, "Keyboard state is too small");

struct KeyboardInput
{
    bool pressed[RETROK_LAST];
    u8 bytes[k_queue_size];
    unsigned count;
    unsigned reserved;
};

static retro_environment_t environ_cb = NULL;
static GearboyCore* ps2_keyboard_core = NULL;
static GB_PS2KeyboardMode ps2_keyboard_mode = GB_PS2KeyboardMode_Auto;
static KeyboardInput keyboard = {};

static u16 map_key(unsigned keycode);
static unsigned sequence_size(const u8* codes, unsigned count);

static void RETRO_CALLCONV ps2_keyboard_event(bool down, unsigned keycode,
    uint32_t character, uint16_t modifiers)
{
    UNUSED(character);
    UNUSED(modifiers);

    if (!ps2_keyboard_core || keycode >= RETROK_LAST || keyboard.pressed[keycode] == down)
        return;

    u16 key = map_key(keycode);
    if (!key)
        return;

    u8 sequence[k_ps2_max_sequence];
    unsigned size = ps2_key_sequence(key, down, sequence);
    unsigned release_size = PS2Keyboard::ReleaseSize(key);
    unsigned reserve = down ? keyboard.reserved + release_size : keyboard.reserved - release_size;

    if (keyboard.count + size + reserve > k_queue_size)
        return;

    memcpy(keyboard.bytes + keyboard.count, sequence, size);
    keyboard.count += size;
    keyboard.reserved = reserve;
    keyboard.pressed[keycode] = down;
}

void libretro_ps2_keyboard_init(retro_environment_t environment_callback)
{
    environ_cb = environment_callback;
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
    struct retro_keyboard_callback callback = { ps2_keyboard_event };
    if (!environ_cb(RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK, &callback))
        return false;

    ps2_keyboard_core = core;
    libretro_ps2_keyboard_reset();
    return true;
}

void libretro_ps2_keyboard_unload()
{
    if (ps2_keyboard_core)
    {
        ps2_keyboard_core = NULL;
        struct retro_keyboard_callback callback = { NULL };
        environ_cb(RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK, &callback);
    }

    libretro_ps2_keyboard_reset();
}

void libretro_ps2_keyboard_reset()
{
    memset(&keyboard, 0, sizeof(keyboard));
}

void libretro_ps2_keyboard_update_input()
{
    unsigned sent = 0;
    while (sent < keyboard.count)
    {
        const u8* codes = keyboard.bytes + sent;
        unsigned size = sequence_size(codes, keyboard.count - sent);
        if (size > keyboard.count - sent || !ps2_keyboard_core->QueuePS2KeyboardScanCodes(codes, size))
            break;

        sent += size;
    }

    if (sent)
    {
        keyboard.count -= sent;
        memmove(keyboard.bytes, keyboard.bytes + sent, keyboard.count);
    }
}

size_t libretro_ps2_keyboard_get_state_size()
{
    size_t size = 0;
    if (!ps2_keyboard_core->SaveState(NULL, size))
        return 0;

    return size + k_state_size;
}

bool libretro_ps2_keyboard_save_state(void* data, size_t size)
{
    if (!data || size <= k_state_size)
        return false;

    u8* state = (u8*)data;
    size_t core_size = size - k_state_size;
    if (!ps2_keyboard_core->SaveState(state + k_state_size, core_size))
        return false;

    memset(state, 0, k_state_size);
    memcpy(state, "GBK1", 4);
    write_u32_le(state + 4, (u32)core_size);
    state[8] = (u8)keyboard.count;

    for (int i = 0; i < RETROK_LAST; i++)
    {
        if (keyboard.pressed[i])
            state[k_key_offset + i / 8] |= 1 << (i % 8);
    }

    memcpy(state + k_queue_offset, keyboard.bytes, keyboard.count);

    size_t used = k_state_size + core_size;
    if (used < size)
        memset(state + used, 0, size - used);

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

        libretro_ps2_keyboard_reset();
        for (int i = PS2Keyboard::k_max_held_keys - 1; i >= 0; i--)
        {
            u16 key = ps2_keyboard_core->GetPS2KeyboardHeldKey(i);
            if (!key)
                continue;

            u8 sequence[k_ps2_max_sequence];
            unsigned count = ps2_key_sequence(key, false, sequence);
            ps2_keyboard_core->QueuePS2KeyboardScanCodes(sequence, count, key, false);
        }

        return true;
    }

    if (size <= k_state_size || state[8] > k_queue_size)
        return false;

    u32 core_size = read_u32_le(state + 4);
    if (core_size > size - k_state_size)
        return false;

    KeyboardInput restored = {};
    restored.count = state[8];
    memcpy(restored.bytes, state + k_queue_offset, restored.count);

    unsigned offset = 0;
    while (offset < restored.count)
        offset += sequence_size(restored.bytes + offset, restored.count - offset);

    if (offset != restored.count)
        return false;

    for (int i = 0; i < RETROK_LAST; i++)
    {
        if (!(state[k_key_offset + i / 8] & (1 << (i % 8))))
            continue;

        u16 key = map_key(i);
        if (!key)
            return false;

        restored.pressed[i] = true;
        restored.reserved += PS2Keyboard::ReleaseSize(key);
    }

    if (restored.count + restored.reserved > k_queue_size)
        return false;

    if (!ps2_keyboard_core->LoadState(state + k_state_size, core_size))
        return false;

    keyboard = restored;
    return true;
}

static u16 map_key(unsigned keycode)
{
    if (keycode >= RETROK_a && keycode <= RETROK_z)
        return k_ps2_letters[keycode - RETROK_a];

    if (keycode >= RETROK_0 && keycode <= RETROK_9)
        return k_ps2_digits[keycode - RETROK_0];

    if (keycode >= RETROK_F1 && keycode <= RETROK_F12)
        return k_ps2_function_keys[keycode - RETROK_F1];

    if (keycode >= RETROK_KP0 && keycode <= RETROK_KP9)
        return k_ps2_keypad_digits[keycode - RETROK_KP0];

    switch (keycode)
    {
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
        case RETROK_PRINT: return PS2_SCANCODE_PRINTSCREEN;
        case RETROK_PAUSE: return PS2_SCANCODE_PAUSE;
        case RETROK_CAPSLOCK: return PS2_SCANCODE_CAPSLOCK;
        case RETROK_SCROLLOCK: return PS2_SCANCODE_SCROLLLOCK;
        case RETROK_NUMLOCK: return PS2_SCANCODE_NUMLOCK;
        case RETROK_UP: return PS2_SCANCODE_UP;
        case RETROK_DOWN: return PS2_SCANCODE_DOWN;
        case RETROK_LEFT: return PS2_SCANCODE_LEFT;
        case RETROK_RIGHT: return PS2_SCANCODE_RIGHT;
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

static unsigned sequence_size(const u8* codes, unsigned count)
{
    if (codes[0] == 0xE1)
        return sizeof(k_ps2_pause);
    if (codes[0] == 0xF0)
        return 2;
    if (codes[0] != 0xE0)
        return 1;
    if (count < 2)
        return 2;
    if (codes[1] == 0x12)
        return sizeof(k_ps2_print_down);
    if (codes[1] != 0xF0)
        return 2;

    return count >= 3 && codes[2] == 0x7C ? sizeof(k_ps2_print_up) : 3;
}
