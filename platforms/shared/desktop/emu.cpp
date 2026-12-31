/*
 * Gearboy - Nintendo Game Boy Emulator
 * Copyright (C) 2012  Ignacio Sanchez
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see http://www.gnu.org/licenses/
 */

#define EMU_IMPORT
#include "emu.h"

#include <string.h>
#include <math.h>
#include <thread>
#include <atomic>
#include "gearboy.h"
#include "sound_queue.h"
#include "config.h"
#include "rewind.h"
#include "runahead.h"
#include "video_recorder.h"
#include "ogl_renderer.h"
#include "events.h"
#include "gui_debug_trace_logger.h"
#include "mcp/mcp_manager.h"
#include "link_cable/link_cable_manager.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#if defined(_WIN32)
#define STBIW_WINDOWS_UTF8
#endif
#include "stb_image_write.h"

static GB_Color original_palette[4] = {{0x87,0x96,0x03},{0x4D,0x6B,0x03},{0x2B,0x55,0x03},{0x14,0x44,0x03}};
static GB_Color sharp_palette[4] = {{0xF5,0xFA,0xEF},{0x86,0xC2,0x70},{0x2F,0x69,0x57},{0x0B,0x19,0x20}};
static GB_Color bw_palette[4] = {{0xFF,0xFF,0xFF},{0xAA,0xAA,0xAA},{0x55,0x55,0x55},{0x00,0x00,0x00}};
static GB_Color autumn_palette[4] = {{0xFF,0xF6,0xD3},{0xF9,0xA8,0x75},{0xEB,0x6B,0x6F},{0x7C,0x3F,0x58}};
static GB_Color soft_palette[4] = {{0xE0,0xE0,0xAA},{0xB0,0xB8,0x7C},{0x72,0x82,0x5B},{0x39,0x34,0x17}};
static GB_Color slime_palette[4] = {{0xD4,0xEB,0xA5},{0x62,0xB8,0x7C},{0x27,0x76,0x5D},{0x1D,0x39,0x39}};
static GB_Color frost_palette[4] = {{0xF5,0xDD,0xCD},{0x56,0xC2,0xC0},{0x6E,0x76,0x9C},{0x10,0x14,0x1B}};
static GB_Color jade_palette[4] = {{0xF1,0xED,0xE7},{0xC4,0xB1,0x6A},{0x47,0x72,0x7F},{0x3F,0x23,0x21}};
static GB_Color sunset_palette[4] = {{0xF1,0xE7,0xDA},{0xCC,0xA3,0x73},{0xA7,0x50,0x65},{0x00,0x29,0x3F}};

static GearboyCore* gearboy;
static u16* frame_buffer_565;
static s16* audio_buffer;
static bool host_audio_enabled;
static McpManager* mcp_manager;
static LinkCableManager* link_cable_manager;
static bool link_cable_applied;
static float tilt_x = 0.0f;
static float tilt_y = 0.0f;
static u16* debug_background_buffer_565;
static u16* debug_tile_buffers_565[2];
static Uint64 rewind_last_counter = 0;
static double rewind_pop_accumulator = 0.0;
static bool video_recording_output = false;

enum Loading_State
{
    Loading_State_None = 0,
    Loading_State_Loading,
    Loading_State_Finished
};

static bool debug_start_override = false;
static bool debug_start_override_paused = false;

static std::atomic<int> loading_state(Loading_State_None);
static std::thread loading_thread;
static bool loading_thread_active = false;
static bool loading_result;
static char loading_file_path[4096];
static bool loading_softpatching;
static bool loading_force_dmg;
static Cartridge::CartridgeTypes loading_mbc;
static bool loading_force_gba;
static int dmg_palette_override = -1;

static void save_ram(void);
static void load_ram(void);
static void reset_mcp_audio(void);
static void reset_buffers(void);
static void set_debug_start_state(void);
static void generate_24bit_buffer(GB_Color* dest, u16* src, int size);
static void apply_dmg_palette_override(void);
static const char* get_mbc(Cartridge::CartridgeTypes type);
static void init_debug(void);
static void update_debug(void);
static void debug_step_instruction(void);
static void update_debug_background_buffer(void);
static void update_debug_tile_buffers(void);
static void update_debug_oam_buffers(void);
static void draw_sprite_checkerboard(const u8* source, u8* destination, int width, int height);
static void get_video_recording_size(const GB_RuntimeInfo& runtime, int* width, int* height);
static void reset_rewind_timing(void);
static int get_rewind_pop_budget(void);
static void link_cable_state_callback(u64 cycle, u8 sb, u8 sc, GB_SerialEvent, void* user_data);
static void link_cable_start_callback(u64 request_cycle, u64 first_shift_cycle, u32 bit_cycles,
    u8 outgoing_byte, u32 transfer_id, u8* incoming_byte, void* user_data);
static bool link_cable_poll_callback(u64 current_cycle, GB_LinkCableTransfer* transfer, void* user_data);
static void link_cable_sync_callback(u64 cycle, u32 promise_cycles, void* user_data);

bool emu_init(bool host_audio)
{
    frame_buffer_565 = new u16[SGB_SCREEN_WIDTH * SGB_SCREEN_HEIGHT];
    emu_frame_buffer = new GB_Color[SGB_SCREEN_WIDTH * SGB_SCREEN_HEIGHT];
    init_debug();
    gearboy = new GearboyCore();
    gearboy->Init();
    gearboy->SetBarcodeBoyMode((GB_BarcodeBoyMode)config_emulator.barcode_boy_mode);
    gearboy->SetPS2KeyboardMode((GB_PS2KeyboardMode)config_emulator.ps2_keyboard_mode);

    link_cable_manager = new LinkCableManager();
    link_cable_manager->SetNormalBarrierStallUs((u32)config_emulator.link_cable_stall_us);
    link_cable_applied = false;
    gearboy->SetLinkCableCallbacks(link_cable_state_callback,
        link_cable_start_callback, link_cable_poll_callback,
        link_cable_sync_callback, link_cable_manager);

    host_audio_enabled = host_audio;
    if (host_audio_enabled)
        sound_queue_init();

    audio_buffer = new s16[AUDIO_BUFFER_SIZE];
    for (int i = 0; i < AUDIO_BUFFER_SIZE; i++)
        audio_buffer[i] = 0;
    emu_audio_sync = true;
    emu_audio_rate_control = false;
    emu_audio_ratio = 1.0f;
    emu_debug_disable_breakpoints = false;
    emu_debug_irq_breakpoints = false;
    emu_debug_step_frames_pending = 0;
    emu_frame_counter = 0;
    emu_video_frame_counter = 0;
    emu_debug_background_tile_address = -1;
    emu_debug_background_map_address = -1;
    emu_debug_tile_dmg_palette = 0;
    emu_debug_tile_color_palette = 0;
    emu_debug_background_is_window = false;
    emu_debug_command = Debug_Command_None;
    emu_debug_pc_changed = false;
    gearboy->SetFrameBuffer(reinterpret_cast<u8*>(emu_frame_buffer));

    mcp_manager = new McpManager();
    mcp_manager->Init(gearboy);

    rewind_init();
    runahead_init();

    for (int i = 0; i < 5; i++)
    {
        memset(&emu_savestates[i], 0, sizeof(GB_SaveState_Header));
        emu_savestates_screenshots[i].data = NULL;
        emu_savestates_screenshots[i].size = 0;
        emu_savestates_screenshots[i].width = 0;
        emu_savestates_screenshots[i].height = 0;
    }
    return true;
}

void emu_destroy(void)
{
    if (loading_thread_active)
    {
        loading_thread.join();
        loading_thread_active = false;
    }
    loading_state.store(Loading_State_None);

    emu_stop_video_recording();
    save_ram();
    rewind_destroy();
    runahead_destroy();
    SafeDelete(mcp_manager);
    SafeDelete(link_cable_manager);

    for (int i = 0; i < 5; i++)
        SafeDeleteArray(emu_savestates_screenshots[i].data);

    SafeDeleteArray(audio_buffer);
    sound_queue_destroy();
    SafeDelete(gearboy);
    SafeDeleteArray(frame_buffer_565);
    SafeDeleteArray(emu_frame_buffer);
    SafeDeleteArray(debug_background_buffer_565);
    SafeDeleteArray(emu_debug_background_buffer);

    for (int b = 0; b < 2; b++)
    {
        SafeDeleteArray(debug_tile_buffers_565[b]);
        SafeDeleteArray(emu_debug_tile_buffers[b]);
    }

    for (int s = 0; s < 40; s++)
    {
        SafeDeleteArray(emu_debug_oam_buffers[s]);
    }
}

static void load_rom_thread_func(void)
{
    gearboy->SetSGBEnabled(config_emulator.sgb);
    gearboy->SetSGBAllGames(config_emulator.sgb_all_games);
    loading_result = gearboy->LoadROM(loading_file_path, loading_force_dmg, loading_mbc,
        loading_force_gba, loading_softpatching);
    loading_state.store(Loading_State_Finished);
}

void emu_load_rom_async(const char* file_path, bool force_dmg, Cartridge::CartridgeTypes mbc, bool force_gba)
{
    if (loading_state.load() != Loading_State_None)
        return;

    gui_debug_trace_logger_reset("media_change");

    events_reset_ps2_keys();
    emu_debug_command = Debug_Command_None;
    emu_debug_step_frames_pending = 0;
    reset_buffers();
    save_ram();

    strncpy(loading_file_path, file_path, sizeof(loading_file_path) - 1);
    loading_file_path[sizeof(loading_file_path) - 1] = '\0';
    loading_result = false;
    loading_softpatching = config_emulator.softpatching;
    loading_force_dmg = force_dmg;
    loading_mbc = mbc;
    loading_force_gba = force_gba;
    loading_state.store(Loading_State_Loading);
    if (loading_thread_active)
        loading_thread.join();
    loading_thread = std::thread(load_rom_thread_func);
    loading_thread_active = true;
}

bool emu_is_rom_loading(void)
{
    return loading_state.load() == Loading_State_Loading;
}

bool emu_finish_rom_loading(void)
{
    if (loading_state.load() != Loading_State_Finished)
        return false;

    if (loading_thread_active)
    {
        loading_thread.join();
        loading_thread_active = false;
    }

    loading_state.store(Loading_State_None);
    emu_link_cable_pump();

    if (!loading_result)
        return false;

    emu_audio_reset();
    load_ram();
    rewind_reset();
    set_debug_start_state();

    return true;
}

void emu_render_current_frame(void)
{
    if (emu_is_empty())
        return;

    apply_dmg_palette_override();

    gearboy->RenderFrameBuffer(frame_buffer_565);

    GB_RuntimeInfo rt_info;
    gearboy->GetRuntimeInfo(rt_info);
    generate_24bit_buffer(emu_frame_buffer, frame_buffer_565, rt_info.screen_width * rt_info.screen_height);

    if (config_debug.debug)
        update_debug();
}

void emu_reset_rewind_timing(void)
{
    reset_rewind_timing();
}

void emu_update(void)
{
    if (loading_state.load() != Loading_State_None)
        return;

    emu_mcp_pump_commands();

    if (loading_state.load() != Loading_State_None)
        return;

    emu_link_cable_pump();

    if (emu_is_empty())
        return;

    apply_dmg_palette_override();

    gearboy->SetSGBBorder(config_emulator.sgb_border);

    int sampleCount = 0;
    bool frame_executed = false;
    bool frame_completed = false;

    if (!emu_link_cable_is_active() && rewind_is_active())
    {
        int to_pop = get_rewind_pop_budget();

        for (int i = 0; i < to_pop; i++)
        {
            if (!rewind_pop())
                break;
            emu_video_frame_counter++;
        }

        int silence_count = GB_AUDIO_QUEUE_SIZE;
        memset(audio_buffer, 0, silence_count * sizeof(s16));
        sound_queue_write(audio_buffer, silence_count, false);
        return;
    }

    reset_rewind_timing();

    if (config_debug.debug)
    {
        bool breakpoint_hit = false;
        GearboyCore::GB_Debug_Run debug_run;
        debug_run.step_debugger = (emu_debug_command == Debug_Command_Step);
        debug_run.stop_on_breakpoint = !emu_debug_disable_breakpoints;
        debug_run.stop_on_run_to_breakpoint = true;
        debug_run.stop_on_irq = emu_debug_irq_breakpoints;

        bool executed = (emu_debug_command != Debug_Command_None) && !gearboy->IsPaused();

        if (executed)
        {
            Debug_Command debug_command = emu_debug_command;

            if (debug_command == Debug_Command_Step)
                gearboy->GetProcessor()->ClearRunToBreakpoint();

            rewind_commit_seek();
            breakpoint_hit = gearboy->RunToVBlank(frame_buffer_565, audio_buffer, &sampleCount, false, &debug_run);
            frame_executed = true;

            if (!breakpoint_hit && (debug_command == Debug_Command_StepFrame || debug_command == Debug_Command_Continue))
                frame_completed = true;
        }

        if (executed && (breakpoint_hit || emu_debug_command == Debug_Command_StepFrame || emu_debug_command == Debug_Command_Step))
        {
            emu_debug_pc_changed = true;

            if (config_debug.dis_look_ahead_count > 0)
                gearboy->GetProcessor()->DisassembleAhead(config_debug.dis_look_ahead_count);
        }

        if (breakpoint_hit)
        {
            emu_debug_command = Debug_Command_None;
            emu_debug_step_frames_pending = 0;
        }

        if (executed && emu_debug_command == Debug_Command_StepFrame && emu_debug_step_frames_pending > 0)
        {
            emu_debug_step_frames_pending--;
            if (emu_debug_step_frames_pending > 0)
                emu_debug_command = Debug_Command_StepFrame;
            else
                emu_debug_command = Debug_Command_None;
        }
        else if (executed && emu_debug_command != Debug_Command_Continue)
            emu_debug_command = Debug_Command_None;

        if (executed && emu_debug_command == Debug_Command_None)
            gearboy->GetProcessor()->ClearRunToBreakpoint();

        update_debug();
    }
    else
    {
        if (!gearboy->IsPaused())
        {
            rewind_commit_seek();

            int runahead = emu_link_cable_is_active() ? 0 : runahead_get_frames();
            if (runahead > 0)
                runahead_run(runahead, frame_buffer_565, audio_buffer, &sampleCount);
            else
                gearboy->RunToVBlank(frame_buffer_565, audio_buffer, &sampleCount, false, NULL);

            frame_executed = true;
            frame_completed = true;
        }
    }

    if (frame_executed)
    {
        if (frame_completed)
        {
            emu_frame_counter++;
            emu_video_frame_counter++;
        }
        rewind_push();
    }

    if (frame_executed)
    {
        GB_RuntimeInfo rt_info;
        gearboy->GetRuntimeInfo(rt_info);
        generate_24bit_buffer(emu_frame_buffer, frame_buffer_565, rt_info.screen_width * rt_info.screen_height);

        if (emu_mcp_is_running())
            mcp_manager->GetAudio().Push(audio_buffer, sampleCount, emu_frame_counter, frame_completed);

        if (video_recorder_is_recording())
        {
            video_recorder_add_audio(audio_buffer, sampleCount);
            if (frame_completed)
            {
                if (video_recording_output)
                    emu_video_recording_frame_pending = true;
                else
                    video_recorder_add_video((const u8*)emu_frame_buffer, rt_info.screen_width, rt_info.screen_height, 3);
            }
        }
    }

    if ((sampleCount > 0) && !gearboy->IsPaused())
    {
        bool sync_audio = emu_audio_sync && (!emu_link_cable_is_active() || link_cable_manager->IsPacingPeer());
        sound_queue_write(audio_buffer, sampleCount, sync_audio, emu_audio_rate_control, emu_audio_ratio, !emu_audio_sync);
    }
    else if (gearboy->IsPaused())
    {
        int silence_count = GB_AUDIO_QUEUE_SIZE;
        memset(audio_buffer, 0, silence_count * sizeof(s16));
        sound_queue_write(audio_buffer, silence_count, false);
    }
    // Mouse tilt decay: gradually return to center each frame
    if (config_emulator.tilt_source == 1)
    {
        const float decay = 0.70f;
        tilt_x *= decay;
        tilt_y *= decay;
        if (tilt_x > -0.01f && tilt_x < 0.01f)
            tilt_x = 0.0f;
        if (tilt_y > -0.01f && tilt_y < 0.01f)
            tilt_y = 0.0f;
        gearboy->SetAccelerometer((double)tilt_x, (double)tilt_y);
    }
}

static void reset_rewind_timing(void)
{
    rewind_last_counter = 0;
    rewind_pop_accumulator = 0.0;
}

static int get_rewind_pop_budget(void)
{
    Uint64 now = SDL_GetPerformanceCounter();

    if (rewind_last_counter == 0)
    {
        rewind_last_counter = now;
        return 0;
    }

    double elapsed = (double)(now - rewind_last_counter) / (double)SDL_GetPerformanceFrequency();
    rewind_last_counter = now;

    if (elapsed < 0.0)
        elapsed = 0.0;
    else if (elapsed > 0.25)
        elapsed = 0.25;

    int frames_per_snapshot = rewind_get_frames_per_snapshot();
    if (frames_per_snapshot < 1)
        frames_per_snapshot = 1;

    double snapshots_per_second = (60.0 * (double)config_rewind.speed) / (double)frames_per_snapshot;
    rewind_pop_accumulator += elapsed * snapshots_per_second;

    int to_pop = (int)rewind_pop_accumulator;
    if (to_pop > 0)
        rewind_pop_accumulator -= (double)to_pop;

    return to_pop;
}

void emu_key_pressed(Gameboy_Keys key, int player)
{
    gearboy->KeyPressed(key, player);
}

void emu_key_released(Gameboy_Keys key, int player)
{
    gearboy->KeyReleased(key, player);
}

void emu_pause(void)
{
    gearboy->Pause(true);
}

void emu_resume(void)
{
    gearboy->Pause(false);
}

bool emu_is_paused(void)
{
    return gearboy->IsPaused();
}

bool emu_is_debug_idle(void)
{
    return config_debug.debug && (emu_debug_command == Debug_Command_None);
}
bool emu_is_empty(void)
{
    if (loading_state.load() != Loading_State_None)
        return true;
    return !gearboy->GetCartridge()->IsLoadedROM();
}

void emu_save_persistent_data(void)
{
    save_ram();
}

void emu_reset(bool force_dmg, Cartridge::CartridgeTypes mbc, bool force_gba, bool save_persistent_data)
{
    if (loading_state.load() != Loading_State_None)
        return;

    gui_debug_trace_logger_reset("reset");
    events_reset_ps2_keys();
    set_debug_start_state();
    emu_debug_step_frames_pending = 0;
    emu_debug_pc_changed = true;
    emu_frame_counter = 0;
    reset_buffers();
    reset_rewind_timing();
    emu_audio_reset();
    if (save_persistent_data)
        emu_save_persistent_data();
    gearboy->SetSGBEnabled(config_emulator.sgb);
    gearboy->SetSGBAllGames(config_emulator.sgb_all_games);
    gearboy->ResetROM(force_dmg, mbc, force_gba);
    load_ram();
    rewind_reset();
}

void emu_audio_volume(float volume)
{
    gearboy->SetSoundVolume(volume);
}

void emu_audio_mute(bool mute)
{
    gearboy->SetSoundMute(mute);
}

void emu_audio_set_master_volume(float volume)
{
    gearboy->SetSoundVolume(volume);
}

void emu_audio_reset(void)
{
    if (sound_queue_is_open())
        sound_queue_flush();
    else
        emu_audio_restart();
}

void emu_audio_restart(void)
{
    if (!host_audio_enabled)
        return;

    sound_queue_stop();
    sound_queue_start(GB_AUDIO_SAMPLE_RATE, 2, GB_AUDIO_QUEUE_SIZE, config_audio.buffer_count);
}

bool emu_is_audio_open(void)
{
    return sound_queue_is_open();
}

void emu_dmg_palette(GB_Color& c1, GB_Color& c2, GB_Color& c3, GB_Color& c4)
{
    gearboy->SetDMGPalette(c1, c2, c3, c4);
}

void emu_dmg_predefined_palette(int palette)
{
    GB_Color* p = NULL;

    switch (palette)
    {
        case 0:
            p = original_palette;
            break;
        case 1:
            p = sharp_palette;
            break;
        case 2:
            p = bw_palette;
            break;
        case 3:
            p = autumn_palette;
            break;
        case 4:
            p = soft_palette;
            break;
        case 5:
            p = slime_palette;
            break;
        case 11:
            p = frost_palette;
            break;
        case 12:
            p = jade_palette;
            break;
        case 13:
            p = sunset_palette;
            break;
    }

    if (p)
        gearboy->SetDMGPalette(p[0], p[1], p[2], p[3]);
}

void emu_dmg_predefined_palette_override(int palette)
{
    dmg_palette_override = palette;
    apply_dmg_palette_override();
}

static void apply_dmg_palette_override(void)
{
    if (dmg_palette_override >= 0)
        emu_dmg_predefined_palette(dmg_palette_override);
}

bool emu_is_cgb(void)
{
    return gearboy->GetCartridge()->IsCGB();
}

void emu_save_ram(const char* file_path)
{
    if (!emu_is_empty())
        gearboy->SaveRam(file_path, true);
}

void emu_load_ram(const char* file_path, bool force_dmg, Cartridge::CartridgeTypes mbc, bool force_gba)
{
    if (!emu_is_empty())
    {
        reset_mcp_audio();

        emu_link_cable_stop();
        gui_debug_trace_logger_reset("media_change");
        events_reset_ps2_keys();
        save_ram();
        gearboy->SetSGBEnabled(config_emulator.sgb);
        gearboy->SetSGBAllGames(config_emulator.sgb_all_games);
        gearboy->ResetROM(force_dmg, mbc, force_gba);
        gearboy->LoadRam(file_path, true);
        rewind_reset();
    }
}

static const char* get_configurated_dir(int option, const char* path)
{
    switch ((Directory_Location)option)
    {
        default:
        case Directory_Location_Default:
            return config_root_path;
        case Directory_Location_ROM:
            return NULL;
        case Directory_Location_Custom:
            return path;
    }
}

bool emu_save_state_slot(int index)
{
    if (emu_is_empty())
        return false;

    const char* dir = get_configurated_dir(config_emulator.savestates_dir_option, config_emulator.savestates_path.c_str());
    bool saved = gearboy->SaveState(dir, index, true);
    if (saved && index > 0)
        update_savestates_data();
    return saved;
}

bool emu_load_state_slot(int index)
{
    if (emu_is_empty())
        return false;

    const char* dir = get_configurated_dir(config_emulator.savestates_dir_option, config_emulator.savestates_path.c_str());
    GB_SaveState_Header header = {};
    if (index == 0 && !gearboy->GetSaveStateHeader(index, dir, &header))
        return false;

    emu_link_cable_stop();
    if (!gearboy->LoadState(dir, index, false))
        return false;

    if (index == 0 && emu_is_paused() && gearboy->IsSGB())
    {
        gearboy->SetSGBBorder(config_emulator.sgb_border);
        emu_render_current_frame();
    }
    else if (index == 0 && emu_is_paused() && header.screenshot_size > 0)
    {
        GB_RuntimeInfo runtime;
        gearboy->GetRuntimeInfo(runtime);
        if (header.screenshot_width == runtime.screen_width && header.screenshot_height == runtime.screen_height &&
            header.screenshot_size == (u32)(runtime.screen_width * runtime.screen_height * 3))
        {
            GB_SaveState_Screenshot screenshot = {};
            screenshot.data = reinterpret_cast<u8*>(emu_frame_buffer);
            screenshot.size = header.screenshot_size;
            gearboy->GetSaveStateScreenshot(index, dir, &screenshot);
        }
    }

    emu_debug_state_restored();
    events_sync_input();
    rewind_reset();
    return true;
}

bool emu_save_state_file(const char* file_path)
{
    if (emu_is_empty())
        return false;

    return gearboy->SaveState(file_path, -1, true);
}

bool emu_load_state_file(const char* file_path)
{
    if (emu_is_empty())
        return false;

    emu_link_cable_stop();

    if (!gearboy->LoadState(file_path, -1, false))
        return false;

    emu_debug_state_restored();
    events_sync_input();
    rewind_reset();
    return true;
}

void update_savestates_data(void)
{
    emu_savestates_generation++;

    for (int i = 0; i < 5; i++)
    {
        emu_savestates[i].rom_name[0] = 0;
        SafeDeleteArray(emu_savestates_screenshots[i].data);
        emu_savestates_screenshots[i].width = 0;
        emu_savestates_screenshots[i].height = 0;
        emu_savestates_screenshots[i].size = 0;
    }

    if (emu_is_empty())
        return;

    const char* dir = get_configurated_dir(config_emulator.savestates_dir_option, config_emulator.savestates_path.c_str());

    for (int i = 0; i < 5; i++)
    {
        if (!gearboy->GetSaveStateHeader(i + 1, dir, &emu_savestates[i]))
            continue;

        if (emu_savestates[i].screenshot_size > 0)
        {
            emu_savestates_screenshots[i].data = new u8[emu_savestates[i].screenshot_size];
            emu_savestates_screenshots[i].size = emu_savestates[i].screenshot_size;
            bool loaded = gearboy->GetSaveStateScreenshot(i + 1, dir, &emu_savestates_screenshots[i]);
            size_t expected_size = (size_t)emu_savestates_screenshots[i].width * emu_savestates_screenshots[i].height * 3;

            if (!loaded || (emu_savestates_screenshots[i].size != expected_size))
                SafeDeleteArray(emu_savestates_screenshots[i].data);
        }
    }
}

void emu_add_cheat(const char* cheat)
{
    gearboy->SetCheat(cheat);
}

void emu_clear_cheats(void)
{
    gearboy->ClearCheats();
}

void emu_get_info(char* info, int buffer_size)
{
    if (!emu_is_empty())
    {
        Cartridge* cart = gearboy->GetCartridge();
        snprintf(info, buffer_size, "File Name: %s\nMBC: %s\nGame Boy Color: %s\nSuper Game Boy: %s\nCartridge Name: %s\nVersion: %d\nChecksum: %s\nROM Banks: %d\nRAM Banks: %d\nBattery: %s\nRTC: %s\nRumble: %s\n",
            cart->GetFileName(), get_mbc(cart->GetType()), cart->IsCGB()?"YES":"NO", cart->IsSGB()?"YES":"NO",
            cart->GetName(), cart->GetVersion(), cart->IsValidROM()?"VALID":"FAILED",
            cart->GetROMBankCount(), cart->GetRAMBankCount(), cart->HasBattery()?"YES":"NO",
            cart->IsRTCPresent()?"YES":"NO", cart->IsRumblePresent()?"YES":"NO");
    }
    else
    {
        snprintf(info, buffer_size, "No data!");
    }
}

double emu_get_frame_rate(void)
{
    if (!IsValidPointer(gearboy))
        return 60.0;

    GB_RuntimeInfo runtime;
    gearboy->GetRuntimeInfo(runtime);

    return runtime.fps;
}

GearboyCore* emu_get_core(void)
{
    return gearboy;
}

void emu_color_correction(bool correction)
{
    gearboy->EnableColorCorrection(correction);
}

void emu_video_no_sprite_limit(bool enabled)
{
    gearboy->GetVideo()->SetNoSpriteLimit(enabled);
}

void emu_debug_state_restored(void)
{
    reset_mcp_audio();

    emu_get_core()->GetProcessor()->ResetDebuggerExecutionState();
    emu_debug_command = Debug_Command_None;
    emu_debug_step_frames_pending = 0;
    emu_debug_pc_changed = true;
}

void emu_debug_step_over(void)
{
    emu_debug_step_frames_pending = 0;
    Processor* processor = emu_get_core()->GetProcessor();
    Processor::ProcessorState* proc_state = processor->GetState();
    Memory* memory = emu_get_core()->GetMemory();
    u16 pc = proc_state->PC->GetValue();
    GB_Disassembler_Record* record = memory->GetDisassemblerRecord(pc);

    if (IsValidPointer(record) && record->subroutine)
    {
        u16 return_address = pc + record->size;
        processor->AddRunToBreakpoint(return_address);
        emu_debug_command = Debug_Command_Continue;
    }
    else
    {
        debug_step_instruction();
        return;
    }

    gearboy->Pause(false);
}

void emu_debug_step_into(void)
{
    debug_step_instruction();
}

void emu_debug_step_out(void)
{
    emu_debug_step_frames_pending = 0;
    Processor* processor = emu_get_core()->GetProcessor();
    std::stack<Processor::GB_CallStackEntry>* call_stack = processor->GetDisassemblerCallStack();

    if (call_stack->size() > 0)
    {
        Processor::GB_CallStackEntry entry = call_stack->top();
        u16 return_address = entry.back;
        processor->AddRunToBreakpoint(return_address);
        emu_debug_command = Debug_Command_Continue;
    }
    else
    {
        debug_step_instruction();
        return;
    }

    gearboy->Pause(false);
}

void emu_debug_step_frame(void)
{
    emu_debug_step_frames(1);
}

void emu_debug_step_frames(int frames)
{
    if (frames < 1)
        frames = 1;

    gearboy->Pause(false);
    gearboy->GetProcessor()->ClearRunToBreakpoint();
    emu_debug_step_frames_pending += frames;
    emu_debug_command = Debug_Command_StepFrame;
}

void emu_debug_break(void)
{
    gearboy->Pause(false);
    gearboy->GetProcessor()->ClearRunToBreakpoint();
    emu_debug_step_frames_pending = 0;
    if (emu_debug_command == Debug_Command_Continue || emu_debug_command == Debug_Command_StepFrame)
    {
        emu_debug_command = Debug_Command_Step;
    }
}

void emu_debug_continue(void)
{
    gearboy->Pause(false);
    emu_debug_step_frames_pending = 0;
    emu_debug_command = Debug_Command_Continue;
}

void emu_debug_enable(void)
{
    if (config_debug.debug)
        return;

    config_debug.debug = true;
    emu_debug_step_frames_pending = 0;

    if (emu_is_paused())
    {
        gearboy->Pause(false);
        emu_debug_command = Debug_Command_None;
    }
    else
        emu_debug_command = Debug_Command_Continue;
}

void emu_debug_override_start(bool paused)
{
    debug_start_override = true;
    debug_start_override_paused = paused;
}

void emu_debug_clear_start_override(void)
{
    debug_start_override = false;
}

bool emu_get_start_paused(void)
{
    return debug_start_override ? debug_start_override_paused : config_emulator.start_paused;
}

static void set_debug_start_state(void)
{
    bool paused = emu_get_start_paused();

    emu_debug_command = (config_debug.debug && !paused) ? Debug_Command_Continue : Debug_Command_None;
    emu_debug_step_frames_pending = 0;
}

void emu_set_disassembler_syntax(int syntax)
{
#if !defined(GEARBOY_DISABLE_DISASSEMBLER)
    if (IsValidPointer(gearboy))
        gearboy->GetProcessor()->SetDisassemblerSyntax((GB_Disassembler_Syntax)syntax);
#else
    UNUSED(syntax);
#endif
}

void emu_load_bootrom_dmg(const char* file_path)
{
    gearboy->GetMemory()->LoadBootromDMG(file_path);
}

void emu_load_bootrom_gbc(const char* file_path)
{
    gearboy->GetMemory()->LoadBootromGBC(file_path);
}

void emu_load_sgb_bios(const char* file_path)
{
    gearboy->GetSGB()->LoadBIOS(file_path);
}

void emu_enable_bootrom_dmg(bool enable)
{
    gearboy->GetMemory()->EnableBootromDMG(enable);
}

void emu_enable_bootrom_gbc(bool enable)
{
    gearboy->GetMemory()->EnableBootromGBC(enable);
}

bool emu_save_screenshot(const char* file_path)
{
    if (!gearboy->GetCartridge()->IsLoadedROM())
        return false;
    GB_RuntimeInfo rt_info;
    gearboy->GetRuntimeInfo(rt_info);
    Log("Saving screenshot to %s", file_path);
    return stbi_write_png(file_path, rt_info.screen_width, rt_info.screen_height, 3, emu_frame_buffer,
        rt_info.screen_width * 3) != 0;
}

bool emu_save_sprite(const char* file_path, int index, bool checkerboard)
{
    if (!gearboy->GetCartridge()->IsLoadedROM())
        return false;

    update_debug_oam_buffers();

    Memory* memory = gearboy->GetMemory();
    u8 lcdc = memory->Retrieve(0xFF40);
    bool sprites_16 = IsSetBit(lcdc, 2);
    int height = sprites_16 ? 16 : 8;

    u8* buffer = emu_debug_oam_buffers[index];
    u8 checker_buffer[8 * 16 * 4];

    if (checkerboard)
    {
        draw_sprite_checkerboard(buffer, checker_buffer, 8, height);
        buffer = checker_buffer;
    }

    if (!stbi_write_png(file_path, 8, height, 4, buffer, 8 * 4))
        return false;

    Log("Sprite saved to %s", file_path);
    return true;
}

void emu_set_accelerometer(float x, float y, bool absolute)
{
    if (absolute)
    {
        tilt_x = CLAMP(x, -4.0f, 4.0f);
        tilt_y = CLAMP(y, -4.0f, 4.0f);
    }
    else
    {
        tilt_x += x;
        tilt_y += y;
        tilt_x = CLAMP(tilt_x, -4.0f, 4.0f);
        tilt_y = CLAMP(tilt_y, -4.0f, 4.0f);
    }
    gearboy->SetAccelerometer((double)tilt_x, (double)tilt_y);
}

bool emu_save_background(const char* file_path)
{
    if (!gearboy->GetCartridge()->IsLoadedROM())
        return false;

    update_debug_background_buffer();
    generate_24bit_buffer(emu_debug_background_buffer, debug_background_buffer_565, 256 * 256);

    if (!stbi_write_png(file_path, 256, 256, 3, emu_debug_background_buffer, 256 * 3))
        return false;

    Log("Background saved to %s", file_path);
    return true;
}

bool emu_save_tiles(const char* file_path)
{
    if (!gearboy->GetCartridge()->IsLoadedROM())
        return false;

    update_debug_tile_buffers();

    for (int b = 0; b < 2; b++)
        generate_24bit_buffer(emu_debug_tile_buffers[b], debug_tile_buffers_565[b], 16 * 24 * 64);

    int width = 16 * 8;
    int height = 24 * 8;
    int total_pixels = width * height;
    GB_Color* combined = new GB_Color[total_pixels * 2];

    for (int y = 0; y < height; y++)
    {
        memcpy(&combined[y * width * 2], &emu_debug_tile_buffers[0][y * width], width * sizeof(GB_Color));
        memcpy(&combined[y * width * 2 + width], &emu_debug_tile_buffers[1][y * width], width * sizeof(GB_Color));
    }

    bool saved = stbi_write_png(file_path, width * 2, height, 3, combined, width * 2 * 3) != 0;

    delete[] combined;

    if (!saved)
        return false;

    Log("Tiles saved to %s", file_path);
    return true;
}

bool emu_save_sgb_border(const char* file_path)
{
    if (!gearboy->GetCartridge()->IsLoadedROM() || !gearboy->IsSGB())
        return false;

    SGB* sgb = gearboy->GetSGB();
    const SGB::Border* border = sgb->GetBorder();
    const u16* eff = sgb->GetEffectivePalettes();

    int w = 256, h = 224;
    u8* pixels = new u8[w * h * 3];
    memset(pixels, 0, w * h * 3);

    u16 gc0 = eff[0];
    u8 gc0_r = ((gc0) & 0x1F) * 255 / 31;
    u8 gc0_g = ((gc0 >> 5) & 0x1F) * 255 / 31;
    u8 gc0_b = ((gc0 >> 10) & 0x1F) * 255 / 31;

    for (int ty = 0; ty < 28; ty++)
    {
        for (int tx = 0; tx < 32; tx++)
        {
            u16 entry = border->map[tx + ty * 32];
            if (entry & 0x300) continue;

            u8 flipX = (entry & 0x4000) ? 0 : 7;
            u8 flipY = (entry & 0x8000) ? 7 : 0;
            u8 pal = (entry >> 10) & 3;
            int tileIdx = entry & 0xFF;

            for (int y = 0; y < 8; y++)
            {
                int base = tileIdx * 32 + (y ^ flipY) * 2;
                for (int x = 0; x < 8; x++)
                {
                    u8 bit = 1 << (x ^ flipX);
                    u8 color = ((border->tiles[base + 0 ] & bit) ? 1 : 0) |
                               ((border->tiles[base + 1 ] & bit) ? 2 : 0) |
                               ((border->tiles[base + 16] & bit) ? 4 : 0) |
                               ((border->tiles[base + 17] & bit) ? 8 : 0);

                    int px = tx * 8 + x;
                    int py = ty * 8 + y;
                    int idx = (py * w + px) * 3;

                    if (color == 0)
                    {
                        pixels[idx] = gc0_r; pixels[idx+1] = gc0_g; pixels[idx+2] = gc0_b;
                    }
                    else
                    {
                        u16 raw = border->palette[color + pal * 16];
                        pixels[idx + 0] = ((raw) & 0x1F) * 255 / 31;
                        pixels[idx + 1] = ((raw >> 5) & 0x1F) * 255 / 31;
                        pixels[idx + 2] = ((raw >> 10) & 0x1F) * 255 / 31;
                    }
                }
            }
        }
    }

    bool saved = stbi_write_png(file_path, w, h, 3, pixels, w * 3) != 0;
    SafeDeleteArray(pixels);

    if (!saved)
        return false;

    Log("SGB border saved to %s", file_path);
    return true;
}

bool emu_save_sgb_tiles(const char* file_path, int palette)
{
    if (!gearboy->GetCartridge()->IsLoadedROM() || !gearboy->IsSGB())
        return false;

    SGB* sgb = gearboy->GetSGB();
    const SGB::Border* border = sgb->GetBorder();
    const u16* eff = sgb->GetEffectivePalettes();

    u16 gc0 = eff[0];
    u8 gc0_r = ((gc0) & 0x1F) * 255 / 31;
    u8 gc0_g = ((gc0 >> 5) & 0x1F) * 255 / 31;
    u8 gc0_b = ((gc0 >> 10) & 0x1F) * 255 / 31;

    int w = 16 * 8, h = 16 * 8;
    u8* pixels = new u8[w * h * 3];
    memset(pixels, 0, w * h * 3);

    for (int ty = 0; ty < 16; ty++)
    {
        for (int tx = 0; tx < 16; tx++)
        {
            int tileIdx = ty * 16 + tx;
            for (int y = 0; y < 8; y++)
            {
                int base = tileIdx * 32 + y * 2;
                for (int x = 0; x < 8; x++)
                {
                    u8 bit = 1 << (7 - x);
                    u8 color = ((border->tiles[base + 0 ] & bit) ? 1 : 0) |
                               ((border->tiles[base + 1 ] & bit) ? 2 : 0) |
                               ((border->tiles[base + 16] & bit) ? 4 : 0) |
                               ((border->tiles[base + 17] & bit) ? 8 : 0);

                    int px = tx * 8 + x;
                    int py = ty * 8 + y;
                    int idx = (py * w + px) * 3;

                    if (color == 0)
                    {
                        pixels[idx] = gc0_r; pixels[idx+1] = gc0_g; pixels[idx+2] = gc0_b;
                    }
                    else
                    {
                        u16 raw = border->palette[color + palette * 16];
                        pixels[idx + 0] = ((raw) & 0x1F) * 255 / 31;
                        pixels[idx + 1] = ((raw >> 5) & 0x1F) * 255 / 31;
                        pixels[idx + 2] = ((raw >> 10) & 0x1F) * 255 / 31;
                    }
                }
            }
        }
    }

    bool saved = stbi_write_png(file_path, w, h, 3, pixels, w * 3) != 0;
    SafeDeleteArray(pixels);

    if (!saved)
        return false;

    Log("SGB tiles saved to %s", file_path);
    return true;
}

bool emu_start_vgm_recording(const char* file_path)
{
    if (!gearboy->GetCartridge()->IsLoadedROM())
        return false;
    if (gearboy->GetAudio()->IsVgmRecording())
        emu_stop_vgm_recording();
    VgmMetadata metadata;
    metadata.system_name = "Nintendo Game Boy";
    if (gearboy->IsSGB())
        metadata.system_name = "Nintendo Super Game Boy";
    else if (gearboy->IsCGB())
        metadata.system_name = "Nintendo Game Boy Color";

    metadata.game_name = gearboy->GetCartridge()->GetFileName();
    metadata.comment = "Created with " GEARBOY_TITLE " " GEARBOY_VERSION;

    if (!gearboy->GetAudio()->StartVgmRecording(file_path, GEARBOY_MASTER_CLOCK_RATE, false, metadata))
        return false;

    Log("VGM recording started: %s", file_path);
    return true;
}

void emu_stop_vgm_recording(void)
{
    if (gearboy->GetAudio()->IsVgmRecording())
    {
        gearboy->GetAudio()->StopVgmRecording();
        Log("VGM recording stopped");
    }
}

bool emu_is_vgm_recording(void)
{
    return gearboy->GetAudio()->IsVgmRecording();
}

bool emu_start_video_recording(const char* file_path)
{
    if (!gearboy->GetCartridge()->IsLoadedROM())
        return false;

    if (video_recorder_is_recording() && !emu_stop_video_recording())
        return false;

    GB_RuntimeInfo runtime;
    gearboy->GetRuntimeInfo(runtime);

    int width = 0;
    int height = 0;
    video_recording_output = ogl_renderer_get_output_size(&width, &height) && (width > 1) && (height > 1);
    emu_video_recording_frame_pending = false;

    if (video_recording_output)
    {
        width &= ~1;
        height &= ~1;
    }
    else
        get_video_recording_size(runtime, &width, &height);

    if (!video_recorder_start(file_path, width, height, emu_get_frame_rate(), GB_AUDIO_SAMPLE_RATE, (Video_Recorder_Quality)config_video.recording_quality))
        return false;

    Log("Video recording started: %s (%dx%d%s)", file_path, width, height, video_recording_output ? ", shader output" : "");
    return true;
}

bool emu_stop_video_recording(void)
{
    if (!video_recorder_is_recording())
        return false;

    ogl_renderer_flush_recording();
    if (!video_recorder_stop())
        return false;

    Log("Video recording stopped");
    return true;
}

bool emu_is_video_recording(void)
{
    return video_recorder_is_recording();
}

static void get_video_recording_size(const GB_RuntimeInfo& runtime, int* width, int* height)
{
    int selected_ratio = config_debug.debug ? 0 : config_video.ratio;
    float ratio = 0.0f;

    if (config_video.recording_ratio > 0)
        selected_ratio = config_video.recording_ratio - 1;

    switch (selected_ratio)
    {
        case 1:
            ratio = 4.0f / 3.0f;
            break;
        case 2:
            ratio = 16.0f / 9.0f;
            break;
        case 3:
            ratio = 16.0f / 10.0f;
            break;
        default:
            ratio = (float)runtime.screen_width / (float)runtime.screen_height;
    }

    *height = runtime.screen_height * config_video.recording_scale;
    *width = (int)roundf((float)*height * ratio);
    *width += *width & 1;
    *height += *height & 1;
}

int emu_get_screenshot_png(unsigned char** out_buffer)
{
    if (!gearboy->GetCartridge()->IsLoadedROM())
        return 0;

    GB_RuntimeInfo rt_info;
    gearboy->GetRuntimeInfo(rt_info);
    int stride = rt_info.screen_width * 3;
    int len = 0;

    *out_buffer = stbi_write_png_to_mem((const unsigned char*)emu_frame_buffer, stride,
                                         rt_info.screen_width, rt_info.screen_height,
                                         3, &len);

    return len;
}

int emu_get_sprite_png(int sprite_index, bool checkerboard, unsigned char** out_buffer)
{
    if (!gearboy->GetCartridge()->IsLoadedROM())
        return 0;

    if (sprite_index < 0 || sprite_index > 39)
        return 0;

    update_debug_oam_buffers();

    Memory* memory = gearboy->GetMemory();
    u8 lcdc = memory->Retrieve(0xFF40);
    bool sprites_16 = IsSetBit(lcdc, 2);
    int height = sprites_16 ? 16 : 8;

    u8* buffer = emu_debug_oam_buffers[sprite_index];

    if (!buffer)
        return 0;

    u8 checker_buffer[8 * 16 * 4];

    if (checkerboard)
    {
        draw_sprite_checkerboard(buffer, checker_buffer, 8, height);
        buffer = checker_buffer;
    }

    int len = 0;
    *out_buffer = stbi_write_png_to_mem(buffer, 8 * 4, 8, height, 4, &len);

    return len;
}

void emu_mcp_set_transport(int mode, int tcp_port, const char* tcp_address)
{
    if (mcp_manager)
    mcp_manager->SetTransportMode((McpTransportMode)mode, tcp_port, tcp_address);
}

void emu_mcp_start(void)
{
    if (mcp_manager)
        mcp_manager->Start();
}

void emu_mcp_stop(void)
{
    if (mcp_manager)
        mcp_manager->Stop();
}

bool emu_mcp_is_running(void)
{
    return mcp_manager && mcp_manager->IsRunning();
}

int emu_mcp_get_transport_mode(void)
{
    return mcp_manager ? mcp_manager->GetTransportMode() : -1;
}

const char* emu_mcp_get_http_address(void)
{
    return mcp_manager ? mcp_manager->GetTcpAddress() : "";
}

int emu_mcp_get_http_port(void)
{
    return mcp_manager ? mcp_manager->GetTcpPort() : 0;
}

void emu_mcp_pump_commands(void)
{
    if (mcp_manager && mcp_manager->IsRunning())
        mcp_manager->PumpCommands(gearboy);
}

void emu_set_barcode_boy_mode(int mode)
{
    if (!gearboy || loading_state.load() != Loading_State_None)
        return;

    config_emulator.barcode_boy_mode = CLAMP(mode, 0, 2);

    bool barcode_was_enabled = gearboy->IsBarcodeBoyEnabled();
    gearboy->SetBarcodeBoyMode((GB_BarcodeBoyMode)config_emulator.barcode_boy_mode);

    if (config_emulator.barcode_boy_mode == GB_BarcodeBoyMode_Enabled &&
        config_emulator.ps2_keyboard_mode == GB_PS2KeyboardMode_Enabled)
    {
        config_emulator.ps2_keyboard_mode = GB_PS2KeyboardMode_Auto;
        gearboy->SetPS2KeyboardMode(GB_PS2KeyboardMode_Auto);
    }

    if (barcode_was_enabled != gearboy->IsBarcodeBoyEnabled())
    {
        events_reset_ps2_keys();
        rewind_reset();
    }
}

GB_BarcodeBoyResult emu_scan_barcode(const char* barcode)
{
    return emu_is_empty() ? GB_BarcodeBoyResult_Unavailable : gearboy->ScanBarcode(barcode);
}

void emu_set_ps2_keyboard_mode(int mode)
{
    if (!gearboy || loading_state.load() != Loading_State_None)
        return;

    config_emulator.ps2_keyboard_mode = CLAMP(mode, 0, 2);

    bool keyboard_was_enabled = gearboy->IsPS2KeyboardEnabled();
    gearboy->SetPS2KeyboardMode((GB_PS2KeyboardMode)config_emulator.ps2_keyboard_mode);

    if (config_emulator.ps2_keyboard_mode == GB_PS2KeyboardMode_Enabled &&
        config_emulator.barcode_boy_mode == GB_BarcodeBoyMode_Enabled)
    {
        config_emulator.barcode_boy_mode = GB_BarcodeBoyMode_Auto;
        gearboy->SetBarcodeBoyMode(GB_BarcodeBoyMode_Auto);
    }

    if (keyboard_was_enabled != gearboy->IsPS2KeyboardEnabled())
    {
        events_reset_ps2_keys();
        rewind_reset();
    }
}

bool emu_ps2_keyboard_is_enabled(void)
{
    return gearboy && !emu_is_empty() && gearboy->IsPS2KeyboardEnabled();
}

bool emu_queue_ps2_scan_codes(const u8* codes, unsigned count, u16 key, bool down)
{
    return emu_ps2_keyboard_is_enabled() && gearboy->QueuePS2KeyboardScanCodes(codes, count, key, down);
}

bool emu_link_cable_connect(int session)
{
    if (!link_cable_manager)
        return false;

    config_emulator.ffwd = false;
    config_audio.sync = true;

    rewind_reset();

    bool started = link_cable_manager->Connect((u8)session, gearboy->GetLinkCableCycle());
    emu_link_cable_pump();

    return started;
}

void emu_link_cable_stop(void)
{
    if (loading_state.load() != Loading_State_None)
        return;

    if (link_cable_manager)
        link_cable_manager->Stop();

    if (gearboy && link_cable_applied)
    {
        gearboy->SetLinkCableConnected(false);
        link_cable_applied = false;
    }
}

void emu_link_cable_pump(void)
{
    if (!link_cable_manager || !gearboy)
        return;

    bool cable_connected = link_cable_manager->IsCableConnected();

    if (cable_connected != link_cable_applied && loading_state.load() == Loading_State_None)
    {
        events_reset_ps2_keys();
        gearboy->SetLinkCableConnected(cable_connected);
        link_cable_applied = cable_connected;
    }
}

bool emu_link_cable_is_active(void)
{
    return link_cable_manager && link_cable_manager->IsActive();
}

bool emu_link_cable_is_cable_connected(void)
{
    return link_cable_manager && link_cable_manager->IsCableConnected();
}

LinkCableStatus emu_link_cable_get_status(void)
{
    if (link_cable_manager)
        return link_cable_manager->GetStatus();

    LinkCableStatus status = {};
    status.mode = LinkCableModeDisabled;
    return status;
}

void emu_link_cable_reset_metrics(void)
{
    if (link_cable_manager)
        link_cable_manager->ResetMetrics();
}

void emu_link_cable_set_normal_barrier_stall_us(u32 stall_us)
{
    if (link_cable_manager)
        link_cable_manager->SetNormalBarrierStallUs(stall_us);
}

static void link_cable_state_callback(u64 cycle, u8 sb, u8 sc, GB_SerialEvent, void* user_data)
{
    LinkCableManager* manager = (LinkCableManager*)user_data;

    if (manager)
        manager->PublishPortState(cycle, sb, sc);
}

static void link_cable_start_callback(u64 request_cycle, u64 first_shift_cycle, u32 bit_cycles,
    u8 outgoing_byte, u32 transfer_id, u8* incoming_byte, void* user_data)
{
    LinkCableManager* manager = (LinkCableManager*)user_data;

    if (manager)
    {
        manager->StartTransfer(request_cycle, first_shift_cycle, bit_cycles,
            outgoing_byte, transfer_id, incoming_byte);
    }
}

static bool link_cable_poll_callback(u64 current_cycle, GB_LinkCableTransfer* transfer, void* user_data)
{
    LinkCableManager* manager = (LinkCableManager*)user_data;
    return manager ? manager->PollTransfer(current_cycle, transfer) : false;
}

static void link_cable_sync_callback(u64 cycle, u32 promise_cycles, void* user_data)
{
    LinkCableManager* manager = (LinkCableManager*)user_data;

    if (manager)
        manager->Synchronize(cycle, promise_cycles);
}

static void reset_mcp_audio(void)
{
    if (emu_mcp_is_running())
        mcp_manager->GetAudio().Reset();
}

static void reset_buffers(void)
{
    reset_mcp_audio();

    for (int i = 0; i < SGB_SCREEN_WIDTH * SGB_SCREEN_HEIGHT; i++)
    {
        emu_frame_buffer[i].red = 0;
        emu_frame_buffer[i].green = 0;
        emu_frame_buffer[i].blue = 0;
        frame_buffer_565[i] = 0;
    }
    for (int i = 0; i < AUDIO_BUFFER_SIZE; i++)
        audio_buffer[i] = 0;
}

static void save_ram(void)
{
    const char* dir = get_configurated_dir(config_emulator.savefiles_dir_option, config_emulator.savefiles_path.c_str());
    if (dir != NULL)
        gearboy->SaveRam(dir);
    else
        gearboy->SaveRam();
}

static void load_ram(void)
{
    const char* dir = get_configurated_dir(config_emulator.savefiles_dir_option, config_emulator.savefiles_path.c_str());
    if (dir != NULL)
        gearboy->LoadRam(dir);
    else
        gearboy->LoadRam();
}

static void generate_24bit_buffer(GB_Color* dest, u16* src, int size)
{
    for (int i = 0; i < size; i++)
    {
        dest[i].red = (((src[i] >> 11) & 0x1F) * 255 + 15) / 31;
        dest[i].green = (((src[i] >> 5) & 0x3F) * 255 + 31) / 63;
        dest[i].blue = ((src[i] & 0x1F) * 255 + 15) / 31;
    }
}

static const char* get_mbc(Cartridge::CartridgeTypes type)
{
    switch (type)
    {
        case Cartridge::CartridgeNoMBC:
            return "ROM Only";
        case Cartridge::CartridgeMBC1:
            return "MBC 1";
        case Cartridge::CartridgeMBC1Multi:
            return "MBC 1 Multi 64";
        case Cartridge::CartridgeMBC2:
            return "MBC 2";
        case Cartridge::CartridgeMBC3:
            return "MBC 3";
        case Cartridge::CartridgeMBC5:
            return "MBC 5";
        case Cartridge::CartridgeMBC6:
            return "MBC 6";
        case Cartridge::CartridgeHuC1:
            return "HuC 1";
        case Cartridge::CartridgeHuC3:
            return "HuC 3";
        case Cartridge::CartridgeMMM01:
            return "MMM01";
        case Cartridge::CartridgeCamera:
            return "Camera";
        case Cartridge::CartridgeMBC7:
            return "MBC 7";
        case Cartridge::CartridgeTAMA5:
            return "TAMA5";
        case Cartridge::CartridgeWisdomTree:
            return "Wisdom Tree";
        case Cartridge::CartridgeM161:
            return "M161";
        case Cartridge::CartridgeSachenMMC1:
            return "Sachen MMC1";
        case Cartridge::CartridgeSachenMMC2:
            return "Sachen MMC2";
        case Cartridge::CartridgePKJD:
            return "PKJD";
        case Cartridge::CartridgeBungEMS:
            return "Bung/EMS";
        case Cartridge::CartridgePoke2in1:
            return "Poke 2-in-1";
        case Cartridge::CartridgeRocket:
            return "Rocket Games";
        case Cartridge::CartridgeBHGOS:
            return "BHGOS";
        case Cartridge::CartridgeLiCheng:
            return "Li Cheng";
        case Cartridge::CartridgeNTNew:
            return "NT newer";
        case Cartridge::CartridgeGGB81:
            return "GGB81";
        case Cartridge::CartridgeHitek:
            return "Hitek";
        case Cartridge::CartridgeVF001:
            return "VF001";
        case Cartridge::CartridgeVF001A:
            return "VF001 (SL)";
        case Cartridge::CartridgeSintax:
            return "Sintax";
        case Cartridge::CartridgeNTOld1:
            return "NT old 1";
        case Cartridge::CartridgeNTOld2:
            return "NT old 2";
        case Cartridge::CartridgeNotSupported:
            return "Not Supported";
        default:
            return "Undefined";
    }
}

static void debug_step_instruction(void)
{
    emu_debug_step_frames_pending = 0;
    emu_debug_command = Debug_Command_Step;
    gearboy->Pause(false);
}

static void init_debug(void)
{
    debug_background_buffer_565 = new u16[256 * 256];
    emu_debug_background_buffer = new GB_Color[256 * 256];

    for (int b = 0; b < 2; b++)
    {
        debug_tile_buffers_565[b] = new u16[16 * 24 * 64];
        emu_debug_tile_buffers[b] = new GB_Color[16 * 24 * 64];
        memset(debug_tile_buffers_565[b], 0, 16 * 24 * 64 * sizeof(u16));
        memset(emu_debug_tile_buffers[b], 0, 16 * 24 * 64 * sizeof(GB_Color));
    }

    for (int s = 0; s < 40; s++)
    {
        emu_debug_oam_buffers[s] = new u8[8 * 16 * 4];
        memset(emu_debug_oam_buffers[s], 0, 8 * 16 * 4);
    }

    memset(frame_buffer_565, 0, SGB_SCREEN_WIDTH * SGB_SCREEN_HEIGHT * sizeof(u16));
    memset(emu_frame_buffer, 0, SGB_SCREEN_WIDTH * SGB_SCREEN_HEIGHT * sizeof(GB_Color));
    memset(debug_background_buffer_565, 0, 256 * 256 * sizeof(u16));
    memset(emu_debug_background_buffer, 0, 256 * 256 * sizeof(GB_Color));
}

static void update_debug(void)
{
    if (config_debug.show_video_nametable)
    {
        update_debug_background_buffer();
        generate_24bit_buffer(emu_debug_background_buffer, debug_background_buffer_565, 256 * 256);
    }

    if (config_debug.show_video_tiles)
    {
        update_debug_tile_buffers();
        for (int b = 0; b < 2; b++)
            generate_24bit_buffer(emu_debug_tile_buffers[b], debug_tile_buffers_565[b], 16 * 24 * 64);
    }

    if (config_debug.show_video_sprites)
        update_debug_oam_buffers();
}

static void update_debug_background_buffer(void)
{
    Video* video = gearboy->GetVideo();
    Memory* memory = gearboy->GetMemory();
    u16* dmg_palette = gearboy->GetDMGInternalPalette();
    u8 lcdc = memory->Retrieve(0xFF40);
    bool is_cgb = gearboy->IsCGB();
    int tile_start_addr = emu_debug_background_tile_address >= 0 ? emu_debug_background_tile_address : IsSetBit(lcdc, 4) ? 0x8000 : 0x8800;
    int map_start_addr = emu_debug_background_map_address >= 0 ? emu_debug_background_map_address : (emu_debug_background_is_window ? (IsSetBit(lcdc, 6) ? 0x9C00 : 0x9800) : (IsSetBit(lcdc, 3) ? 0x9C00 : 0x9800));
    u8 palette = memory->Retrieve(0xFF47);
    PaletteMatrix bg_palettes = is_cgb ? video->GetCGBBackgroundPalettes() : NULL;
    bool signed_tile = (tile_start_addr == 0x8800);

    for (int tile_y = 0; tile_y < 32; tile_y++)
    {
        int map_row_addr = map_start_addr + (tile_y << 5);

        for (int tile_x = 0; tile_x < 32; tile_x++)
        {
            u16 map_tile_addr = map_row_addr + tile_x;
            int map_tile = 0;
            if (signed_tile)
            {
                map_tile = static_cast<s8>(memory->Retrieve(map_tile_addr));
                map_tile += 128;
            }
            else
                map_tile = memory->Retrieve(map_tile_addr);

            u8 cgb_tile_attr = is_cgb ? memory->ReadCGBLCDRAM(map_tile_addr, true) : 0;
            u8 cgb_tile_pal = cgb_tile_attr & 0x07;
            bool cgb_tile_bank = IsSetBit(cgb_tile_attr, 3);
            bool cgb_tile_xflip = IsSetBit(cgb_tile_attr, 5);
            bool cgb_tile_yflip = IsSetBit(cgb_tile_attr, 6);
            int map_tile_16 = map_tile << 4;

            for (int py = 0; py < 8; py++)
            {
                int final_py = cgb_tile_yflip ? (7 - py) : py;
                int tile_address = tile_start_addr + map_tile_16 + (final_py << 1);
                u8 byte1 = 0;
                u8 byte2 = 0;
                if (cgb_tile_bank)
                {
                    byte1 = memory->ReadCGBLCDRAM(tile_address, true);
                    byte2 = memory->ReadCGBLCDRAM(tile_address + 1, true);
                }
                else
                {
                    byte1 = memory->Retrieve(tile_address);
                    byte2 = memory->Retrieve(tile_address + 1);
                }

                int line = (tile_y << 3) + py;
                int line_width = line * 256;
                int base_x = tile_x << 3;

                for (int px = 0; px < 8; px++)
                {
                    int final_px = cgb_tile_xflip ? (7 - px) : px;
                    int bit = 0x1 << (7 - final_px);
                    int pixel_data = (byte1 & bit) ? 1 : 0;
                    pixel_data |= (byte2 & bit) ? 2 : 0;

                    int index = line_width + base_x + px;
                    if (is_cgb)
                    {
                        debug_background_buffer_565[index] = (*bg_palettes)[cgb_tile_pal][pixel_data][1];
                    }
                    else
                    {
                        u8 color = (palette >> (pixel_data << 1)) & 0x03;
                        debug_background_buffer_565[index] = dmg_palette[color];
                    }
                }
            }
        }
    }
}

static void update_debug_tile_buffers(void)
{
    Memory* memory = gearboy->GetMemory();
    Video* video = gearboy->GetVideo();
    u16* dmg_palette = gearboy->GetDMGInternalPalette();
    bool is_cgb = gearboy->IsCGB();
    PaletteMatrix bg_palettes = is_cgb ? video->GetCGBBackgroundPalettes() : NULL;
    PaletteMatrix sprite_palettes = is_cgb ? video->GetCGBSpritePalettes() : NULL;
    u8 palette = is_cgb ? 0 : memory->Retrieve(0xFF47 + emu_debug_tile_dmg_palette);

    for (int b = 0; b < 2; b++)
    {
        for (int tile = 0; tile < 384; tile++)
        {
            int tilex = tile & 0xF;
            int tiley = tile >> 4;
            int tile_address = 0x8000 + (tile << 4);

            for (int row = 0; row < 8; row++)
            {
                int row_address = tile_address + (row << 1);
                u8 byte1 = 0;
                u8 byte2 = 0;
                if (b == 0)
                {
                    byte1 = memory->Retrieve(row_address);
                    byte2 = memory->Retrieve(row_address + 1);
                }
                else
                {
                    byte1 = memory->ReadCGBLCDRAM(row_address, true);
                    byte2 = memory->ReadCGBLCDRAM(row_address + 1, true);
                }

                int pixel_base = ((tiley * 8 + row) << 7) + (tilex * 8);

                for (int px = 0; px < 8; px++)
                {
                    int tile_bit = 0x1 << (7 - px);
                    int pixel_data = (byte1 & tile_bit) ? 1 : 0;
                    pixel_data |= (byte2 & tile_bit) ? 2 : 0;

                    if (is_cgb)
                    {
                        if (emu_debug_tile_color_palette > 7)
                            debug_tile_buffers_565[b][pixel_base + px] = (*sprite_palettes)[emu_debug_tile_color_palette - 8][pixel_data][1];
                        else
                            debug_tile_buffers_565[b][pixel_base + px] = (*bg_palettes)[emu_debug_tile_color_palette][pixel_data][1];
                    }
                    else
                    {
                        int color = (palette >> (pixel_data << 1)) & 0x03;
                        debug_tile_buffers_565[b][pixel_base + px] = dmg_palette[color];
                    }
                }
            }
        }
    }
}

static void update_debug_oam_buffers(void)
{
    Memory* memory = gearboy->GetMemory();
    Video* video = gearboy->GetVideo();
    u16 address = 0xFE00;
    u16* dmg_palette = gearboy->GetDMGInternalPalette();
    bool is_cgb = gearboy->IsCGB();
    PaletteMatrix sprite_palettes = is_cgb ? video->GetCGBSpritePalettes() : NULL;
    u8 lcdc = memory->Retrieve(0xFF40);
    bool sprites_16 = IsSetBit(lcdc, 2);

    for (int s = 0; s < 40; s++)
    {
        u8 tile = memory->Retrieve(address + 2);
        u8 flags = memory->Retrieve(address + 3);
        int palette = IsSetBit(flags, 4) ? 1 : 0;
        bool xflip = IsSetBit(flags, 5);
        bool yflip = IsSetBit(flags, 6);
        bool cgb_bank = IsSetBit(flags, 3);
        int cgb_pal = flags & 0x07;
        int sprite_tile = sprites_16 ? (tile & 0xFE) : tile;
        u16 tile_addr = 0x8000 + (sprite_tile * 16);
        u8 final_palette = is_cgb ? 0 : memory->Retrieve(0xFF48 + palette);
        int max_y = sprites_16 ? 15 : 7;

        for (int pixel_y = 0; pixel_y <= max_y; pixel_y++)
        {
            int flipped_y = yflip ? max_y - pixel_y : pixel_y;
            int offset = 0;
            int row_y = flipped_y;
            if (sprites_16 && flipped_y >= 8)
            {
                row_y = flipped_y - 8;
                offset = 16;
            }
            u16 line_addr = tile_addr + (row_y << 1) + offset;
            u8 byte1 = 0;
            u8 byte2 = 0;
            if (is_cgb && cgb_bank)
            {
                byte1 = memory->ReadCGBLCDRAM(line_addr, true);
                byte2 = memory->ReadCGBLCDRAM(line_addr + 1, true);
            }
            else
            {
                byte1 = memory->Retrieve(line_addr);
                byte2 = memory->Retrieve(line_addr + 1);
            }

            int row_base = pixel_y * 8;

            for (int px = 0; px < 8; px++)
            {
                int pixel_x = xflip ? (7 - px) : px;
                int tile_bit = 0x1 << (7 - pixel_x);
                int pixel_data = (byte1 & tile_bit) ? 1 : 0;
                pixel_data |= (byte2 & tile_bit) ? 2 : 0;
                u8* pixel = &emu_debug_oam_buffers[s][(row_base + px) << 2];

                if (pixel_data == 0)
                {
                    memset(pixel, 0, 4);
                    continue;
                }

                u16 color_565 = 0;
                if (is_cgb)
                {
                    color_565 = (*sprite_palettes)[cgb_pal][pixel_data][1];
                }
                else
                {
                    int color = (final_palette >> (pixel_data << 1)) & 0x03;
                    color_565 = dmg_palette[color];
                }

                GB_Color color_888;
                generate_24bit_buffer(&color_888, &color_565, 1);
                pixel[0] = color_888.red;
                pixel[1] = color_888.green;
                pixel[2] = color_888.blue;
                pixel[3] = 255;
            }
        }
        address += 4;
    }
}

static void draw_sprite_checkerboard(const u8* source, u8* destination, int width, int height)
{
    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            int index = ((y * width) + x) << 2;

            if (source[index + 3] != 0)
            {
                memcpy(destination + index, source + index, 4);
                continue;
            }

            bool dark = (((x / EMU_DEBUG_CHECKER_SIZE) + (y / EMU_DEBUG_CHECKER_SIZE)) & 1) != 0;
            memset(destination + index, dark ? EMU_DEBUG_CHECKER_DARK : EMU_DEBUG_CHECKER_LIGHT, 3);
            destination[index + 3] = 255;
        }
    }
}
