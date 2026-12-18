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

#include "PS2Keyboard.h"
#include <cstring>

PS2Keyboard::PS2Keyboard()
{
    Reset();
}

void PS2Keyboard::Reset()
{
    m_queue_head = 0;
    m_queue_tail = 0;
    m_frame = 0;
    m_next_clock = 0;
    memset(m_queue, 0, sizeof(m_queue));
}

bool PS2Keyboard::QueueScanCode(u8 scan_code)
{
    u8 next_tail = (m_queue_tail + 1) % k_queue_size;
    if (next_tail == m_queue_head)
        return false;

    m_queue[m_queue_tail] = scan_code;
    m_queue_tail = next_tail;
    return true;
}

void PS2Keyboard::ShiftFrame()
{
    m_frame >>= 1;
    m_next_clock += m_frame ? k_bit_cycles : k_interframe_cycles;
}

void PS2Keyboard::StateCallback(u64 cycle, u8 sb, u8 sc, GB_SerialEvent event, void* user_data)
{
    UNUSED(sb);

    if (event != GB_SerialEvent_ControlWrite || (sc & 0x81) != 0x80)
        return;

    PS2Keyboard* keyboard = (PS2Keyboard*)user_data;
    while (keyboard->m_frame && keyboard->m_next_clock < cycle)
        keyboard->ShiftFrame();
}

bool PS2Keyboard::PollCallback(u64 cycle, GB_LinkCableTransfer* transfer, void* user_data)
{
    PS2Keyboard* keyboard = (PS2Keyboard*)user_data;
    if (cycle < keyboard->m_next_clock)
        return false;

    if (!keyboard->m_frame)
    {
        if (keyboard->m_queue_head == keyboard->m_queue_tail)
            return false;

        u8 scan_code = keyboard->m_queue[keyboard->m_queue_head];
        keyboard->m_queue_head = (keyboard->m_queue_head + 1) % k_queue_size;

        u8 parity = 1;
        for (int bit = 0; bit < 8; bit++)
            parity ^= (scan_code >> bit) & 1;

        keyboard->m_frame = (1 << 10) | (parity << 9) | (scan_code << 1);
        keyboard->m_next_clock = cycle + k_bit_cycles;
        return false;
    }

    transfer->incoming_byte = keyboard->m_frame & 1;
    transfer->first_shift_cycle = keyboard->m_next_clock;
    transfer->request_cycle = keyboard->m_next_clock - k_bit_cycles;
    transfer->bit_cycles = k_bit_cycles;
    keyboard->ShiftFrame();
    return true;
}
