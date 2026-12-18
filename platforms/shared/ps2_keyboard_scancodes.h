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

#ifndef PS2_KEYBOARD_SCANCODES_H
#define PS2_KEYBOARD_SCANCODES_H

#include "../../src/definitions.h"
#include <cstring>

enum PS2_ScanCode
{
    PS2_SCANCODE_UNKNOWN = 0x00,
    PS2_SCANCODE_ESCAPE = 0x76,
    PS2_SCANCODE_GRAVE = 0x0E,
    PS2_SCANCODE_MINUS = 0x4E,
    PS2_SCANCODE_EQUALS = 0x55,
    PS2_SCANCODE_BACKSPACE = 0x66,
    PS2_SCANCODE_TAB = 0x0D,
    PS2_SCANCODE_LEFTBRACKET = 0x54,
    PS2_SCANCODE_RIGHTBRACKET = 0x5B,
    PS2_SCANCODE_BACKSLASH = 0x5D,
    PS2_SCANCODE_SEMICOLON = 0x4C,
    PS2_SCANCODE_APOSTROPHE = 0x52,
    PS2_SCANCODE_RETURN = 0x5A,
    PS2_SCANCODE_LSHIFT = 0x12,
    PS2_SCANCODE_RSHIFT = 0x59,
    PS2_SCANCODE_LCTRL = 0x14,
    PS2_SCANCODE_LALT = 0x11,
    PS2_SCANCODE_SPACE = 0x29,
    PS2_SCANCODE_COMMA = 0x41,
    PS2_SCANCODE_PERIOD = 0x49,
    PS2_SCANCODE_SLASH = 0x4A,
    PS2_SCANCODE_CAPSLOCK = 0x58,
    PS2_SCANCODE_SCROLLLOCK = 0x7E,
    PS2_SCANCODE_NUMLOCK = 0x77,
    PS2_SCANCODE_UP = 0xE075,
    PS2_SCANCODE_DOWN = 0xE072,
    PS2_SCANCODE_LEFT = 0xE06B,
    PS2_SCANCODE_RIGHT = 0xE074,
    PS2_SCANCODE_KP_PERIOD = 0x71,
    PS2_SCANCODE_KP_DIVIDE = 0xE04A,
    PS2_SCANCODE_KP_MULTIPLY = 0x7C,
    PS2_SCANCODE_KP_MINUS = 0x7B,
    PS2_SCANCODE_KP_PLUS = 0x79,
    PS2_SCANCODE_KP_ENTER = 0xE05A,
    PS2_SCANCODE_INSERT = 0xE070,
    PS2_SCANCODE_DELETE = 0xE071,
    PS2_SCANCODE_HOME = 0xE06C,
    PS2_SCANCODE_END = 0xE069,
    PS2_SCANCODE_PAGEUP = 0xE07D,
    PS2_SCANCODE_PAGEDOWN = 0xE07A,
    PS2_SCANCODE_RCTRL = 0xE014,
    PS2_SCANCODE_RALT = 0xE011,
    PS2_SCANCODE_LGUI = 0xE01F,
    PS2_SCANCODE_RGUI = 0xE027,
    PS2_SCANCODE_APPLICATION = 0xE02F,
    PS2_SCANCODE_NONUSBACKSLASH = 0x61,
    PS2_SCANCODE_PRINTSCREEN = 0xE07C,
    PS2_SCANCODE_PAUSE = 0xE114
};

static const u8 k_ps2_letters[] =
{
    0x1C, 0x32, 0x21, 0x23, 0x24, 0x2B, 0x34, 0x33, 0x43, 0x3B, 0x42, 0x4B, 0x3A,
    0x31, 0x44, 0x4D, 0x15, 0x2D, 0x1B, 0x2C, 0x3C, 0x2A, 0x1D, 0x22, 0x35, 0x1A
};

static const u8 k_ps2_digits[] =
{
    0x45, 0x16, 0x1E, 0x26, 0x25, 0x2E, 0x36, 0x3D, 0x3E, 0x46
};

static const u8 k_ps2_function_keys[] =
{
    0x05, 0x06, 0x04, 0x0C, 0x03, 0x0B, 0x83, 0x0A, 0x01, 0x09, 0x78, 0x07
};

static const u8 k_ps2_keypad_digits[] =
{
    0x70, 0x69, 0x72, 0x7A, 0x6B, 0x73, 0x74, 0x6C, 0x75, 0x7D
};

static const u8 k_ps2_pause[] = { 0xE1, 0x14, 0x77, 0xE1, 0xF0, 0x14, 0xF0, 0x77 };
static const u8 k_ps2_print_down[] = { 0xE0, 0x12, 0xE0, 0x7C };
static const u8 k_ps2_print_up[] = { 0xE0, 0xF0, 0x7C, 0xE0, 0xF0, 0x12 };
static const unsigned k_ps2_max_sequence = sizeof(k_ps2_pause);

static inline unsigned ps2_release_size(u16 key)
{
    if (key == PS2_SCANCODE_PAUSE)
        return 0;
    if (key == PS2_SCANCODE_PRINTSCREEN)
        return sizeof(k_ps2_print_up);

    return key > 0xFF ? 3 : 2;
}

static inline unsigned ps2_key_sequence(u16 key, bool down, u8* sequence)
{
    if (key == PS2_SCANCODE_UNKNOWN)
        return 0;

    if (key == PS2_SCANCODE_PAUSE)
    {
        if (!down)
            return 0;

        memcpy(sequence, k_ps2_pause, sizeof(k_ps2_pause));
        return sizeof(k_ps2_pause);
    }

    if (key == PS2_SCANCODE_PRINTSCREEN)
    {
        unsigned size = down ? sizeof(k_ps2_print_down) : sizeof(k_ps2_print_up);
        memcpy(sequence, down ? k_ps2_print_down : k_ps2_print_up, size);
        return size;
    }

    unsigned size = 0;
    if (key > 0xFF)
        sequence[size++] = 0xE0;
    if (!down)
        sequence[size++] = 0xF0;
    sequence[size++] = (u8)key;
    return size;
}

#endif /* PS2_KEYBOARD_SCANCODES_H */
