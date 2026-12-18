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

#include "PS2Keyboard.h"
#include "common.h"
#include <cstring>
#include <istream>
#include <ostream>

PS2Keyboard::PS2Keyboard()
{
    Reset();
}

void PS2Keyboard::Reset()
{
    m_iQueueHead = 0;
    m_iQueueTail = 0;
    m_iHeldCount = 0;
    m_iReserved = 0;
    m_iFrame = 0;
    m_iNextClock = 0;
    memset(m_Queue, 0, sizeof(m_Queue));
}

unsigned PS2Keyboard::QueueSize() const
{
    return (m_iQueueTail + k_queue_size - m_iQueueHead) % k_queue_size;
}

u16 PS2Keyboard::GetHeldKey(unsigned index) const
{
    return index < m_iHeldCount ? m_HeldKeys[index] : 0;
}

int PS2Keyboard::FindHeldKey(u16 key) const
{
    for (unsigned i = 0; i < m_iHeldCount; i++)
    {
        if (m_HeldKeys[i] == key)
            return (int)i;
    }

    return -1;
}

unsigned PS2Keyboard::ReleaseSize(u16 key)
{
    if (!key || key == k_pause)
        return 0;

    if (key == k_print_screen)
        return 6;

    return key > 0xFF ? 3 : 2;
}

bool PS2Keyboard::QueueScanCodes(const u8* codes, unsigned count, u16 key, bool down)
{
    unsigned available = k_queue_size - 1 - QueueSize();

    if (!codes || !count || count > available)
        return false;

    unsigned release_size = ReleaseSize(key);
    if (release_size)
    {
        int index = FindHeldKey(key);
        if (down)
        {
            if (index >= 0 || m_iHeldCount >= k_max_held_keys || m_iReserved + release_size > available - count)
                return false;

            m_HeldKeys[m_iHeldCount++] = key;
            m_iReserved += release_size;
        }
        else
        {
            if (index < 0 || count != release_size)
                return false;

            m_HeldKeys[index] = m_HeldKeys[--m_iHeldCount];
            m_iReserved -= release_size;
        }
    }
    else if (m_iReserved > available - count)
        return false;

    for (unsigned i = 0; i < count; i++)
    {
        m_Queue[m_iQueueTail] = codes[i];
        m_iQueueTail = (m_iQueueTail + 1) % k_queue_size;
    }

    return true;
}

void PS2Keyboard::StartFrame(u64 cycle)
{
    u8 scan_code = m_Queue[m_iQueueHead];
    m_iQueueHead = (m_iQueueHead + 1) % k_queue_size;

    u8 parity = 1;
    for (int bit = 0; bit < 8; bit++)
        parity ^= (scan_code >> bit) & 1;

    m_iFrame = k_stop_bit | (parity << 9) | (scan_code << 1);
    m_iNextClock = cycle + k_bit_cycles;
}

void PS2Keyboard::ShiftFrame()
{
    m_iFrame >>= 1;
    m_iNextClock += m_iFrame ? k_bit_cycles : k_interframe_cycles;
}

void PS2Keyboard::StateCallback(u64 cycle, u8 sb, u8 sc, GB_SerialEvent event, void* user_data)
{
    UNUSED(sb);

    if (event != GB_SerialEvent_ControlWrite || (sc & 0x81) != 0x80)
        return;

    PS2Keyboard* pKeyboard = (PS2Keyboard*)user_data;

    while (pKeyboard->m_iFrame && pKeyboard->m_iNextClock < cycle)
        pKeyboard->ShiftFrame();
}

bool PS2Keyboard::PollCallback(u64 cycle, GB_LinkCableTransfer* transfer, void* user_data)
{
    PS2Keyboard* pKeyboard = (PS2Keyboard*)user_data;

    if (cycle < pKeyboard->m_iNextClock)
        return false;

    if (!pKeyboard->m_iFrame)
    {
        if (pKeyboard->m_iQueueHead != pKeyboard->m_iQueueTail)
            pKeyboard->StartFrame(cycle);

        return false;
    }

    transfer->incoming_byte = pKeyboard->m_iFrame & 1;
    transfer->first_shift_cycle = pKeyboard->m_iNextClock;
    transfer->request_cycle = pKeyboard->m_iNextClock - k_bit_cycles;
    transfer->bit_cycles = k_bit_cycles;

    pKeyboard->ShiftFrame();
    return true;
}

void PS2Keyboard::SaveState(std::ostream& stream) const
{
    u8 state[k_state_size] = {};
    state[0] = (u8)QueueSize();

    for (int i = 0; i < state[0]; i++)
        state[i + 1] = m_Queue[(m_iQueueHead + i) % k_queue_size];

    for (unsigned i = 0; i < m_iHeldCount; i++)
        write_u16_le(state + k_queue_size - 2 * (i + 1), m_HeldKeys[i]);

    write_u16_le(state + k_queue_size, m_iFrame);
    write_u32_le(state + k_queue_size + 2, (u32)m_iNextClock);
    write_u32_le(state + k_queue_size + 6, (u32)(m_iNextClock >> 32));

    stream.write((const char*)state, sizeof(state));
}

bool PS2Keyboard::LoadState(std::istream& stream, u64 cycle)
{
    u8 state[k_state_size] = {};
    stream.read((char*)state, sizeof(state));

    if (!stream.good() || state[0] >= k_queue_size)
        return false;

    u16 frame = read_u16_le(state + k_queue_size);

    if (frame >= (k_stop_bit << 1) || ((frame & k_stop_bit) && (frame & 1)))
        return false;

    u64 next_clock = read_u32_le(state + k_queue_size + 2);
    next_clock |= (u64)read_u32_le(state + k_queue_size + 6) << 32;

    if (next_clock > cycle && next_clock - cycle > (frame ? k_bit_cycles : k_interframe_cycles))
        return false;

    if (frame && next_clock < k_bit_cycles)
        return false;

    u16 held_keys[k_max_held_keys];
    unsigned held_count = 0;
    unsigned reserved = 0;
    for (int offset = k_queue_size - 2; offset > state[0]; offset -= 2)
    {
        u16 key = read_u16_le(state + offset);
        if (!key)
            break;

        if (key > 0x83 && (key < 0xE001 || key > k_print_screen))
            return false;

        for (unsigned i = 0; i < held_count; i++)
        {
            if (held_keys[i] == key)
                return false;
        }

        held_keys[held_count++] = key;
        reserved += ReleaseSize(key);
    }

    if (state[0] + reserved >= k_queue_size)
        return false;

    m_iHeldCount = held_count;
    m_iReserved = reserved;
    memcpy(m_HeldKeys, held_keys, held_count * sizeof(u16));
    m_iQueueHead = 0;
    m_iQueueTail = state[0];
    memcpy(m_Queue, state + 1, m_iQueueTail);
    m_iFrame = frame;
    m_iNextClock = next_clock;
    return true;
}
