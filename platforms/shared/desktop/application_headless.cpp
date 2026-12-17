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
#include <signal.h>
#include "application_headless.h"
#include "config.h"
#include "emu.h"
#include "gui.h"
#include "gui_debug.h"
#include "gui_debug_disassembler.h"
#include "gui_debug_profiler.h"
#include "log.h"

static volatile bool headless_running = true;

static void headless_signal_handler(int sig)
{
    (void)sig;
    headless_running = false;
}

int application_headless_init(const ApplicationParams& params)
{
    Log("\n%s", GEARBOY_TITLE_ASCII);
    Log("%s %s Headless Mode", GEARBOY_TITLE, GEARBOY_VERSION);

    if (params.mcp_mode < 0 && !params.link_cable_session_set)
    {
        Error("Headless mode requires MCP or --link-cable-join");
        return 1;
    }

    if (!SDL_Init(0))
    {
        Error("Failed to initialize SDL (headless)");
        SDL_Quit();
        return 1;
    }

    if (!emu_init(false))
    {
        Error("Failed to initialize emulator");
        SDL_Quit();
        return 2;
    }

    if (!config_emulator.dmg_bootrom_path.empty())
    {
        Log("Loading DMG bootrom: %s", config_emulator.dmg_bootrom_path.c_str());
        emu_load_bootrom_dmg(config_emulator.dmg_bootrom_path.c_str());
    }
    if (!config_emulator.gbc_bootrom_path.empty())
    {
        Log("Loading GBC bootrom: %s", config_emulator.gbc_bootrom_path.c_str());
        emu_load_bootrom_gbc(config_emulator.gbc_bootrom_path.c_str());
    }
    if (!config_emulator.sgb_bios_path.empty())
    {
        Log("Loading SGB BIOS: %s", config_emulator.sgb_bios_path.c_str());
        emu_load_sgb_bios(config_emulator.sgb_bios_path.c_str());
    }

    emu_enable_bootrom_dmg(config_emulator.dmg_bootrom);
    emu_enable_bootrom_gbc(config_emulator.gbc_bootrom);
    emu_color_correction(config_video.color_correction);
    emu_video_no_sprite_limit(config_video.sprite_limit);

    gui_debug_init();

    bool rom_file_argument = IsValidPointer(params.rom_file) && (strlen(params.rom_file) > 0);
    bool symbol_file_argument = IsValidPointer(params.symbol_file) && (strlen(params.symbol_file) > 0);

    if (rom_file_argument)
    {
        Log("Rom file argument: %s", params.rom_file);
        if (symbol_file_argument)
            Log("Symbol file argument: %s", params.symbol_file);
        gui_load_rom(params.rom_file, params.symbol_file, gui_RomLoadNoAutoState);
    }

    if (!rom_file_argument && symbol_file_argument)
    {
        Log("Symbol file argument: %s", params.symbol_file);
        gui_debug_reset_symbols();
        gui_debug_load_symbols_file(params.symbol_file);
    }

    if ((params.state_slot > 0) || IsValidPointer(params.state_file))
        gui_load_state_after_media(params.state_slot, params.state_file);

    if (params.mcp_mode >= 0)
    {
        const char* mcp_http_address = params.mcp_http_address.empty() ? "127.0.0.1" : params.mcp_http_address.c_str();
        if (params.mcp_mode == 0)
            Log("Starting MCP server (mode: stdio)...");
        else
            Log("Starting MCP server (mode: http, address: %s, port: %d)...", mcp_http_address, params.mcp_tcp_port);
        emu_mcp_set_transport(params.mcp_mode, params.mcp_tcp_port, mcp_http_address);
        emu_mcp_start();
    }

    if (params.link_cable_session_set)
        emu_link_cable_connect(params.link_cable_session);

    signal(SIGINT, headless_signal_handler);
    signal(SIGTERM, headless_signal_handler);

    return 0;
}

void application_headless_destroy(void)
{
    gui_debug_destroy();
    emu_destroy();
    SDL_Quit();
}

void application_headless_mainloop(void)
{
    Log("Running headless main loop...");

    while (headless_running)
    {
        Uint64 frame_start = SDL_GetPerformanceCounter();

        emu_update();
        gui_debug_update();
        gui_debug_profiler_update_headless();
        gui_finish_loading_rom();

        if (!emu_mcp_is_running() && !emu_link_cable_is_active())
        {
            Log("No service running, exiting headless mode");
            break;
        }

        Uint64 frame_end = SDL_GetPerformanceCounter();
        float elapsed_ms = (float)(frame_end - frame_start) / (float)SDL_GetPerformanceFrequency() * 1000.0f;

        float target_ms = 16.666f;

        if (elapsed_ms < target_ms)
            SDL_Delay((Uint32)(target_ms - elapsed_ms));
    }
}
