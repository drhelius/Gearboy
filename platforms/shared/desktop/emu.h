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

#ifndef EMU_H
#define EMU_H

#include "gearboy.h"
#include "link_cable/link_cable_manager.h"

#ifdef EMU_IMPORT
    #define EXTERN
#else
    #define EXTERN extern
#endif

#define EMU_DEBUG_CHECKER_SIZE 2
#define EMU_DEBUG_CHECKER_LIGHT 0x90
#define EMU_DEBUG_CHECKER_DARK 0x60

enum Debug_Command
{
    Debug_Command_Continue,
    Debug_Command_Step,
    Debug_Command_StepFrame,
    Debug_Command_None
};

enum Directory_Location
{
    Directory_Location_Default = 0,
    Directory_Location_ROM = 1,
    Directory_Location_Custom = 2
};

EXTERN GB_Color* emu_frame_buffer;
EXTERN GB_Color* emu_debug_background_buffer;
EXTERN GB_Color* emu_debug_tile_buffers[2];
EXTERN u8* emu_debug_oam_buffers[40];
EXTERN Debug_Command emu_debug_command;
EXTERN bool emu_debug_pc_changed;
EXTERN int emu_debug_step_frames_pending;
EXTERN u64 emu_frame_counter;
EXTERN u64 emu_video_frame_counter;
EXTERN bool emu_video_recording_frame_pending;
EXTERN int emu_debug_background_tile_address;
EXTERN int emu_debug_background_map_address;
EXTERN int emu_debug_tile_dmg_palette;
EXTERN int emu_debug_tile_color_palette;
EXTERN bool emu_debug_background_is_window;
EXTERN bool emu_audio_sync;
EXTERN bool emu_audio_rate_control;
EXTERN float emu_audio_ratio;
EXTERN bool emu_debug_disable_breakpoints;
EXTERN bool emu_debug_irq_breakpoints;

EXTERN bool emu_init(bool host_audio = true);
EXTERN void emu_destroy(void);
EXTERN void emu_update(void);
EXTERN void emu_load_rom_async(const char* file_path, bool force_dmg, Cartridge::CartridgeTypes mbc, bool force_gba);
EXTERN bool emu_is_rom_loading(void);
EXTERN bool emu_finish_rom_loading(void);
EXTERN void emu_render_current_frame(void);
EXTERN void emu_reset_rewind_timing(void);
EXTERN void emu_key_pressed(Gameboy_Keys key, int player = 0);
EXTERN void emu_key_released(Gameboy_Keys key, int player = 0);
EXTERN void emu_pause(void);
EXTERN void emu_resume(void);
EXTERN bool emu_is_paused(void);
EXTERN bool emu_is_debug_idle(void);
EXTERN bool emu_is_empty(void);
EXTERN void emu_save_persistent_data(void);
EXTERN void emu_reset(bool force_dmg, Cartridge::CartridgeTypes mbc, bool force_gba, bool save_persistent_data = true);
EXTERN void emu_audio_mute(bool mute);
EXTERN void emu_audio_volume(float volume);
EXTERN void emu_audio_set_master_volume(float volume);
EXTERN void emu_audio_reset(void);
EXTERN void emu_audio_restart(void);
EXTERN bool emu_is_audio_open(void);
EXTERN void emu_dmg_palette(GB_Color& color1, GB_Color& color2, GB_Color& color3, GB_Color& color4);
EXTERN void emu_dmg_predefined_palette(int palette);
EXTERN void emu_dmg_predefined_palette_override(int palette);
EXTERN bool emu_is_cgb(void);
EXTERN void emu_save_ram(const char* file_path);
EXTERN void emu_load_ram(const char* file_path, bool force_dmg, Cartridge::CartridgeTypes mbc, bool force_gba);
EXTERN bool emu_save_state_slot(int index);
EXTERN bool emu_load_state_slot(int index);
EXTERN bool emu_save_state_file(const char* file_path);
EXTERN bool emu_load_state_file(const char* file_path);
EXTERN void update_savestates_data(void);
EXTERN GB_SaveState_Header emu_savestates[5];
EXTERN GB_SaveState_Screenshot emu_savestates_screenshots[5];
EXTERN u32 emu_savestates_generation;
EXTERN void emu_add_cheat(const char* cheat);
EXTERN void emu_clear_cheats(void);
EXTERN void emu_get_info(char* info, int buffer_size);
EXTERN double emu_get_frame_rate(void);
EXTERN GearboyCore* emu_get_core(void);
EXTERN void emu_color_correction(bool correction);
EXTERN void emu_video_no_sprite_limit(bool enabled);
EXTERN void emu_debug_state_restored(void);
EXTERN void emu_debug_step_over(void);
EXTERN void emu_debug_step_into(void);
EXTERN void emu_debug_step_out(void);
EXTERN void emu_debug_step_frame(void);
EXTERN void emu_debug_step_frames(int frames);
EXTERN void emu_debug_break(void);
EXTERN void emu_debug_continue(void);
EXTERN void emu_debug_enable(void);
EXTERN void emu_debug_override_start(bool paused);
EXTERN void emu_debug_clear_start_override(void);
EXTERN bool emu_get_start_paused(void);
EXTERN void emu_set_disassembler_syntax(int syntax);
EXTERN void emu_load_bootrom_dmg(const char* file_path);
EXTERN void emu_load_bootrom_gbc(const char* file_path);
EXTERN void emu_load_sgb_bios(const char* file_path);
EXTERN void emu_enable_bootrom_dmg(bool enable);
EXTERN void emu_enable_bootrom_gbc(bool enable);
EXTERN bool emu_save_screenshot(const char* file_path);
EXTERN int emu_get_screenshot_png(unsigned char** out_buffer);
EXTERN int emu_get_sprite_png(int sprite_index, bool checkerboard, unsigned char** out_buffer);
EXTERN bool emu_save_sprite(const char* file_path, int index, bool checkerboard);
EXTERN void emu_set_accelerometer(float x, float y, bool absolute);
EXTERN bool emu_save_background(const char* file_path);
EXTERN bool emu_save_tiles(const char* file_path);
EXTERN bool emu_save_sgb_border(const char* file_path);
EXTERN bool emu_save_sgb_tiles(const char* file_path, int palette);
EXTERN bool emu_start_vgm_recording(const char* file_path);
EXTERN void emu_stop_vgm_recording(void);
EXTERN bool emu_is_vgm_recording(void);
EXTERN bool emu_start_video_recording(const char* file_path);
EXTERN bool emu_stop_video_recording(void);
EXTERN bool emu_is_video_recording(void);
EXTERN void emu_mcp_set_transport(int mode, int tcp_port, const char* tcp_address);
EXTERN void emu_mcp_start(void);
EXTERN void emu_mcp_stop(void);
EXTERN bool emu_mcp_is_running(void);
EXTERN int emu_mcp_get_transport_mode(void);
EXTERN const char* emu_mcp_get_http_address(void);
EXTERN int emu_mcp_get_http_port(void);
EXTERN void emu_mcp_pump_commands(void);
EXTERN void emu_set_barcode_boy_mode(int mode);
EXTERN GB_BarcodeBoyResult emu_scan_barcode(const char* barcode);
EXTERN void emu_set_ps2_keyboard_mode(int mode);
EXTERN bool emu_ps2_keyboard_is_enabled(void);
EXTERN bool emu_queue_ps2_scan_codes(const u8* codes, unsigned count, u16 key, bool down);
EXTERN bool emu_link_cable_connect(int session);
EXTERN void emu_link_cable_stop(void);
EXTERN void emu_link_cable_pump(void);
EXTERN bool emu_link_cable_is_active(void);
EXTERN bool emu_link_cable_is_cable_connected(void);
EXTERN LinkCableStatus emu_link_cable_get_status(void);
EXTERN void emu_link_cable_reset_metrics(void);
EXTERN void emu_link_cable_set_normal_barrier_stall_us(u32 stall_us);

#undef EMU_IMPORT
#undef EXTERN
#endif /* EMU_H */
