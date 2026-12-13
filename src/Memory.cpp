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

#include <iostream>
#include <fstream>
#include "Memory.h"
#include "TraceLogger.h"
#include "Processor.h"
#include "Video.h"
#include "common.h"

Memory::Memory()
{
    InitPointer(m_pProcessor);
    InitPointer(m_pVideo);
    InitPointer(m_pMap);
    InitPointer(m_pDisassembledMap);
    InitPointer(m_pDisassembledROMMap);
    InitPointer(m_pWRAMBanks);
    InitPointer(m_pLCDRAMBank1);
    InitPointer(m_pCommonMemoryRule);
    InitPointer(m_pIORegistersMemoryRule);
    InitPointer(m_pTraceLogger);
    InitPointer(m_pCurrentMemoryRule);
    InitPointer(m_pDirectROMPages[0]);
    InitPointer(m_pDirectROMPages[1]);
    InitPointer(m_pBootromDMG);
    InitPointer(m_pBootromGBC);
    m_bCGB = false;
    m_iCurrentWRAMBank = 1;
    m_iCurrentLCDRAMBank = 0;
    ResetOAMDMA();
    m_bHDMAEnabled = false;
    m_iHDMABytes = 0;
    for (int i = 0; i < 5; i++)
        m_HDMA[i] = 0;
    m_HDMASource = 0;
    m_HDMADestination = 0;
    m_HDMATraceSource = 0;
    m_HDMATraceDestination = 0;
    m_HDMATraceLength = 0;
    m_bBootromDMGEnabled = false;
    m_bBootromGBCEnabled = false;
    m_bBootromRegistryDisabled = false;
    m_bBootromDMGLoaded = false;
    m_bBootromGBCLoaded = false;
    m_bCurrentRuleNeedsHighMemoryAccessNotifications = false;
    m_bCurrentRuleMapsROMDirectly = false;
}

void Memory::SetTraceLogger(TraceLogger* pTraceLogger)
{
    m_pTraceLogger = pTraceLogger;
}

void Memory::LogLCDDMAEvent(u8 event, u16 source, u16 destination, u16 length)
{
#if !defined(GEARBOY_DISABLE_DISASSEMBLER)
    GB_Trace_Entry e = {};
    e.type = TRACE_LCD;
    e.lcd.event = event;
    e.lcd.address = source;
    e.lcd.value = destination;
    e.lcd.length = length;
    e.lcd.line = m_pMap[0xFF44];
    e.lcd.mode = (u8)m_pVideo->GetCurrentStatusMode();
    m_pTraceLogger->TraceLog(e);
#else
    UNUSED(event);
    UNUSED(source);
    UNUSED(destination);
    UNUSED(length);
#endif
}

void Memory::CheckMemoryHooks(u16 address, bool write)
{
    m_pProcessor->CheckVBlankWatch(address, !write);

    if (address >= 0xFF00 && address <= 0xFF7F)
        m_pProcessor->CheckMemoryBreakpoints(Processor::GB_BREAKPOINT_TYPE_IO, address - 0xFF00, !write);
    else if (address >= 0x8000 && address <= 0x9FFF)
        m_pProcessor->CheckMemoryBreakpoints(Processor::GB_BREAKPOINT_TYPE_VRAM, address - 0x8000, !write);
    else
        m_pProcessor->CheckMemoryBreakpoints(Processor::GB_BREAKPOINT_TYPE_ROMRAM, address, !write);
}

Memory::~Memory()
{
    InitPointer(m_pProcessor);
    InitPointer(m_pVideo);
    SafeDeleteArray(m_pMap);
    SafeDeleteArray(m_pWRAMBanks);
    SafeDeleteArray(m_pLCDRAMBank1);
    InitPointer(m_pCommonMemoryRule);
    InitPointer(m_pIORegistersMemoryRule);
    InitPointer(m_pCurrentMemoryRule);
    SafeDeleteArray(m_pBootromDMG);
    SafeDeleteArray(m_pBootromGBC);

    if (IsValidPointer(m_pDisassembledROMMap))
    {
        for (int i = 0; i < MAX_ROM_DISASSEMBLY_SIZE; i++)
        {
            SafeDelete(m_pDisassembledROMMap[i]);
        }
        SafeDeleteArray(m_pDisassembledROMMap);
    }

    if (IsValidPointer(m_pDisassembledMap))
    {
        for (int i = 0; i < 65536; i++)
        {
            SafeDelete(m_pDisassembledMap[i]);
        }
        SafeDeleteArray(m_pDisassembledMap);
    }
}

void Memory::SetProcessor(Processor* pProcessor)
{
    m_pProcessor = pProcessor;
}

void Memory::SetVideo(Video* pVideo)
{
    m_pVideo = pVideo;
}

void Memory::Init()
{
    m_pMap = new u8[65536];
    m_pWRAMBanks = new u8[0x8000];
    m_pLCDRAMBank1 = new u8[0x2000];
    m_pBootromDMG = new u8[0x100];
    m_pBootromGBC = new u8[0x900];
#ifndef GEARBOY_DISABLE_DISASSEMBLER
    m_pDisassembledMap = new GB_Disassembler_Record*[65536];
    for (int i = 0; i < 65536; i++)
    {
        InitPointer(m_pDisassembledMap[i]);
    }

    m_pDisassembledROMMap = new GB_Disassembler_Record*[MAX_ROM_DISASSEMBLY_SIZE];

    for (int i = 0; i < MAX_ROM_DISASSEMBLY_SIZE; i++)
    {
        InitPointer(m_pDisassembledROMMap[i]);
    }
#endif
    Reset(false);
}

void Memory::Reset(bool bCGB, bool bSGB)
{
    m_bCGB = bCGB;
    InitPointer(m_pCommonMemoryRule);
    InitPointer(m_pIORegistersMemoryRule);
    InitPointer(m_pCurrentMemoryRule);
    InitPointer(m_pDirectROMPages[0]);
    InitPointer(m_pDirectROMPages[1]);
    m_bCurrentRuleMapsROMDirectly = false;
    m_iCurrentWRAMBank = 1;
    m_iCurrentLCDRAMBank = 0;
    ResetOAMDMA();
    m_bHDMAEnabled = false;
    m_iHDMABytes = 0;
    m_HDMATraceSource = 0;
    m_HDMATraceDestination = 0;
    m_HDMATraceLength = 0;
    m_bBootromRegistryDisabled = false;

    if (IsBootromEnabled())
        ResetBootromDisassembledMemory();

    for (int i = 0; i < 65536; i++)
    {
        m_pMap[i] = 0x00;

        if ((i >= 0x8000) && (i < 0xA000))
        {
            m_pMap[i] = 0x00;
            m_pLCDRAMBank1[i - 0x8000] = 0x00;
        }
        else if ((i >= 0xC000) && (i < 0xE000))
        {
            if ((i & 0x8) ^((i & 0x800) >> 8))
            {
                if (m_bCGB)
                {
                    m_pMap[i] = 0x00;
                    if (i >= 0xD000)
                    {
                        for (int a = 0; a < 8; a++)
                        {
                            if (a != 2)
                                m_pWRAMBanks[(i - 0xD000) + (0x1000 * a)] = m_pMap[i - 0x1000];
                            else
                                m_pWRAMBanks[(i - 0xD000) + (0x1000 * a)] = 0x00;
                        }
                    }
                }
                else
                    m_pMap[i] = 0x0f;
            }
            else
            {
                m_pMap[i] = 0xff;
                if (i >= 0xD000)
                {
                    for (int a = 0; a < 8; a++)
                    {
                        if (a != 2)
                            m_pWRAMBanks[(i - 0xD000) + (0x1000 * a)] = m_pMap[i - 0x1000];
                        else
                            m_pWRAMBanks[(i - 0xD000) + (0x1000 * a)] = 0x00;
                    }
                }
            }
        }
        else if (i >= 0xFF00)
        {
            int sys = m_bCGB ? 2 : (bSGB ? 1 : 0);
            m_pMap[i] = kInitialValuesForFFXX[sys][i - 0xFF00];
        }
        else
        {
            m_pMap[i] = 0xFF;
        }
    }

    if (!m_bCGB && !IsBootromEnabled())
    {
        // Initialize VRAM with Nintendo logo tile data left by DMG boot ROM
        for (int i = 0; i < 200; i++)
        {
            m_pMap[0x8010 + (i * 2)] = kInitialVRAMTileData[i];
            m_pMap[0x8010 + (i * 2) + 1] = 0x00;
        }

        // Initialize tilemap
        for (int i = 0; i < 44; i++)
        {
            m_pMap[0x9904 + i] = kInitialVRAMTilemap[i];
        }
    }

    if (IsBootromEnabled())
    {
        m_pMap[0xFF40] = 0x00;  // LCDC: LCD off
        m_pMap[0xFF41] = 0x00;  // STAT
        m_pMap[0xFF42] = 0x00;  // SCY
        m_pMap[0xFF43] = 0x00;  // SCX
        m_pMap[0xFF44] = 0x00;  // LY
        m_pMap[0xFF45] = 0x00;  // LYC
        m_pMap[0xFF47] = 0x00;  // BGP
        m_pMap[0xFF48] = 0x00;  // OBP0
        m_pMap[0xFF49] = 0x00;  // OBP1
        m_pMap[0xFF4A] = 0x00;  // WY
        m_pMap[0xFF4B] = 0x00;  // WX
    }

    if (m_bCGB)
    {
        for (int i = 0; i < 5; i++)
        {
            m_HDMA[i] = m_pMap[0xFF51 + i];
        }

        u8 hdma1 = m_HDMA[0];
        u8 hdma2 = m_HDMA[1];
        u8 hdma3 = m_HDMA[2];
        u8 hdma4 = m_HDMA[3];

        m_HDMASource = (hdma1 << 8) | (hdma2 & 0xF0);
        m_HDMADestination = ((hdma3 & 0x1F) << 8) | (hdma4 & 0xF0);
        m_HDMADestination |= 0x8000;
    }
}

void Memory::SetCurrentRule(MemoryRule* pRule)
{
    m_pCurrentMemoryRule = pRule;
    m_bCurrentRuleNeedsHighMemoryAccessNotifications = IsValidPointer(pRule) &&
            pRule->NeedsHighMemoryAccessNotifications();
    m_bCurrentRuleMapsROMDirectly = IsValidPointer(pRule) &&
            pRule->MapsROMDirectly();
    RefreshDirectROMPages();
}

void Memory::RefreshDirectROMPages()
{
    InitPointer(m_pDirectROMPages[0]);
    InitPointer(m_pDirectROMPages[1]);

    if (m_bCurrentRuleMapsROMDirectly)
    {
        m_pDirectROMPages[0] = m_pCurrentMemoryRule->GetRomBank0();
        m_pDirectROMPages[1] = m_pCurrentMemoryRule->GetCurrentRomBank1();

        if (!IsValidPointer(m_pDirectROMPages[0]) ||
                !IsValidPointer(m_pDirectROMPages[1]))
        {
            InitPointer(m_pDirectROMPages[0]);
            InitPointer(m_pDirectROMPages[1]);
        }
    }
}

void Memory::SetCommonRule(CommonMemoryRule* pRule)
{
    m_pCommonMemoryRule = pRule;
}

void Memory::SetIORule(IORegistersMemoryRule* pRule)
{
    m_pIORegistersMemoryRule = pRule;
}

MemoryRule* Memory::GetCurrentRule()
{
    return m_pCurrentMemoryRule;
}

u8* Memory::GetMemoryMap()
{
    return m_pMap;
}

void Memory::LoadBank0and1FromROM(u8* pTheROM)
{
    // loads the first 32KB only (bank 0 and 1)
    for (int i = 0; i < 0x8000; i++)
    {
        m_pMap[i] = pTheROM[i];
    }
}

void Memory::ResetOAMDMA()
{
    m_OAMDMASource = 0;
    m_OAMDMAPendingSource = 0;
    m_iOAMDMAIndex = 0xA0;
    m_iOAMDMADelay = 0;
    m_iOAMDMAClocks = 0;
    m_OAMDMAData = 0xFF;
    m_bOAMDMAReading = false;
}

int Memory::OAMDMABus(u16 address) const
{
    if (address >= 0xFE00)
        return -1;
    if (address >= 0x8000 && address < 0xA000)
        return 1; // VRAM bus
    return 0; // cartridge / DMG external bus
}

bool Memory::OAMDMAConflicts(u16 address) const
{
    if (address >= 0xFE00)
        return false;
    int source_bus = m_OAMDMASource >= 0xE000 ? 0 : OAMDMABus(m_OAMDMASource);
    return OAMDMABus(address) == source_bus;
}

u8 Memory::ReadOAMDMASource(u16 address)
{
    if (address >= 0xE000)
        address &= 0xDFFF;
    if (address >= 0x8000 && address < 0xA000)
        return Retrieve(address);
    m_bOAMDMAReading = true;
    u8 result = Read(address);
    m_bOAMDMAReading = false;
    return result;
}

void Memory::PerformDMA(u8 value)
{
    // Keep CGB transfer behavior unchanged until its separate buses and timing
    // are modeled together.
    if (m_bCGB)
    {
        u16 address = value << 8;
        TraceLCDDMAEvent(TRACE_LCD_OAM_DMA_START, address, 0xFE00, 0x00A0);
        if (address >= 0xE000)
        {
            // High source pages still trigger a transfer; the source bus reads FF.
            for (int i = 0; i < 0xA0; i++)
                Load(0xFE00 + i, 0xFF);
        }
        else if (address >= 0x8000 && address < 0xA000)
        {
            for (int i = 0; i < 0xA0; i++)
                Load(0xFE00 + i, ReadCGBLCDRAM(address + i, false));
        }
        else if (address >= 0xD000 && address < 0xE000)
        {
            for (int i = 0; i < 0xA0; i++)
                Load(0xFE00 + i, ReadCGBWRAM(address + i));
        }
        else
        {
            for (int i = 0; i < 0xA0; i++)
                Load(0xFE00 + i, Read(address + i));
        }
        TraceLCDDMAEvent(TRACE_LCD_OAM_DMA_END, address, 0xFE00, 0x00A0);
        return;
    }
    // A restart request does not stop the previous transfer immediately.
    m_OAMDMAPendingSource = value << 8;
    m_iOAMDMADelay = 2;
}

void Memory::TickOAMDMA(unsigned int clocks)
{
    if (!OAMDMAActive() && !m_iOAMDMADelay)
        return;
    const unsigned int cycle = 4;
    unsigned int remaining = m_iOAMDMAClocks + clocks;
    while (remaining >= cycle)
    {
        remaining -= cycle;
        if (m_iOAMDMADelay && --m_iOAMDMADelay == 0)
        {
            m_OAMDMASource = m_OAMDMAPendingSource;
            m_iOAMDMAIndex = 0;
            TraceLCDDMAEvent(TRACE_LCD_OAM_DMA_START, m_OAMDMASource, 0xFE00, 0xA0);
            continue;
        }
        if (OAMDMAActive())
        {
            m_OAMDMAData = ReadOAMDMASource(m_OAMDMASource + m_iOAMDMAIndex);
            Load(0xFE00 + m_iOAMDMAIndex, m_OAMDMAData);
            if (++m_iOAMDMAIndex == 0xA0)
                TraceLCDDMAEvent(TRACE_LCD_OAM_DMA_END, m_OAMDMASource, 0xFE00, 0xA0);
        }
        if (!OAMDMAActive() && !m_iOAMDMADelay)
        {
            remaining = 0;
            break;
        }
    }
    m_iOAMDMAClocks = static_cast<u8>(remaining);
}

void Memory::SwitchCGBDMA(u8 value)
{
    m_iHDMABytes = 16 + ((value & 0x7f) * 16);

    if (!m_bHDMAEnabled && IsHDMASourceInvalid())
    {
        m_HDMA[4] = value | 0x80;
        return;
    }

    if (m_bHDMAEnabled)
    {
        if (IsSetBit(value, 7))
        {
            m_HDMA[4] = value & 0x7F;
        }
        else
        {
            m_HDMA[4] = value | 0x80;
            m_bHDMAEnabled = false;
            TraceLCDDMAEvent(TRACE_LCD_CGB_DMA_CANCEL, m_HDMASource & 0xFFF0,
                (m_HDMADestination & 0x1FF0) | 0x8000, (u16)m_iHDMABytes);
        }
    }
    else
    {
        if (IsSetBit(value, 7))
        {
            m_bHDMAEnabled = true;
            m_HDMA[4] = value & 0x7F;
            m_HDMATraceSource = m_HDMASource & 0xFFF0;
            m_HDMATraceDestination = (m_HDMADestination & 0x1FF0) | 0x8000;
            m_HDMATraceLength = (u16)m_iHDMABytes;
            TraceLCDDMAEvent(TRACE_LCD_CGB_DMA_START, m_HDMATraceSource,
                m_HDMATraceDestination, m_HDMATraceLength);
            if (m_pVideo->GetCurrentStatusMode() == 0)
            {
                m_pProcessor->AddCycles(PerformHDMA());
            }
        }
        else
        {
            u16 source = m_HDMASource & 0xFFF0;
            u16 destination = (m_HDMADestination & 0x1FF0) | 0x8000;
            u16 length = (u16)m_iHDMABytes;
            TraceLCDDMAEvent(TRACE_LCD_CGB_DMA_START, source, destination, length);
            PerformGDMA(value);
            TraceLCDDMAEvent(TRACE_LCD_CGB_DMA_END, source, destination, length);
        }
    }
}

unsigned int Memory::PerformHDMA()
{
    u16 source = m_HDMASource & 0xFFF0;
    u16 destination = (m_HDMADestination & 0x1FF0) | 0x8000;

    for (int i = 0; i < 0x10; i++)
        WriteCGBLCDRAM(destination + i, ReadVRAMDMASource(source + i));

    m_HDMADestination += 0x10;
    if (m_HDMADestination == 0xA000)
        m_HDMADestination = 0x8000;

    m_HDMASource += 0x10;

    m_HDMA[1] = m_HDMASource & 0xFF;
    m_HDMA[0] = m_HDMASource >> 8;

    m_HDMA[3] = m_HDMADestination & 0xFF;
    m_HDMA[2] = m_HDMADestination >> 8;

    m_iHDMABytes -= 0x10;
    m_HDMA[4]--;

    if (m_HDMA[4] == 0xFF)
        m_bHDMAEnabled = false;

    TraceLCDDMAEvent(TRACE_LCD_CGB_DMA_BLOCK, source, destination, 0x0010);
    if (!m_bHDMAEnabled)
        TraceLCDDMAEvent(TRACE_LCD_CGB_DMA_END, m_HDMATraceSource,
            m_HDMATraceDestination, m_HDMATraceLength);

    return (m_pProcessor->CGBSpeed() ? 17 : 9) * (m_pProcessor->CGBSpeed() ? 2 : 4);
}

void Memory::PerformGDMA(u8 value)
{
    u16 source = m_HDMASource & 0xFFF0;
    u16 destination = (m_HDMADestination & 0x1FF0) | 0x8000;

    for (int i = 0; i < m_iHDMABytes; i++)
    {
        u16 dmaSource = source + i;
        u16 dmaDestination = ((destination + i) & 0x1FFF) | 0x8000;
        WriteCGBLCDRAM(dmaDestination, ReadVRAMDMASource(dmaSource));
    }

    m_HDMADestination = ((m_HDMADestination + m_iHDMABytes) & 0x1FFF) | 0x8000;
    m_HDMASource += m_iHDMABytes;

    for (int i = 0; i < 5; i++)
        m_HDMA[i] = 0xFF;

    int clock_cycles = 0;

    if (m_pProcessor->CGBSpeed())
        clock_cycles = 2 + 16 * ((value & 0x7f) + 1);
    else
        clock_cycles = 1 + 8 * ((value & 0x7f) + 1);

    m_pProcessor->AddCycles(clock_cycles * (m_pProcessor->CGBSpeed() ? 2 : 4));
}

u8 Memory::ReadVRAMDMASource(u16 address)
{
    // VRAM DMA cannot read OAM, I/O or HRAM through the CPU bus.
    return address >= 0xFE00 ? 0xFF : Read(address);
}

bool Memory::IsHDMASourceInvalid() const
{
    u16 source = m_HDMASource & 0xFFF0;
    return source >= 0x8000 && source < 0xA000;
}

void Memory::SetHDMARegister(int reg, u8 value)
{
    switch (reg)
    {
        case 1:
        {
            // HDMA1
            m_HDMASource = (value << 8) | (m_HDMASource & 0xF0);
            break;
        }
        case 2:
        {
            // HDMA2
            value &= 0xF0;
            m_HDMASource = (m_HDMASource & 0xFF00) | value;
            break;
        }
        case 3:
        {
            // HDMA3
            value &= 0x1F;
            m_HDMADestination = (value << 8) | (m_HDMADestination & 0xF0);
            m_HDMADestination |= 0x8000;
            break;
        }
        case 4:
        {
            // HDMA4
            value &= 0xF0;
            m_HDMADestination = (m_HDMADestination & 0x1F00) | value;
            m_HDMADestination |= 0x8000;
            break;
        }
    }

    m_HDMA[reg - 1] = value;
}

u8 Memory::GetHDMARegister(int reg) const
{
    return m_HDMA[reg - 1];
}

u8* Memory::GetCGBRAM()
{
    return m_pWRAMBanks;
}

int Memory::GetCurrentCGBRAMBank()
{
    return m_iCurrentWRAMBank;
}

int Memory::GetCurrentLCDRAMBank()
{
    return m_iCurrentLCDRAMBank;
}

void Memory::SaveState(std::ostream& stream)
{
    using namespace std;

    stream.write(reinterpret_cast<const char*> (m_pMap), 65536);
    stream.write(reinterpret_cast<const char*> (&m_iCurrentWRAMBank), sizeof(m_iCurrentWRAMBank));
    stream.write(reinterpret_cast<const char*> (&m_iCurrentLCDRAMBank), sizeof(m_iCurrentLCDRAMBank));
    stream.write(reinterpret_cast<const char*> (m_pWRAMBanks), 0x8000);
    stream.write(reinterpret_cast<const char*> (m_pLCDRAMBank1), 0x2000);
    stream.write(reinterpret_cast<const char*> (&m_bHDMAEnabled), sizeof(m_bHDMAEnabled));
    stream.write(reinterpret_cast<const char*> (&m_iHDMABytes), sizeof(m_iHDMABytes));
    stream.write(reinterpret_cast<const char*> (m_HDMA), sizeof(m_HDMA));
    stream.write(reinterpret_cast<const char*> (&m_HDMASource), sizeof(m_HDMASource));
    stream.write(reinterpret_cast<const char*> (&m_HDMADestination), sizeof(m_HDMADestination));
    stream.write(reinterpret_cast<const char*> (&m_OAMDMASource), sizeof(m_OAMDMASource));
    stream.write(reinterpret_cast<const char*> (&m_OAMDMAPendingSource), sizeof(m_OAMDMAPendingSource));
    stream.write(reinterpret_cast<const char*> (&m_iOAMDMAIndex), sizeof(m_iOAMDMAIndex));
    stream.write(reinterpret_cast<const char*> (&m_iOAMDMADelay), sizeof(m_iOAMDMADelay));
    stream.write(reinterpret_cast<const char*> (&m_iOAMDMAClocks), sizeof(m_iOAMDMAClocks));
    stream.write(reinterpret_cast<const char*> (&m_OAMDMAData), sizeof(m_OAMDMAData));
}

void Memory::LoadState(std::istream& stream, unsigned int version)
{
    using namespace std;

    stream.read(reinterpret_cast<char*> (m_pMap), 65536);
    int currentWRAMBank = 0;
    stream.read(reinterpret_cast<char*> (&currentWRAMBank), sizeof(currentWRAMBank));
    SwitchCGBWRAM(static_cast<u8>(currentWRAMBank));
    stream.read(reinterpret_cast<char*> (&m_iCurrentLCDRAMBank), sizeof(m_iCurrentLCDRAMBank));
    stream.read(reinterpret_cast<char*> (m_pWRAMBanks), 0x8000);
    stream.read(reinterpret_cast<char*> (m_pLCDRAMBank1), 0x2000);
    stream.read(reinterpret_cast<char*> (&m_bHDMAEnabled), sizeof(m_bHDMAEnabled));
    stream.read(reinterpret_cast<char*> (&m_iHDMABytes), sizeof(m_iHDMABytes));
    stream.read(reinterpret_cast<char*> (m_HDMA), sizeof(m_HDMA));
    stream.read(reinterpret_cast<char*> (&m_HDMASource), sizeof(m_HDMASource));
    stream.read(reinterpret_cast<char*> (&m_HDMADestination), sizeof(m_HDMADestination));

    ResetOAMDMA();
    if (version >= 119)
    {
        stream.read(reinterpret_cast<char*> (&m_OAMDMASource), sizeof(m_OAMDMASource));
        stream.read(reinterpret_cast<char*> (&m_OAMDMAPendingSource), sizeof(m_OAMDMAPendingSource));
        stream.read(reinterpret_cast<char*> (&m_iOAMDMAIndex), sizeof(m_iOAMDMAIndex));
        stream.read(reinterpret_cast<char*> (&m_iOAMDMADelay), sizeof(m_iOAMDMADelay));
        stream.read(reinterpret_cast<char*> (&m_iOAMDMAClocks), sizeof(m_iOAMDMAClocks));
        stream.read(reinterpret_cast<char*> (&m_OAMDMAData), sizeof(m_OAMDMAData));
        if (m_bCGB || m_iOAMDMAIndex > 0xA0 || m_iOAMDMADelay > 2 || m_iOAMDMAClocks >= 4 ||
            (m_OAMDMASource & 0xFF) || (m_OAMDMAPendingSource & 0xFF))
            ResetOAMDMA();
    }

    if (m_bHDMAEnabled)
    {
        m_HDMATraceSource = m_HDMASource & 0xFFF0;
        m_HDMATraceDestination = (m_HDMADestination & 0x1FF0) | 0x8000;
        m_HDMATraceLength = (u16)m_iHDMABytes;
    }
    else
    {
        m_HDMATraceSource = 0;
        m_HDMATraceDestination = 0;
        m_HDMATraceLength = 0;
    }
}

u8* Memory::GetROM0()
{
    return m_pCurrentMemoryRule->GetRomBank0();
}

u8* Memory::GetROM1()
{
    return m_pCurrentMemoryRule->GetCurrentRomBank1();
}

u8* Memory::GetVRAM()
{
    if (m_bCGB)
        return (m_iCurrentLCDRAMBank == 1) ? m_pLCDRAMBank1 : m_pMap + 0x8000;
    else
        return m_pMap + 0x8000;
}

u8* Memory::GetVRAMBank0()
{
    return m_pMap + 0x8000;
}

u8* Memory::GetVRAMBank1()
{
    return m_pLCDRAMBank1;
}

u8* Memory::GetRAM()
{
    return m_pCurrentMemoryRule->GetCurrentRamBank();
}

u8* Memory::GetWRAM0()
{
    return m_bCGB ? m_pWRAMBanks : m_pMap + 0xC000;
}

u8* Memory::GetWRAM1()
{
    return m_bCGB ? m_pWRAMBanks + (0x1000 * m_iCurrentWRAMBank) : m_pMap + 0xD000;
}

GB_Disassembler_Record* Memory::GetOrCreateDisassemblerRecord(u16 address)
{
    u32 physical_address = GetPhysicalAddress(address);
    bool rom = (address < 0x8000);

    GB_Disassembler_Record** map = rom ? m_pDisassembledROMMap : m_pDisassembledMap;
    u32 offset = rom ? physical_address : (u32)address;

    if (rom && offset >= MAX_ROM_DISASSEMBLY_SIZE)
        return NULL;

    GB_Disassembler_Record* record = map[offset];

    if (!IsValidPointer(record))
    {
        record = new GB_Disassembler_Record();
        record->bank = GetBank(address);
        record->segment[0] = 0;
        record->name[0] = 0;
        record->bytes[0] = 0;
        record->size = 0;
        for (int i = 0; i < 4; i++)
            record->opcodes[i] = 0;
        record->jump = false;
        record->jump_address = 0;
        record->jump_bank = 0;
        record->subroutine = false;
        record->irq = 0;
        record->has_operand_address = false;
        record->operand_address = 0;
        record->operand_is_zp = false;
        record->operand_offset = 0;
        record->operand_length = 0;
        record->auto_symbol[0] = 0;
        map[offset] = record;
    }

    return record;
}

void Memory::EnableBootromDMG(bool enable)
{
    m_bBootromDMGEnabled = enable;

    if (m_bBootromDMGEnabled)
    {
        Log("DMG Bootrom enabled");
    }
    else
    {
        Log("DMG Bootrom disabled");
    }
}

void Memory::EnableBootromGBC(bool enable)
{
    m_bBootromGBCEnabled = enable;

    if (m_bBootromGBCEnabled)
    {
        Log("GBC Bootrom enabled");
    }
    else
    {
        Log("GBC Bootrom disabled");
    }
}

void Memory::LoadBootromDMG(const char* szFilePath)
{
    Log("Loading DMG Bootrom %s...", szFilePath);

    LoadBootroom(szFilePath, false);
}

void Memory::LoadBootromGBC(const char* szFilePath)
{
    Log("Loading GBC Bootrom %s...", szFilePath);

    LoadBootroom(szFilePath, true);
}

bool Memory::IsBootromEnabled()
{
    return (m_bBootromDMGEnabled && m_bBootromDMGLoaded && !m_bCGB) || (m_bBootromGBCEnabled && m_bBootromGBCLoaded && m_bCGB);
}

void Memory::DisableBootromRegistry()
{
    if (!m_bBootromRegistryDisabled && IsBootromEnabled())
    {
        ResetBootromDisassembledMemory();
    }

    m_bBootromRegistryDisabled = true;
}

bool Memory::IsBootromRegistryEnabled()
{
    return !m_bBootromRegistryDisabled;
}

void Memory::ResetDisassemblerRecords()
{
    #ifndef GEARBOY_DISABLE_DISASSEMBLER

    if (IsValidPointer(m_pDisassembledROMMap))
    {
        for (int i = 0; i < MAX_ROM_DISASSEMBLY_SIZE; i++)
        {
            SafeDelete(m_pDisassembledROMMap[i]);
        }
    }
    if (IsValidPointer(m_pDisassembledMap))
    {
        for (int i = 0; i < 65536; i++)
        {
            SafeDelete(m_pDisassembledMap[i]);
        }
    }

    #endif
}

void Memory::InvalidateDisassemblerRecords(u32 start, u32 size)
{
#ifndef GEARBOY_DISABLE_DISASSEMBLER
    if (!IsValidPointer(m_pDisassembledROMMap) || start >= MAX_ROM_DISASSEMBLY_SIZE)
        return;

    u32 end = start + size;
    if (end < start || end > MAX_ROM_DISASSEMBLY_SIZE)
        end = MAX_ROM_DISASSEMBLY_SIZE;

    for (u32 i = start; i < end; i++)
        SafeDelete(m_pDisassembledROMMap[i]);
#else
    UNUSED(start);
    UNUSED(size);
#endif
}

void Memory::ResetBootromDisassembledMemory()
{
    #ifndef GEARBOY_DISABLE_DISASSEMBLER

    if (IsValidPointer(m_pDisassembledROMMap))
    {
        for (int i = 0; i < 0x0100; i++)
        {
            SafeDelete(m_pDisassembledROMMap[i]);
        }
    }
    if (IsValidPointer(m_pDisassembledMap))
    {
        for (int i = 0; i < 0x0100; i++)
        {
            SafeDelete(m_pDisassembledMap[i]);
        }
    }

    if (m_bCGB)
    {
        if (IsValidPointer(m_pDisassembledROMMap))
        {
            for (int i = 0x0200; i < 0x0900; i++)
            {
                SafeDelete(m_pDisassembledROMMap[i]);
            }
        }
        if (IsValidPointer(m_pDisassembledMap))
        {
            for (int i = 0x0200; i < 0x0900; i++)
            {
                SafeDelete(m_pDisassembledMap[i]);
            }
        }
    }

    #endif
}

void Memory::LoadBootroom(const char* szFilePath, bool gbc)
{
    using namespace std;

    int expectedSize = gbc ? 0x900 : 0x100;
    UnloadBootrom(gbc);

    ifstream file;
    open_ifstream_utf8(file, szFilePath, ios::in | ios::binary | ios::ate);

    if (file.is_open())
    {
        int size = static_cast<int> (file.tellg());

        if (size == expectedSize)
        {
            u8 bootrom[0x900];
            file.seekg(0, ios::beg);
            if (!file.read(reinterpret_cast<char*>(bootrom), size))
            {
                Log("There was a problem reading the bootrom file %s", szFilePath);
                return;
            }
            file.close();

            LoadBootromFromBuffer(bootrom, size, gbc);

            Debug("Bootrom %s loaded", szFilePath);
        }
        else
        {
            Log("Incompatible bootrom size (expected 0x%X): 0x%X", expectedSize, size);
        }
    }
    else
    {
        Log("There was a problem opening the file %s", szFilePath);
    }
}

bool Memory::LoadBootromFromBuffer(const u8* buffer, int size, bool gbc)
{
    UnloadBootrom(gbc);

    int expectedSize = gbc ? 0x900 : 0x100;
    if (!IsValidPointer(buffer) || (size != expectedSize))
        return false;

    u8* bootrom = gbc ? m_pBootromGBC : m_pBootromDMG;
    memcpy(bootrom, buffer, size);

    if (gbc)
        m_bBootromGBCLoaded = true;
    else
        m_bBootromDMGLoaded = true;

    return true;
}

void Memory::UnloadBootrom(bool gbc)
{
    if (gbc)
        m_bBootromGBCLoaded = false;
    else
        m_bBootromDMGLoaded = false;
}

bool Memory::IsBootromLoaded(bool gbc)
{
    if (gbc)
        return m_bBootromGBCLoaded;

    return m_bBootromDMGLoaded;
}
