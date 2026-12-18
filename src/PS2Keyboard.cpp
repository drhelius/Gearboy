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
#include <istream>
#include <ostream>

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

bool PS2Keyboard::QueueScanCodes(const u8* codes, unsigned count, unsigned reserve)
{
    unsigned available = (m_queue_head + k_queue_size - m_queue_tail - 1) % k_queue_size;
    if (!codes || !count || count > available || reserve > available - count)
        return false;

    for (unsigned i = 0; i < count; i++)
    {
        m_queue[m_queue_tail] = codes[i];
        m_queue_tail = (m_queue_tail + 1) % k_queue_size;
    }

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

void PS2Keyboard::SaveState(std::ostream& stream) const
{
    u8 state[k_state_size] = {};
    state[0] = (m_queue_tail + k_queue_size - m_queue_head) % k_queue_size;

    for (int i = 0; i < state[0]; i++)
        state[i + 1] = m_queue[(m_queue_head + i) % k_queue_size];

    state[k_queue_size] = (u8)m_frame;
    state[k_queue_size + 1] = (u8)(m_frame >> 8);

    for (int i = 0; i < 8; i++)
        state[k_queue_size + 2 + i] = (u8)(m_next_clock >> (i * 8));

    stream.write((const char*)state, sizeof(state));
}

bool PS2Keyboard::LoadState(std::istream& stream, u64 cycle)
{
    u8 state[k_state_size] = {};
    stream.read((char*)state, sizeof(state));

    if (!stream.good() || state[0] >= k_queue_size)
        return false;

    u16 frame = state[k_queue_size] | (state[k_queue_size + 1] << 8);
    if (frame > 0x7FF || (frame & 0x401) == 0x401)
        return false;

    u64 next_clock = 0;
    for (int i = 0; i < 8; i++)
        next_clock |= (u64)state[k_queue_size + 2 + i] << (i * 8);

    if (next_clock > cycle && next_clock - cycle > (frame ? k_bit_cycles : k_interframe_cycles))
        return false;

    if (frame && next_clock < k_bit_cycles)
        return false;

    m_queue_head = 0;
    m_queue_tail = state[0];
    memcpy(m_queue, state + 1, m_queue_tail);
    m_frame = frame;
    m_next_clock = next_clock;
    return true;
}
