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

#define GUI_MENUS_IMPORT
#include "gui_menus.h"
#include "gui.h"
#include "gui_cheats.h"
#include "gui_filedialogs.h"
#include "gui_popups.h"
#include "gui_actions.h"
#include "gui_notifications.h"
#include "gui_shader.h"
#include "gui_colors.h"
#include "gui_debug_widgets.h"
#include "config.h"
#include "application.h"
#include "display.h"
#include "gamepad.h"
#include "events.h"
#include "sound_queue.h"
#include "emu.h"
#include "rewind.h"
#include "gui_debug_sgb.h"
#include "ogl_renderer.h"
#include "ogl_shader_chain.h"
#include "shader_preset.h"
#include "utils.h"
#include "gearboy.h"

static bool open_rom = false;
static bool open_ram = false;
static bool save_ram = false;
static bool open_state = false;
static bool save_state = false;
static bool open_barcode = false;
static bool open_about = false;
static bool open_load_defaults = false;
static bool save_screenshot = false;
static bool save_vgm = false;
static bool save_video = false;
static bool choose_savestates_path = false;
static bool choose_screenshots_path = false;
static bool choose_video_recordings_path = false;
static bool choose_backup_ram_path = false;
static bool open_dmg_bootrom = false;
static bool open_gbc_bootrom = false;
static bool open_sgb_bios = false;
static bool save_debug_settings = false;
static bool load_debug_settings = false;
static const GuiColor& service_link_color = cornflower;
static const GuiColor& service_mcp_http_color = green;
static const GuiColor& service_mcp_stdio_color = amber;
static const GuiColor& video_recording_color = red;
static const GuiColor& vgm_recording_color = red;

static void menu_gearboy(void);
static void menu_emulator(void);
static void menu_video(void);
static void menu_video_monitor_controls(void);
static void menu_input(void);
static bool serial_device_mode_combo(const char* id, int* mode, bool link_active);
static void menu_audio(void);
static void menu_link_cable(void);
static void menu_debug(void);
static void menu_about(void);
static void draw_background_color_menu(const char* label, int theme);
static void draw_service_status(void);
static void draw_recording_status(const char* status, ImVec4 color, float dot_radius, float dot_width);
static bool can_scan_barcode(void);
static void file_dialogs(void);
static void keyboard_configuration_item(const char* text, SDL_Scancode* key, int player);
static void gamepad_configuration_item(const char* text, int* button, int player);
static void hotkey_configuration_item(const char* text, config_Hotkey* hotkey);
static void gamepad_device_selector(int player);
static void draw_savestate_slot_info(int slot);

static float custom_palette[config_max_custom_palettes][4][3];

static void update_palette(void)
{
    int custom = config_video.palette - 6;

    if (custom < 0 || custom >= config_max_custom_palettes)
    {
        emu_dmg_predefined_palette(config_video.palette);
    }
    else
    {
        for (int c = 0; c < 4; c++)
        {
            config_video.color[custom][c].red = (u8)(custom_palette[custom][c][0] * 255.0f);
            config_video.color[custom][c].green = (u8)(custom_palette[custom][c][1] * 255.0f);
            config_video.color[custom][c].blue = (u8)(custom_palette[custom][c][2] * 255.0f);
        }
        GB_Color c0 = config_video.color[custom][0];
        GB_Color c1 = config_video.color[custom][1];
        GB_Color c2 = config_video.color[custom][2];
        GB_Color c3 = config_video.color[custom][3];
        emu_dmg_palette(c0, c1, c2, c3);
    }
}

void gui_init_menus(void)
{
    gui_shortcut_open_rom = false;
    gui_shortcut_scan_barcode = false;

    for (int p = 0; p < config_max_custom_palettes; p++)
    {
        for (int c = 0; c < 4; c++)
        {
            custom_palette[p][c][0] = config_video.color[p][c].red / 255.0f;
            custom_palette[p][c][1] = config_video.color[p][c].green / 255.0f;
            custom_palette[p][c][2] = config_video.color[p][c].blue / 255.0f;
        }
    }
    update_palette();
}

void gui_main_menu(void)
{
    open_rom = false;
    open_ram = false;
    save_ram = false;
    open_state = false;
    save_state = false;
    open_barcode = false;
    open_about = false;
    open_load_defaults = false;
    save_screenshot = false;
    save_vgm = false;
    save_video = false;
    choose_savestates_path = false;
    choose_screenshots_path = false;
    choose_video_recordings_path = false;
    choose_backup_ram_path = false;
    open_dmg_bootrom = false;
    open_gbc_bootrom = false;
    open_sgb_bios = false;
    save_debug_settings = false;
    load_debug_settings = false;

    if (application_show_menu && ImGui::BeginMainMenuBar())
    {
        menu_gearboy();
        menu_emulator();
        menu_video();
        menu_input();
        menu_audio();
        menu_link_cable();
        menu_debug();
        menu_about();
        draw_service_status();

        gui_main_menu_height = (int)ImGui::GetWindowSize().y;

        ImGui::EndMainMenuBar();
    }

    file_dialogs();
}

static void menu_gearboy(void)
{
    if (ImGui::BeginMenu(GEARBOY_TITLE))
    {
        gui_in_use = true;
        bool media_actions_enabled = !emu_is_empty();
        bool link_cable_active = emu_link_cable_is_active();

        if (ImGui::MenuItem("Open ROM...", config_hotkeys[config_HotkeyIndex_OpenROM].str))
        {
            open_rom = true;
        }

        if (ImGui::BeginMenu("Open Recent"))
        {
            for (int i = 0; i < config_max_recent_roms; i++)
            {
                if (config_emulator.recent_roms[i].length() > 0)
                {
                    const char* shortcut = (i == 0) ? config_hotkeys[config_HotkeyIndex_ReloadROM].str : NULL;
                    if (ImGui::MenuItem(config_emulator.recent_roms[i].c_str(), shortcut))
                    {
                        char rom_path[4096];
                        strncpy_fit(rom_path, config_emulator.recent_roms[i].c_str(), sizeof(rom_path));
                        gui_load_rom(rom_path);
                    }
                }
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();
        ImGui::MenuItem("Enable Softpatching", "", &config_emulator.softpatching);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Automatically applies a matching .ips patch next to the ROM when loading.");

        ImGui::Separator();
        
        if (ImGui::MenuItem("Reset", config_hotkeys[config_HotkeyIndex_Reset].str, false, media_actions_enabled))
        {
            gui_action_reset();
        }

        if (ImGui::MenuItem("Pause", config_hotkeys[config_HotkeyIndex_Pause].str, &config_emulator.paused, media_actions_enabled))
        {
            gui_action_pause();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Fast Forward", !link_cable_active))
        {
            if (ImGui::MenuItem("Enabled", config_hotkeys[config_HotkeyIndex_FFWD].str, &config_emulator.ffwd, media_actions_enabled))
            {
                gui_action_ffwd();
            }

            if (ImGui::BeginMenu("Speed"))
            {
                ImGui::PushItemWidth(100.0f);
                ImGui::Combo("##fwd", &config_emulator.ffwd_speed, "X 1.5\0X 2\0X 2.5\0X 3\0Unlimited\0\0");
                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Rewind", !link_cable_active))
        {
            if (ImGui::MenuItem("Enabled", config_hotkeys[config_HotkeyIndex_Rewind].str, &config_rewind.enabled))
                rewind_reset();

            ImGui::PushItemWidth(140.0f);
            ImGui::SliderFloat("Speed", &config_rewind.speed, 1.0f, 8.0f, "%.0fx");
            ImGui::PopItemWidth();

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Run-Ahead", !link_cable_active))
        {
            ImGui::PushItemWidth(140.0f);
            ImGui::Combo("##runahead", &config_emulator.runahead, "Disabled\0" "1 Frame\0" "2 Frames\0" "3 Frames\0\0");
            ImGui::PopItemWidth();

            if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::Text("Reduces input lag by speculatively running extra frames each update.");
                ImGui::Text("Every frame multiplies CPU cost, so use the lowest value that feels right.");
                ImGui::Text("Ignored while fast-forwarding.");
                ImGui::EndTooltip();
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("RAM"))
        {
            bool has_ram = media_actions_enabled && emu_get_core()->GetCartridge()->HasRam();

            if (ImGui::MenuItem("Save As...", NULL, false, has_ram))
            {
                save_ram = true;
            }

            if (ImGui::MenuItem("Load From...", NULL, false, has_ram))
            {
                open_ram = true;
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Savestates"))
        {
            if (ImGui::MenuItem("Save As...", "", false, media_actions_enabled))
            {
                save_state = true;
            }

            if (ImGui::MenuItem("Load From...", "", false, media_actions_enabled && !link_cable_active))
            {
                open_state = true;
            }

            ImGui::Separator();

            if (ImGui::BeginMenu("Slot"))
            {
                ImGui::PushItemWidth(100.0f);
                ImGui::Combo("##slot", &config_emulator.save_slot, "Slot 1\0Slot 2\0Slot 3\0Slot 4\0Slot 5\0\0");
                ImGui::PopItemWidth();

                ImGui::Separator();
                draw_savestate_slot_info(config_emulator.save_slot);

                ImGui::EndMenu();
            }

            ImGui::MenuItem("Rotate Slots on Save", "", &config_emulator.rotate_save_slot);

            if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::Text("Save to the next slot and select it for loading.");
                ImGui::Text("After slot 5, saving continues at slot 1.");
                ImGui::EndTooltip();
            }

            if (ImGui::MenuItem("Save", config_hotkeys[config_HotkeyIndex_SaveState].str, false, media_actions_enabled))
            {
                gui_action_save_state(NULL);
            }

            if (ImGui::MenuItem("Load", config_hotkeys[config_HotkeyIndex_LoadState].str, false, media_actions_enabled && !link_cable_active))
            {
                gui_action_load_state(NULL);
            }
            if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::Text("Slot: %d", config_emulator.save_slot + 1);
                ImGui::Separator();
                draw_savestate_slot_info(config_emulator.save_slot);
                ImGui::EndTooltip();
            }

            ImGui::Separator();
            ImGui::MenuItem("Auto Save State", "", &config_emulator.auto_save_state);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Save to a dedicated slot when opening another ROM or quitting.");

            ImGui::MenuItem("Auto Load State", "", &config_emulator.auto_load_state);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Resume from the auto state when opening a ROM.\nThis can overwrite newer in-game saves.");

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Screenshots"))
        {
            if (ImGui::MenuItem("Save As...", "", false, media_actions_enabled))
            {
                save_screenshot = true;
            }

            if (ImGui::MenuItem("Save", config_hotkeys[config_HotkeyIndex_Screenshot].str, false, media_actions_enabled))
            {
                gui_action_save_screenshot(NULL);
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Video Recording"))
        {
            bool is_recording = emu_is_video_recording();

            if (ImGui::MenuItem("Start Recording As...", "", false, !is_recording && media_actions_enabled))
            {
                save_video = true;
            }

            if (ImGui::MenuItem("Start Recording", config_hotkeys[config_HotkeyIndex_VideoRecording].str, false, !is_recording && media_actions_enabled))
            {
                gui_action_start_video_recording(NULL);
            }

            if (ImGui::MenuItem("Stop Recording", config_hotkeys[config_HotkeyIndex_VideoRecording].str, false, is_recording))
            {
                gui_action_stop_video_recording();
            }

            ImGui::Separator();

            if (ImGui::BeginMenu("Scale", !is_recording))
            {
                ImGui::PushItemWidth(100.0f);
                ImGui::SliderInt("##video_recording_scale", &config_video.recording_scale, 1, 20, "%dx");
                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Aspect Ratio", !is_recording))
            {
                ImGui::PushItemWidth(190.0f);
                ImGui::Combo("##video_recording_ratio", &config_video.recording_ratio, "Follow Screen\0Game Boy (1:1 PAR)\0Standard (4:3 DAR)\0Wide (16:9 DAR)\0Wide (16:10 DAR)\0\0");
                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Quality", !is_recording))
            {
                ImGui::PushItemWidth(200.0f);
                ImGui::Combo("##video_recording_quality", &config_video.recording_quality, "Low\0Medium\0High\0Lossless (Uncompressed)\0Lossless (Compressed)\0\0");
                ImGui::PopItemWidth();
                if (ImGui::IsItemHovered())
                {
                    ImGui::BeginTooltip();
                    ImGui::Text("Low and Medium halve the color resolution, best used at 2x or higher.");
                    ImGui::Text("Lossless (Uncompressed) produces very large files.");
                    ImGui::Text("Lossless (Compressed) stores PNG frames, it needs an FFmpeg based player like VLC or mpv.");
                    ImGui::EndTooltip();
                }
                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Load Default Settings", NULL, false, !gui_is_rom_loading() && !emu_is_rom_loading()))
        {
            open_load_defaults = true;
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Quit", config_hotkeys[config_HotkeyIndex_Quit].str))
        {
            application_trigger_quit();
        }

        ImGui::EndMenu();
    }
}

static void menu_emulator(void)
{
    if (ImGui::BeginMenu("Emulator"))
    {
        gui_in_use = true;

        if (ImGui::BeginMenu("Directories"))
        {
            if (ImGui::BeginMenu("Save States"))
            {
                ImGui::PushItemWidth(220.0f);
                if (ImGui::Combo("##savestate_option", &config_emulator.savestates_dir_option, "Default Location\0Same as ROM\0Custom Location\0\0"))
                {
                    update_savestates_data();
                }

                switch ((Directory_Location)config_emulator.savestates_dir_option)
                {
                    case Directory_Location_Default:
                    {
                        ImGui::Text("%s", config_root_path);
                        break;
                    }
                    case Directory_Location_ROM:
                    {
                        if (!emu_is_empty())
                            ImGui::Text("%s", emu_get_core()->GetCartridge()->GetFileDirectory());
                        break;
                    }
                    case Directory_Location_Custom:
                    {
                        if (ImGui::MenuItem("Choose..."))
                        {
                            choose_savestates_path = true;
                        }

                        ImGui::PushItemWidth(450);
                        if (ImGui::InputText("##savestate_path", gui_savestates_path, IM_ARRAYSIZE(gui_savestates_path), ImGuiInputTextFlags_AutoSelectAll))
                        {
                            config_emulator.savestates_path.assign(gui_savestates_path);
                            update_savestates_data();
                        }
                        ImGui::PopItemWidth();
                        break;
                    }
                }

                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Save Files"))
            {
                ImGui::PushItemWidth(220.0f);
                ImGui::Combo("##savefiles_option", &config_emulator.savefiles_dir_option, "Default Location\0Same as ROM\0Custom Location\0\0");

                switch ((Directory_Location)config_emulator.savefiles_dir_option)
                {
                    case Directory_Location_Default:
                    {
                        ImGui::Text("%s", config_root_path);
                        break;
                    }
                    case Directory_Location_ROM:
                    {
                        if (!emu_is_empty())
                            ImGui::Text("%s", emu_get_core()->GetCartridge()->GetFileDirectory());
                        break;
                    }
                    case Directory_Location_Custom:
                    {
                        if (ImGui::MenuItem("Choose..."))
                        {
                            choose_backup_ram_path = true;
                        }

                        ImGui::PushItemWidth(450);
                        if (ImGui::InputText("##savefiles_path", gui_savefiles_path, IM_ARRAYSIZE(gui_savefiles_path), ImGuiInputTextFlags_AutoSelectAll))
                        {
                            config_emulator.savefiles_path.assign(gui_savefiles_path);
                        }
                        ImGui::PopItemWidth();
                        break;
                    }
                }

                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Screenshots"))
            {
                ImGui::PushItemWidth(220.0f);
                ImGui::Combo("##screenshots_option", &config_emulator.screenshots_dir_option, "Default Location\0Same as ROM\0Custom Location\0\0");

                switch ((Directory_Location)config_emulator.screenshots_dir_option)
                {
                    case Directory_Location_Default:
                    {
                        ImGui::Text("%s", config_root_path);
                        break;
                    }
                    case Directory_Location_ROM:
                    {
                        if (!emu_is_empty())
                            ImGui::Text("%s", emu_get_core()->GetCartridge()->GetFileDirectory());
                        break;
                    }
                    case Directory_Location_Custom:
                    {
                        if (ImGui::MenuItem("Choose..."))
                        {
                            choose_screenshots_path = true;
                        }

                        ImGui::PushItemWidth(450);
                        if (ImGui::InputText("##screenshots_path", gui_screenshots_path, IM_ARRAYSIZE(gui_screenshots_path), ImGuiInputTextFlags_AutoSelectAll))
                        {
                            config_emulator.screenshots_path.assign(gui_screenshots_path);
                        }
                        ImGui::PopItemWidth();
                        break;
                    }
                }

                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Video Recordings"))
            {
                ImGui::PushItemWidth(220.0f);
                ImGui::Combo("##video_recordings_option", &config_emulator.video_recordings_dir_option, "Default Location\0Same as ROM\0Custom Location\0\0");

                switch ((Directory_Location)config_emulator.video_recordings_dir_option)
                {
                    case Directory_Location_Default:
                    {
                        ImGui::Text("%s", config_root_path);
                        break;
                    }
                    case Directory_Location_ROM:
                    {
                        if (!emu_is_empty())
                            ImGui::Text("%s", emu_get_core()->GetCartridge()->GetFileDirectory());
                        break;
                    }
                    case Directory_Location_Custom:
                    {
                        if (ImGui::MenuItem("Choose..."))
                        {
                            choose_video_recordings_path = true;
                        }

                        ImGui::PushItemWidth(450);
                        if (ImGui::InputText("##video_recordings_path", gui_video_recordings_path, IM_ARRAYSIZE(gui_video_recordings_path), ImGuiInputTextFlags_AutoSelectAll))
                        {
                            config_emulator.video_recordings_path.assign(gui_video_recordings_path);
                        }
                        ImGui::PopItemWidth();
                        break;
                    }
                }

                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Force Game Boy (DMG)", "", &config_emulator.force_dmg))
        {
            if (config_emulator.force_dmg)
                config_emulator.force_gba = false;
        }

        if (ImGui::MenuItem("Force Game Boy Advance", "", &config_emulator.force_gba))
        {
            if (config_emulator.force_gba)
                config_emulator.force_dmg = false;
        }

        ImGui::MenuItem("Super Game Boy", "", &config_emulator.sgb);
        ImGui::MenuItem("SGB Border", "", &config_emulator.sgb_border);
        ImGui::MenuItem("SGB for All Games", "", &config_emulator.sgb_all_games);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Run regular Game Boy games in Super Game Boy mode with the BIOS default border and palette.\nRequires an SGB BIOS. Takes effect on the next reset or ROM load.");

        if (ImGui::BeginMenu("Memory Bank Controller"))
        {
            ImGui::PushItemWidth(140.0f);
            ImGui::Combo("##mbc", &config_emulator.mbc, "Auto\0ROM Only\0MBC 1\0MBC 2\0MBC 3\0MBC 5\0MBC 1 Multicart\0HuC 1\0HuC 3\0MMM01\0Camera\0MBC 7\0TAMA5\0Wisdom Tree\0M161\0Sachen MMC1\0Sachen MMC2\0PKJD\0Bung/EMS\0Poke 2-in-1\0MBC 6\0Rocket Games\0BHGOS\0Li Cheng\0NT newer\0GGB81\0Hitek\0VF001\0VF001 (SL)\0Sintax\0NT old 1\0NT old 2\0\0");
            ImGui::PopItemWidth();
            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("DMG Boot ROM"))
        {
            if (ImGui::MenuItem("Enable", "", &config_emulator.dmg_bootrom))
            {
                emu_enable_bootrom_dmg(config_emulator.dmg_bootrom);
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("When the boot ROM is enabled it will execute as in original hardware,\ncausing invalid ROMs to lock or forcing hardware like GB Pocket or GBA.");
            if (ImGui::MenuItem("Load Bootrom..."))
            {
                open_dmg_bootrom = true;
            }
            ImGui::PushItemWidth(350);
            if (ImGui::InputText("##dmg_bootrom_path", gui_dmg_bootrom_path, IM_ARRAYSIZE(gui_dmg_bootrom_path), ImGuiInputTextFlags_AutoSelectAll))
            {
                config_emulator.dmg_bootrom_path.assign(gui_dmg_bootrom_path);
                emu_load_bootrom_dmg(gui_dmg_bootrom_path);
            }
            ImGui::PopItemWidth();

            ImGui::Separator();
            if (strlen(gui_dmg_bootrom_path) > 0)
            {
                ImGui::TextColored(service_mcp_http_color, "DMG Boot ROM loaded");
            }
            else
            {
                ImGui::TextColored(gray, "No DMG Boot ROM loaded");
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("GBC Boot ROM"))
        {
            if (ImGui::MenuItem("Enable", "", &config_emulator.gbc_bootrom))
            {
                emu_enable_bootrom_gbc(config_emulator.gbc_bootrom);
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("When the boot ROM is enabled it will execute as in original hardware,\ncausing invalid ROMs to lock or forcing hardware like GB Pocket or GBA.");
            if (ImGui::MenuItem("Load Bootrom..."))
            {
                open_gbc_bootrom = true;
            }
            ImGui::PushItemWidth(350);
            if (ImGui::InputText("##gbc_bootrom_path", gui_gbc_bootrom_path, IM_ARRAYSIZE(gui_gbc_bootrom_path), ImGuiInputTextFlags_AutoSelectAll))
            {
                config_emulator.gbc_bootrom_path.assign(gui_gbc_bootrom_path);
                emu_load_bootrom_gbc(gui_gbc_bootrom_path);
            }
            ImGui::PopItemWidth();

            ImGui::Separator();
            if (strlen(gui_gbc_bootrom_path) > 0)
            {
                ImGui::TextColored(service_mcp_http_color, "GBC Boot ROM loaded");
            }
            else
            {
                ImGui::TextColored(gray, "No GBC Boot ROM loaded");
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("SGB BIOS"))
        {
            if (ImGui::MenuItem("Load BIOS..."))
            {
                open_sgb_bios = true;
            }
            ImGui::PushItemWidth(350);
            if (ImGui::InputText("##sgb_bios_path", gui_sgb_bios_path, IM_ARRAYSIZE(gui_sgb_bios_path), ImGuiInputTextFlags_AutoSelectAll))
            {
                config_emulator.sgb_bios_path.assign(gui_sgb_bios_path);
                emu_load_sgb_bios(gui_sgb_bios_path);
            }
            ImGui::PopItemWidth();

            ImGui::Separator();
            if (emu_get_core()->GetSGB()->IsBIOSLoaded())
            {
                ImGui::TextColored(service_mcp_http_color, "SGB BIOS loaded");
            }
            else
            {
                ImGui::TextColored(gray, "No SGB BIOS loaded");
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Cheats...", "", false, !emu_is_empty()))
            gui_cheats_show();

        ImGui::Separator();

        ImGui::MenuItem("Start Paused", "", &config_emulator.start_paused);
        ImGui::MenuItem("Pause When Inactive", "", &config_emulator.pause_when_inactive);
        if (ImGui::MenuItem("Allow Screen Saver", "", &config_emulator.allow_screensaver))
        {
            if (config_emulator.allow_screensaver)
                SDL_EnableScreenSaver();
            else
                SDL_DisableScreenSaver();
        }

        ImGui::Separator();

        ImGui::MenuItem("Show ROM info", "", &config_emulator.show_info);

        if (ImGui::BeginMenu("Notifications"))
        {
            ImGui::MenuItem("Enabled", "", &config_emulator.show_notifications);

            if (ImGui::BeginMenu("Duration"))
            {
                ImGui::SliderInt("##notification_duration", &config_emulator.notification_duration, 3, 10, "Seconds = %d",
                    ImGuiSliderFlags_AlwaysClamp);
                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Hotkeys"))
        {
            hotkey_configuration_item("Open ROM:", &config_hotkeys[config_HotkeyIndex_OpenROM]);
            hotkey_configuration_item("Quit:", &config_hotkeys[config_HotkeyIndex_Quit]);
            hotkey_configuration_item("Reset:", &config_hotkeys[config_HotkeyIndex_Reset]);
            hotkey_configuration_item("Reload ROM:", &config_hotkeys[config_HotkeyIndex_ReloadROM]);
            hotkey_configuration_item("Pause:", &config_hotkeys[config_HotkeyIndex_Pause]);
            hotkey_configuration_item("Fast Forward:", &config_hotkeys[config_HotkeyIndex_FFWD]);
            hotkey_configuration_item("Rewind:", &config_hotkeys[config_HotkeyIndex_Rewind]);
            hotkey_configuration_item("Save State:", &config_hotkeys[config_HotkeyIndex_SaveState]);
            hotkey_configuration_item("Load State:", &config_hotkeys[config_HotkeyIndex_LoadState]);
            hotkey_configuration_item("Save State Slot 1:", &config_hotkeys[config_HotkeyIndex_SelectSlot1]);
            hotkey_configuration_item("Save State Slot 2:", &config_hotkeys[config_HotkeyIndex_SelectSlot2]);
            hotkey_configuration_item("Save State Slot 3:", &config_hotkeys[config_HotkeyIndex_SelectSlot3]);
            hotkey_configuration_item("Save State Slot 4:", &config_hotkeys[config_HotkeyIndex_SelectSlot4]);
            hotkey_configuration_item("Save State Slot 5:", &config_hotkeys[config_HotkeyIndex_SelectSlot5]);
            hotkey_configuration_item("Screenshot:", &config_hotkeys[config_HotkeyIndex_Screenshot]);
            hotkey_configuration_item("Video Recording:", &config_hotkeys[config_HotkeyIndex_VideoRecording]);
            hotkey_configuration_item("Mute All Audio:", &config_hotkeys[config_HotkeyIndex_Mute]);
            hotkey_configuration_item("Fullscreen:", &config_hotkeys[config_HotkeyIndex_Fullscreen]);
            hotkey_configuration_item("Show Main Menu:", &config_hotkeys[config_HotkeyIndex_ShowMainMenu]);
            hotkey_configuration_item("Capture Mouse:", &config_hotkeys[config_HotkeyIndex_CaptureMouse]);
            hotkey_configuration_item("Capture Keyboard:", &config_hotkeys[config_HotkeyIndex_CaptureKeyboard]);
            hotkey_configuration_item("Scan Barcode:", &config_hotkeys[config_HotkeyIndex_ScanBarcode]);

            gui_popup_modal_hotkey();

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Debug Hotkeys"))
        {
            hotkey_configuration_item("Step Into:", &config_hotkeys[config_HotkeyIndex_DebugStepInto]);
            hotkey_configuration_item("Step Over:", &config_hotkeys[config_HotkeyIndex_DebugStepOver]);
            hotkey_configuration_item("Step Out:", &config_hotkeys[config_HotkeyIndex_DebugStepOut]);
            hotkey_configuration_item("Step Frame:", &config_hotkeys[config_HotkeyIndex_DebugStepFrame]);
            hotkey_configuration_item("Continue:", &config_hotkeys[config_HotkeyIndex_DebugContinue]);
            hotkey_configuration_item("Break:", &config_hotkeys[config_HotkeyIndex_DebugBreak]);
            hotkey_configuration_item("Run to Cursor:", &config_hotkeys[config_HotkeyIndex_DebugRunToCursor]);
            hotkey_configuration_item("Toggle Breakpoint:", &config_hotkeys[config_HotkeyIndex_DebugBreakpoint]);
            hotkey_configuration_item("Go Back:", &config_hotkeys[config_HotkeyIndex_DebugGoBack]);

            gui_popup_modal_hotkey();

            ImGui::EndMenu();
        }

        ImGui::Separator();

        ImGui::MenuItem("Single Instance", "", &config_debug.single_instance);
        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::Text("RESTART REQUIRED");
            ImGui::NewLine();
            ImGui::Text("When enabled, opening a ROM while another instance is running");
            ImGui::Text("will send the ROM to the running instance instead of");
            ImGui::Text("starting a new one.");
            ImGui::EndTooltip();
        }

        ImGui::EndMenu();
    }
}

static void menu_video(void)
{
    if (ImGui::BeginMenu("Video"))
    {
        gui_in_use = true;

        bool is_recording = emu_is_video_recording();

        if (ImGui::MenuItem("Full Screen", config_hotkeys[config_HotkeyIndex_Fullscreen].str, &config_emulator.fullscreen, !is_recording))
        {
            application_trigger_fullscreen(config_emulator.fullscreen);
        }

#if !defined(__APPLE__)
        if (ImGui::BeginMenu("Fullscreen Mode", !is_recording))
        {
            ImGui::PushItemWidth(130.0f);
            if (ImGui::Combo("##fullscreen_mode", &config_emulator.fullscreen_mode, "Borderless\0Exclusive\0\0") &&
                config_emulator.fullscreen)
            {
                application_trigger_fullscreen(true);
            }
            ImGui::PopItemWidth();
            ImGui::EndMenu();
        }
#endif

        ImGui::Separator();

        ImGui::MenuItem("Always Show Menu", config_hotkeys[config_HotkeyIndex_ShowMainMenu].str, &config_emulator.always_show_menu);
        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::Text("This option will enable menu even in fullscreen.");
            ImGui::Text("Menu always shows in debug mode.");
            ImGui::EndTooltip();
        }

        if (ImGui::MenuItem("Resize Window to Content", NULL, false, !is_recording))
        {
            if (!config_debug.debug)
            {
                application_trigger_fit_to_content(gui_main_window_width, gui_main_window_height + gui_main_menu_height);
            }
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Scale"))
        {
            ImGui::PushItemWidth(250.0f);
            ImGui::Combo("##scale", &config_video.scale, "Integer Scale (Auto)\0Integer Scale (Manual)\0Scale to Window Height\0Scale to Window Width & Height\0\0");
            if (config_video.scale == 1)
                ImGui::SliderInt("##scale_manual", &config_video.scale_manual, 1, 20);
            ImGui::PopItemWidth();
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Aspect Ratio"))
        {
            ImGui::PushItemWidth(170.0f);
            ImGui::Combo("##ratio", &config_video.ratio, "Game Boy (1:1 PAR)\0Standard (4:3 DAR)\0Wide (16:9 DAR)\0Wide (16:10 DAR)\0\0");
            ImGui::PopItemWidth();
            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Vertical Sync"))
        {
#if defined(_WIN32)
            ImGui::PushItemWidth(220.0f);
            if (ImGui::Combo("##sync_mode", &config_video.sync_mode, "Disabled\0Fixed Vertical Sync\0Variable Refresh Rate (VRR)\0\0"))
#else
            ImGui::PushItemWidth(100.0f);
            if (ImGui::Combo("##sync_mode", &config_video.sync_mode, "Disabled\0Enabled\0\0"))
#endif
            {
                if (config_video.sync_mode != config_VideoSync_Disabled)
                {
                    config_audio.sync = true;
                    config_emulator.ffwd = false;
                    emu_audio_reset();
                }

                display_use_vsync_if_enabled();
            }
            ImGui::PopItemWidth();

#if defined(_WIN32)
            if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::Text("Disabled: do not synchronize presentation to the monitor.");
                ImGui::Text("Fixed Vertical Sync: use normal VSync.");
                ImGui::Text("VRR: present at the Game Boy frame rate.");
                ImGui::Text("\nVRR requires fullscreen, a VRR display, and G-SYNC,");
                ImGui::Text("FreeSync, or Adaptive Sync enabled in your monitor and GPU driver settings.");
                ImGui::EndTooltip();
            }
#endif
            ImGui::EndMenu();
        }

        ImGui::MenuItem("Show FPS", "", &config_video.fps);

        ImGui::Separator();

        gui_shader_menu();
        menu_video_monitor_controls();

        ImGui::Separator();

        if (ImGui::MenuItem("Disable Sprite Limit", "", &config_video.sprite_limit))
        {
            emu_video_no_sprite_limit(config_video.sprite_limit);
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Palette"))
        {
            static const int palette_order[] = { 0, 1, 2, 3, 4, 5, 11, 12, 13, 6, 7, 8, 9, 10 };
            int palette_item = 0;

            for (int i = 0; i < IM_ARRAYSIZE(palette_order); i++)
            {
                if (palette_order[i] == config_video.palette)
                    palette_item = i;
            }

            ImGui::PushItemWidth(130.0f);
            if (ImGui::Combo("##palette", &palette_item, "Original\0Sharp\0Black & White\0Autumn\0Soft\0Slime\0Frost\0Jade\0Sunset\0Custom 1\0Custom 2\0Custom 3\0Custom 4\0Custom 5\0\0", IM_ARRAYSIZE(palette_order)))
            {
                config_video.palette = palette_order[palette_item];
                update_palette();
            }
            ImGui::PopItemWidth();
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Custom Palettes"))
        {
            for (int i = 0; i < config_max_custom_palettes; i++)
            {
                char menu_label[256];
                snprintf(menu_label, sizeof(menu_label), "Palette %i", i + 1);

                if (ImGui::BeginMenu(menu_label))
                {
                    if (ImGui::ColorEdit3("Color #1", (float*)&custom_palette[i][0], ImGuiColorEditFlags_NoInputs))
                        update_palette();
                    if (ImGui::ColorEdit3("Color #2", (float*)&custom_palette[i][1], ImGuiColorEditFlags_NoInputs))
                        update_palette();
                    if (ImGui::ColorEdit3("Color #3", (float*)&custom_palette[i][2], ImGuiColorEditFlags_NoInputs))
                        update_palette();
                    if (ImGui::ColorEdit3("Color #4", (float*)&custom_palette[i][3], ImGuiColorEditFlags_NoInputs))
                        update_palette();
                    ImGui::EndMenu();
                }
            }
            ImGui::EndMenu();
        }

        if (ImGui::MenuItem("Color Correction (GBC)", "", &config_video.color_correction))
        {
            emu_color_correction(config_video.color_correction);
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Theme"))
        {
            ImGui::PushItemWidth(100.0f);
            if (ImGui::Combo("##theme", &config_emulator.theme, "Light\0Dark\0\0"))
            {
                gui_set_style();
            }
            ImGui::PopItemWidth();
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Background Color"))
        {
            draw_background_color_menu("Dark Theme", config_Theme_Dark);
            draw_background_color_menu("Light Theme", config_Theme_Light);

            ImGui::EndMenu();
        }

        ImGui::EndMenu();
    }
}

static void menu_video_monitor_controls(void)
{
    if (!ImGui::BeginMenu("LCD Controls"))
        return;

    config_Monitor& monitor = config_video.monitor;
    ImGuiSliderFlags flags = ImGuiSliderFlags_AlwaysClamp;
    float gamma = (float)monitor.gamma / 100.0f;

    ImGui::PushItemWidth(250.0f);
    ImGui::SliderInt("##monitor_brightness", &monitor.brightness, -100, 100, "Brightness = %d", flags);
    ImGui::SliderInt("##monitor_contrast", &monitor.contrast, 50, 200, "Contrast = %d%%", flags);
    ImGui::SliderInt("##monitor_saturation", &monitor.saturation, 0, 200, "Saturation = %d%%", flags);
    ImGui::SliderInt("##monitor_hue", &monitor.hue, -60, 60, "Hue = %d", flags);

    if (ImGui::SliderInt("##monitor_temperature", &monitor.temperature, 4000, 12000, "Temperature = %d K", flags))
        monitor.temperature = ((monitor.temperature + 50) / 100) * 100;

    if (ImGui::SliderFloat("##monitor_gamma", &gamma, 0.5f, 2.0f, "Gamma = %.2f", flags))
        monitor.gamma = (int)((gamma * 100.0f) + 0.5f);

    ImGui::PopItemWidth();
    ImGui::Separator();

    if (ImGui::MenuItem("Restore Defaults"))
        monitor = config_monitor_defaults;

    ImGui::EndMenu();
}

static void draw_background_color_menu(const char* label, int theme)
{
    if (ImGui::BeginMenu(label))
    {
        ImGui::PushID(theme);

        ImGui::ColorEdit3("##normal_bg", config_video.background_color[theme], ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_Float);
        ImGui::SameLine();
        ImGui::Text("Normal Background");

        ImGui::Separator();

        if (ImGui::ColorEdit3("##debugger_bg", config_video.background_color_debugger[theme], ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_Float))
        {
            if (config_emulator.theme == theme)
                gui_set_style();
        }
        ImGui::SameLine();
        ImGui::Text("Debugger Background");

        ImGui::PopID();
        ImGui::EndMenu();
    }
}

static bool serial_device_mode_combo(const char* id, int* mode, bool link_active)
{
    static const char* modes[] = { "Auto", "Disabled", "Enabled" };
    float width = 0.0f;

    for (int i = 0; i < IM_ARRAYSIZE(modes); i++)
    {
        float text_width = ImGui::CalcTextSize(modes[i]).x;
        width = MAX(width, text_width);
    }

    ImGui::BeginDisabled(link_active);
    ImGui::SetNextItemWidth(width + ImGui::GetStyle().FramePadding.x * 2.0f + ImGui::GetFrameHeight());
    bool changed = ImGui::Combo(id, mode, modes, IM_ARRAYSIZE(modes));
    ImGui::EndDisabled();
    return changed;
}

static void menu_input(void)
{
    if (ImGui::BeginMenu("Input"))
    {
        gui_in_use = true;

        if (ImGui::BeginMenu("Keyboard Configuration"))
        {
            keyboard_configuration_item("Left:", &config_input.key_left, 0);
            keyboard_configuration_item("Right:", &config_input.key_right, 0);
            keyboard_configuration_item("Up:", &config_input.key_up, 0);
            keyboard_configuration_item("Down:", &config_input.key_down, 0);
            keyboard_configuration_item("A:", &config_input.key_a, 0);
            keyboard_configuration_item("B:", &config_input.key_b, 0);
            keyboard_configuration_item("Start:", &config_input.key_start, 0);
            keyboard_configuration_item("Select:", &config_input.key_select, 0);

            gui_popup_modal_keyboard();

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Gamepad"))
        {
            ImGui::MenuItem("Enable Gamepad", "", &config_input.gamepad);

            if (ImGui::BeginMenu("Device"))
            {
                for (int i = 0; i < GEARBOY_MAX_GAMEPADS; i++)
                {
                    char label[32];
                    snprintf(label, sizeof(label), "Player %d", i + 1);
                    if (ImGui::BeginMenu(label))
                    {
                        gamepad_device_selector(i);
                        ImGui::EndMenu();
                    }
                }
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Directional Controls"))
            {
                ImGui::PushItemWidth(200.0f);
                ImGui::Combo("##directional", &config_input.gamepad_directional,
                    "D-pad\0Left Analog Stick\0D-pad + Left Analog Stick\0\0");
                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Button Configuration"))
            {
                gamepad_configuration_item("A:", &config_input.gamepad_a, 0);
                gamepad_configuration_item("B:", &config_input.gamepad_b, 0);
                gamepad_configuration_item("START:", &config_input.gamepad_start, 0);
                gamepad_configuration_item("SELECT:", &config_input.gamepad_select, 0);

                gui_popup_modal_gamepad(0);

                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Shortcut Configuration"))
            {
                gamepad_configuration_item("Rewind:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_Rewind], 0);
                gamepad_configuration_item("Save State:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_SaveState], 0);
                gamepad_configuration_item("Load State:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_LoadState], 0);
                gamepad_configuration_item("Save State Slot 1:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_SelectSlot1], 0);
                gamepad_configuration_item("Save State Slot 2:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_SelectSlot2], 0);
                gamepad_configuration_item("Save State Slot 3:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_SelectSlot3], 0);
                gamepad_configuration_item("Save State Slot 4:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_SelectSlot4], 0);
                gamepad_configuration_item("Save State Slot 5:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_SelectSlot5], 0);

                ImGui::Separator();

                gamepad_configuration_item("Select:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_Reset], 0);
                gamepad_configuration_item("Pause:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_Pause], 0);
                gamepad_configuration_item("Fast Forward:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_FFWD], 0);
                gamepad_configuration_item("Screenshot:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_Screenshot], 0);
                gamepad_configuration_item("Video Recording:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_VideoRecording], 0);
                gamepad_configuration_item("Mute All Audio:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_Mute], 0);
                gamepad_configuration_item("Fullscreen:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_Fullscreen], 0);
                gamepad_configuration_item("Capture Mouse:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_CaptureMouse], 0);
                gamepad_configuration_item("Capture Keyboard:",
                    &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_CaptureKeyboard], 0);
                gamepad_configuration_item("Show Main Menu:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_ShowMainMenu], 0);
                gamepad_configuration_item("Scan Barcode:", &config_input_gamepad_shortcuts.gamepad_shortcuts[config_HotkeyIndex_ScanBarcode], 0);

                gui_popup_modal_gamepad(0);

                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Tilt Control (MBC7)"))
        {
            ImGui::PushItemWidth(150.0f);
            ImGui::Combo("##tilt_source", &config_emulator.tilt_source, "Disabled\0Mouse\0Gamepad Sensor\0Analog Stick\0\0");
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("Disabled: No tilt input.\nMouse: Use relative mouse movement to simulate tilt.\nGamepad Sensor: Use a Joy-Con, DualSense, or other controller with motion sensors.\nAnalog Stick: Use the left analog stick for tilt (D-Pad forced to digital).");
            }

            if (config_emulator.tilt_source == 1)
            {
                ImGui::PushItemWidth(150.0f);
                ImGui::SliderInt("##mouse_sens_x", &config_emulator.mouse_sensitivity_x, 1, 15, "Mouse X = %d");
                ImGui::SliderInt("##mouse_sens_y", &config_emulator.mouse_sensitivity_y, 1, 15, "Mouse Y = %d");
                ImGui::PopItemWidth();
                ImGui::Checkbox("Invert Mouse X", &config_emulator.mouse_invert_x);
                ImGui::Checkbox("Invert Mouse Y", &config_emulator.mouse_invert_y);
            }

            if (config_emulator.tilt_source == 2)
            {
                ImGui::PushItemWidth(150.0f);
                ImGui::SliderInt("##sensor_sens_x", &config_emulator.sensor_sensitivity_x, 1, 15, "Sensor X = %d");
                ImGui::SliderInt("##sensor_sens_y", &config_emulator.sensor_sensitivity_y, 1, 15, "Sensor Y = %d");
                ImGui::PopItemWidth();
                ImGui::Checkbox("Invert Sensor X", &config_emulator.sensor_invert_x);
                ImGui::Checkbox("Invert Sensor Y", &config_emulator.sensor_invert_y);
            }

            if (config_emulator.tilt_source == 3)
            {
                ImGui::PushItemWidth(150.0f);
                ImGui::SliderInt("##analog_sens_x", &config_emulator.analog_sensitivity_x, 1, 15, "Analog X = %d");
                ImGui::SliderInt("##analog_sens_y", &config_emulator.analog_sensitivity_y, 1, 15, "Analog Y = %d");
                ImGui::PopItemWidth();
                ImGui::Checkbox("Invert Analog X", &config_emulator.analog_invert_x);
                ImGui::Checkbox("Invert Analog Y", &config_emulator.analog_invert_y);
            }

            if (config_emulator.tilt_source == 1)
            {
                ImGui::MenuItem("Capture Mouse", config_hotkeys[config_HotkeyIndex_CaptureMouse].str, &config_emulator.capture_mouse);
                if (ImGui::IsItemHovered())
                {
                    ImGui::SetTooltip("When enabled, the mouse will be captured inside\nthe emulator window to control tilt freely.\nPress %s to release the mouse.", config_hotkeys[config_HotkeyIndex_CaptureMouse].str);
                }
            }
            ImGui::EndMenu();
        }

        ImGui::Separator();

        bool loading = gui_is_rom_loading() || emu_is_rom_loading();
        bool link_active = !loading && emu_link_cable_is_active();

        if (ImGui::BeginMenu("PS/2 Keyboard", !loading))
        {
            int mode = config_emulator.ps2_keyboard_mode;
            if (serial_device_mode_combo("##ps2_keyboard_mode", &mode, link_active))
                emu_set_ps2_keyboard_mode(mode);

            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("Auto detects LSDj and games that declare PS/2 support in the XT header.\n"
                    "Enabled attaches the keyboard to any game and switches Barcode Boy from Enabled to Auto.\n"
                    "Disabled disconnects the keyboard.");
            }

            ImGui::Separator();

            bool attached = emu_ps2_keyboard_is_enabled();
            if (link_active)
                ImGui::TextDisabled("Unavailable while Link Cable is active");
            else if (emu_is_empty())
                ImGui::TextDisabled("No ROM loaded");
            else if (attached)
                ImGui::TextColored(green, "Keyboard attached");
            else if (emu_get_core()->IsBarcodeBoyEnabled())
                ImGui::TextDisabled("Serial port in use by Barcode Boy");
            else
                ImGui::TextDisabled("Keyboard not attached");

            if (ImGui::MenuItem("Capture Keyboard", config_hotkeys[config_HotkeyIndex_CaptureKeyboard].str,
                events_is_keyboard_captured(), attached))
            {
                gui_shortcut(gui_ShortcutCaptureKeyboard);
            }

            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("Send keystrokes to the PS/2 keyboard and suspend emulator hotkeys.\n"
                    "Gamepad controls stay active. Switching windows releases the keyboard.");
            }

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Barcode Boy", !loading))
        {
            int mode = config_emulator.barcode_boy_mode;
            if (serial_device_mode_combo("##barcode_mode", &mode, link_active))
                emu_set_barcode_boy_mode(mode);

            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("Auto detects supported games by ROM checksum.\n"
                    "Enabled attaches the reader to any game and switches the PS/2 keyboard from Enabled to Auto.\n"
                    "Disabled disconnects the reader.");
            }

            ImGui::Separator();

            GB_BarcodeBoyStatus status = emu_is_empty() ? GB_BarcodeBoyStatus_Disabled
                : emu_get_core()->GetBarcodeBoyStatus();

            static const char* status_labels[] =
            {
                "Reader not attached", "Waiting for game", "Ready to scan", "Barcode queued", "Sending barcode"
            };

            ImVec4 status_color = red;

            if (status == GB_BarcodeBoyStatus_Ready)
                status_color = green;
            else if (status == GB_BarcodeBoyStatus_Handshake)
                status_color = yellow;

            if (link_active)
                ImGui::TextDisabled("Unavailable while Link Cable is active");
            else if (emu_ps2_keyboard_is_enabled())
                ImGui::TextDisabled("Serial port in use by PS/2 keyboard");
            else
                ImGui::TextColored(status_color, "%s", status_labels[status]);

            if (ImGui::MenuItem("Scan Barcode...", config_hotkeys[config_HotkeyIndex_ScanBarcode].str,
                false, can_scan_barcode()))
            {
                open_barcode = true;
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        ImGui::MenuItem("Allow Up+Down / Left+Right", "", &config_input.allow_up_down);
        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::Text("Allow pressing, quickly alternating, or holding");
            ImGui::Text("both left and right or up and down directions.");
            ImGui::Text("This may cause movement glitches in certain games.");
            ImGui::EndTooltip();
        }

        if (ImGui::MenuItem("Allow Shared Gamepads", "", &config_input.allow_shared_gamepads))
        {
            if (!config_input.allow_shared_gamepads)
                gamepad_remove_duplicates();
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::Text("Let one gamepad control several players at the same time.");
            ImGui::Text("Choose it in the Device menu of each player.");
            ImGui::Text("Players 2 to 4 are only used by Super Game Boy games.");
            ImGui::EndTooltip();
        }

        ImGui::EndMenu();
    }
}

static void menu_audio(void)
{
    if (ImGui::BeginMenu("Audio"))
    {
        gui_in_use = true;

        bool mute = !config_audio.enable;

        if (ImGui::MenuItem("Mute All Audio", config_hotkeys[config_HotkeyIndex_Mute].str, &mute))
        {
            config_audio.enable = !mute;
            emu_audio_mute(mute);
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Master Volume", config_audio.enable))
        {
            ImGui::PushItemWidth(200.0f);
            if (ImGui::SliderFloat("##master_volume", &config_audio.master_volume, 0.0f, 2.0f, "Volume = %.2f", ImGuiSliderFlags_AlwaysClamp))
            {
                emu_audio_set_master_volume(config_audio.master_volume);
            }
            ImGui::PopItemWidth();
            if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::Text("Anything above 1.00 may cause clipping.");
                ImGui::EndTooltip();
            }
            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Buffer Size", config_audio.enable))
        {
            ImGui::PushItemWidth(150.0f);
            if (ImGui::SliderInt("##buffer_count", &config_audio.buffer_count, 2, 5, "Buffers = %d"))
            {
                emu_audio_restart();
            }
            ImGui::PopItemWidth();
            if (ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::Text("Audio latency: %.0f ms", sound_queue_get_target_latency_ms());
                ImGui::Text("\nLower values reduce audio latency.");
                ImGui::Text("Higher values prevent audio underruns.");
                ImGui::Text("Enabling VSync may force higher buffer counts.");

                ImGui::EndTooltip();
            }
            ImGui::EndMenu();
        }

        // if (ImGui::MenuItem("Sync With Emulator", "", &config_audio.sync))
        // {
        //     config_emulator.ffwd = false;

        //     if (!config_audio.sync)
        //     {
        //         config_video.sync_mode = config_VideoSync_Disabled;
        //         display_disable_vsync();
        //     }
        // }

#ifndef GEARBOY_DISABLE_VGMRECORDER
        ImGui::Separator();

        if (ImGui::BeginMenu("VGM Recorder"))
        {
            bool is_recording = emu_is_vgm_recording();

            if (ImGui::MenuItem("Start Recording...", "", false, !is_recording && !emu_is_empty()))
            {
                save_vgm = true;
            }

            if (ImGui::MenuItem("Stop Recording", "", false, is_recording))
            {
                emu_stop_vgm_recording();
                gui_notify(gui_NotificationInfo, ICON_MD_STOP, "VGM recording stopped", NULL, "vgm");
            }

            ImGui::EndMenu();
        }
#endif

        ImGui::EndMenu();
    }
}

static void menu_link_cable(void)
{
    if (!ImGui::BeginMenu("Link Cable", !gui_is_rom_loading() && !emu_is_rom_loading()))
        return;

    gui_in_use = true;
    LinkCableStatus status = emu_link_cable_get_status();
    bool active = emu_link_cable_is_active();

#if defined(__APPLE__)
    if (ImGui::MenuItem("New " GEARBOY_TITLE " Window", "", false,
        application_can_launch_new_instance()))
    {
        application_launch_new_instance();
    }
    ImGui::Separator();
#endif

    if (ImGui::MenuItem("Connect", NULL, false, !active))
    {
        if (!emu_link_cable_connect(config_emulator.link_cable_session))
            gui_notify(gui_NotificationError, NULL, "Unable to connect the link cable");
    }
    if (ImGui::MenuItem("Disconnect", NULL, false,
        status.mode != LinkCableModeDisabled))
        emu_link_cable_stop();

    ImGui::Separator();

    switch (status.mode)
    {
        case LinkCableModeConnected:
            ImGui::TextColored(service_link_color, "Session %u active", status.session);
            if (status.peer_count > 1)
            {
                ImGui::TextDisabled("Peer %d of %d - connected",
                    status.local_peer_id, status.peer_count);
            }
            else
            {
                ImGui::TextDisabled("Peer %d - waiting for remote peer",
                    status.local_peer_id);
            }
            break;
        case LinkCableModeFault:
            ImGui::TextColored(red, "%s", status.last_error);
            break;
        default:
            ImGui::TextColored(red, "Disconnected");
            break;
    }

    ImGui::Separator();

    ImGui::BeginDisabled(active);
    ImGui::Text("Session:");
    ImGui::SameLine(110.0f);
    ImGui::SetNextItemWidth(60.0f);
    if (ImGui::InputInt("##link_cable_session",
        &config_emulator.link_cable_session, 0, 0))
    {
        config_emulator.link_cable_session = CLAMP(
            config_emulator.link_cable_session, 1, 255);
    }
    ImGui::EndDisabled();

    ImGui::Separator();

#if defined(_WIN32)
    const int stall_min = 1000;
    const int stall_max = 10000;
    const int stall_step = 250;
    const int stall_default = 5000;
#elif defined(__APPLE__)
    const int stall_min = 50;
    const int stall_max = 1000;
    const int stall_step = 50;
    const int stall_default = 100;
#else
    const int stall_min = 50;
    const int stall_max = 2000;
    const int stall_step = 50;
    const int stall_default = 250;
#endif

    if (ImGui::BeginMenu("Stall Threshold"))
    {
        ImGui::PushItemWidth(180.0f);
        if (SliderIntWithSteps("##link_cable_stall",
            &config_emulator.link_cable_stall_us, stall_min, stall_max,
            stall_step, "%d us"))
        {
            emu_link_cable_set_normal_barrier_stall_us(
                (u32)config_emulator.link_cable_stall_us);
        }
        ImGui::PopItemWidth();
        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::Text("Lower values reduce CPU usage but may cause stalls.");
            ImGui::Text("Higher values tolerate scheduling delays but use more CPU.");
            ImGui::NewLine();
            ImGui::Text("Recommended: %d us", stall_default);
            ImGui::EndTooltip();
        }
        ImGui::EndMenu();
    }

    ImGui::EndMenu();
}

static void menu_debug(void)
{
#if !defined(GEARBOY_DISABLE_DISASSEMBLER)
    if (ImGui::BeginMenu("Debug"))
    {
        gui_in_use = true;

        if (ImGui::MenuItem("Enable", "", &config_debug.debug))
        {
            if (config_debug.debug)
                emu_debug_step_over();
            else
                emu_debug_continue();
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Save Debug Settings...", "", false, config_debug.debug))
        {
            save_debug_settings = true;
        }

        if (ImGui::MenuItem("Load Debug Settings...", "", false, config_debug.debug))
        {
            load_debug_settings = true;
        }

        ImGui::MenuItem("Auto Save/Load Debug Settings", "", &config_debug.auto_debug_settings, config_debug.debug);

        ImGui::Separator();

        bool can_reload_rom = !emu_is_empty() || !config_emulator.recent_roms[0].empty();
        if (ImGui::MenuItem("Reload ROM", config_hotkeys[config_HotkeyIndex_ReloadROM].str, false, config_debug.debug && can_reload_rom))
        {
            gui_action_reload_rom();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("MCP Server"))
        {
            bool mcp_running = emu_mcp_is_running();
            int transport_mode = emu_mcp_get_transport_mode();
            bool http_running = mcp_running && (transport_mode == 1);
            bool stdio_running = mcp_running && (transport_mode == 0);

            if (ImGui::MenuItem("Start HTTP Server", "", false, !mcp_running))
            {
                if (strlen(gui_mcp_http_address) == 0)
                    strncpy_fit(gui_mcp_http_address, "127.0.0.1", sizeof(gui_mcp_http_address));
                config_emulator.mcp_http_address = gui_mcp_http_address;
                emu_mcp_set_transport(1, config_emulator.mcp_tcp_port, config_emulator.mcp_http_address.c_str());
                emu_mcp_start();
            }

            if (ImGui::MenuItem("Stop HTTP Server", "", false, http_running))
            {
                emu_mcp_stop();
            }

            ImGui::Separator();

            if (stdio_running)
                ImGui::TextColored(service_mcp_stdio_color, "STDIO mode active");
            else if (http_running)
                ImGui::TextColored(service_mcp_http_color, "Listening on %s:%d",
                    emu_mcp_get_http_address(), emu_mcp_get_http_port());
            else
                ImGui::TextColored(red, "Stopped");

            ImGui::Separator();

            ImGui::Text("HTTP Address:");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(120);
            if (ImGui::InputText("##mcp_address", gui_mcp_http_address, IM_ARRAYSIZE(gui_mcp_http_address), ImGuiInputTextFlags_AutoSelectAll))
                config_emulator.mcp_http_address = gui_mcp_http_address;

            ImGui::Text("HTTP Port:");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(50);
            if (ImGui::InputInt("##mcp_port", &config_emulator.mcp_tcp_port, 0, 0))
            {
                if (config_emulator.mcp_tcp_port < 1)
                    config_emulator.mcp_tcp_port = 1;
                if (config_emulator.mcp_tcp_port > 65535)
                    config_emulator.mcp_tcp_port = 65535;
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Debug Output Screen", config_debug.debug))
        {
            ImGui::MenuItem("Show Output Screen", "", &config_debug.show_screen, config_debug.debug);

            if (ImGui::BeginMenu("Scale", config_debug.debug))
            {
                ImGui::PushItemWidth(200.0f);
                ImGui::SliderInt("##debug_scale", &config_debug.scale, 1, 10);
                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        ImGui::Separator();

        ImGui::MenuItem("Show Disassembler", "", &config_debug.show_disassembler, config_debug.debug);
        ImGui::MenuItem("Show Memory Editor", "", &config_debug.show_memory, config_debug.debug);
        ImGui::MenuItem("Show Trace Logger", "", &config_debug.show_trace_logger, config_debug.debug);

        ImGui::Separator();

        if (ImGui::BeginMenu("CPU", config_debug.debug))
        {
            ImGui::MenuItem("Show Status", "", &config_debug.show_processor, config_debug.debug);
            ImGui::MenuItem("Show Call Stack", "", &config_debug.show_call_stack, config_debug.debug);
            ImGui::MenuItem("Show Breakpoints", "", &config_debug.show_breakpoints, config_debug.debug);
            ImGui::MenuItem("Show Symbols", "", &config_debug.show_symbols, config_debug.debug);
            ImGui::MenuItem("Show Profiler", "", &config_debug.show_profiler, config_debug.debug);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Video", config_debug.debug))
        {
            ImGui::MenuItem("Show Name Table", "", &config_debug.show_video_nametable);
            ImGui::MenuItem("Show Pattern Table", "", &config_debug.show_video_tiles);
            ImGui::MenuItem("Show Sprites", "", &config_debug.show_video_sprites);
            ImGui::MenuItem("Show DMG Palettes", "", &config_debug.show_video_palettes);
            ImGui::MenuItem("Show GBC Palettes", "", &config_debug.show_video_gbc_palettes);
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Audio", config_debug.debug))
        {
            ImGui::MenuItem("Show PSG", "", &config_debug.show_psg, config_debug.debug);
            ImGui::EndMenu();
        }

        ImGui::MenuItem("Show IO Map", "", &config_debug.show_io, config_debug.debug);

        if (ImGui::BeginMenu("Super Game Boy", config_debug.debug && emu_get_core()->IsSGB()))
        {
            ImGui::MenuItem("Show SGB State", "", &config_debug.show_sgb_state);
            ImGui::MenuItem("Show SGB Video", "", &config_debug.show_sgb_video);
            ImGui::MenuItem("Show SGB Effective Palettes", "", &config_debug.show_sgb_palettes);
            ImGui::MenuItem("Show SGB System Palettes", "", &config_debug.show_sgb_system_palettes);
            ImGui::MenuItem("Show SGB Border Palettes", "", &config_debug.show_sgb_border_palettes);
            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::BeginMenu("Link Cable", config_debug.debug))
        {
            ImGui::MenuItem("Show Hardware", "", &config_debug.show_link_cable);
            ImGui::MenuItem("Show Transport", "", &config_debug.show_link_cable_transport);
            ImGui::EndMenu();
        }

        ImGui::Separator();

        ImGui::MenuItem("Show Rewind", "", &config_debug.show_rewind, config_debug.debug);

#if defined(__APPLE__) || defined(_WIN32)
        ImGui::Separator();
        ImGui::MenuItem("Multi-Viewport", "", &config_debug.multi_viewport, config_debug.debug);
        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            ImGui::Text("RESTART REQUIRED");
            ImGui::NewLine();
            ImGui::Text("Enables docking of debug windows outside of main window.");
            ImGui::EndTooltip();
        }
#endif

        ImGui::Separator();

        if (ImGui::BeginMenu("Font", config_debug.debug))
        {
            if (ImGui::BeginMenu("Type"))
            {
                ImGui::PushItemWidth(140.0f);
                if (ImGui::Combo("##font_type", &config_debug.font_type, "ProggyForever\0ProggyClean\0\0"))
                {
                    gui_default_font = gui_default_fonts[config_debug.font_type][config_debug.font_size];
                }
                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Size"))
            {
                ImGui::PushItemWidth(110.0f);
                if (ImGui::Combo("##font_size", &config_debug.font_size, "Small\0Medium\0Big\0Large\0\0"))
                {
                    gui_default_font = gui_default_fonts[config_debug.font_type][config_debug.font_size];
                }
                ImGui::PopItemWidth();
                ImGui::EndMenu();
            }

            ImGui::EndMenu();
        }

        ImGui::EndMenu();
    }
#endif
}

static void menu_about(void)
{
    if (ImGui::BeginMenu("About"))
    {
        gui_in_use = true;

        if (ImGui::MenuItem("About " GEARBOY_TITLE " " GEARBOY_VERSION " ..."))
        {
            open_about = true;
        }
        ImGui::EndMenu();
    }
}

static void draw_service_status(void)
{
    bool video_recording = emu_is_video_recording();
    bool vgm_recording = emu_is_vgm_recording();
    bool mcp_running = emu_mcp_is_running();
    LinkCableStatus link = emu_link_cable_get_status();
    bool link_active = link.mode == LinkCableModeConnected;

    if (!video_recording && !vgm_recording && !mcp_running && !link_active)
        return;

    const char* video_recording_status = "REC VIDEO";
    const char* vgm_recording_status = "REC VGM";
    char link_status[64] = {};
    char mcp_status[128] = {};
    bool show_link_status = false;
    bool show_mcp_status = false;
    ImVec4 mcp_color = service_mcp_http_color;

    if (link_active)
    {
        if (link.peer_count > 1)
        {
            snprintf(link_status, sizeof(link_status), "LINK: S%u P%d/%d",
                link.session, link.local_peer_id, link.peer_count);
        }
        else
        {
            snprintf(link_status, sizeof(link_status), "LINK: S%u WAITING",
                link.session);
        }
        show_link_status = true;
    }

    if (mcp_running)
    {
        int transport_mode = emu_mcp_get_transport_mode();
        if (transport_mode == 0)
        {
            snprintf(mcp_status, sizeof(mcp_status), "MCP: STDIO");
            mcp_color = service_mcp_stdio_color;
            show_mcp_status = true;
        }
        else if (transport_mode == 1)
        {
            snprintf(mcp_status, sizeof(mcp_status), "MCP: HTTP (%s:%d)",
                config_emulator.mcp_http_address.c_str(),
                config_emulator.mcp_tcp_port);
            show_mcp_status = true;
        }
    }

    ImGuiStyle& style = ImGui::GetStyle();
    float spacing = style.ItemSpacing.x * 2.0f;
    float dot_radius = ImGui::GetFontSize() * 0.22f;
    float dot_width = (dot_radius * 2.0f) + style.ItemInnerSpacing.x;
    float text_width = 0.0f;

    if (video_recording)
        text_width += dot_width + ImGui::CalcTextSize(video_recording_status).x;
    if (vgm_recording)
    {
        if (text_width > 0.0f)
            text_width += spacing;
        text_width += dot_width + ImGui::CalcTextSize(vgm_recording_status).x;
    }
    if (show_link_status)
    {
        if (text_width > 0.0f)
            text_width += spacing;
        text_width += ImGui::CalcTextSize(link_status).x;
    }
    if (show_mcp_status)
    {
        if (text_width > 0.0f)
            text_width += spacing;
        text_width += ImGui::CalcTextSize(mcp_status).x;
    }

    float status_x = ImGui::GetWindowWidth() - text_width -
        style.ItemSpacing.x - 10.0f;
    float cursor_x = ImGui::GetCursorPosX();

    if (status_x <= cursor_x + style.ItemSpacing.x)
        return;

    ImGui::SameLine(status_x);
    ImGui::AlignTextToFramePadding();

    if (video_recording)
        draw_recording_status(video_recording_status, video_recording_color, dot_radius, dot_width);

    if (vgm_recording)
    {
        if (video_recording)
            ImGui::SameLine(0.0f, spacing);
        draw_recording_status(vgm_recording_status, vgm_recording_color, dot_radius, dot_width);
    }

    if (show_link_status)
    {
        if (video_recording || vgm_recording)
            ImGui::SameLine(0.0f, spacing);
        ImGui::TextColored(service_link_color, "%s", link_status);
    }

    if (show_mcp_status)
    {
        if (video_recording || vgm_recording || show_link_status)
            ImGui::SameLine(0.0f, spacing);
        ImGui::TextColored(mcp_color, "%s", mcp_status);
    }
}

static void draw_recording_status(const char* status, ImVec4 color, float dot_radius, float dot_width)
{
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + dot_width);
    ImGui::TextColored(color, "%s", status);

    ImVec2 text_min = ImGui::GetItemRectMin();
    ImVec2 text_max = ImGui::GetItemRectMax();
    ImVec2 dot_center = ImVec2(text_min.x - dot_width + dot_radius, (text_min.y + text_max.y) * 0.5f);
    ImGui::GetWindowDrawList()->AddCircleFilled(dot_center, dot_radius, ImGui::GetColorU32(color));
}

static bool can_scan_barcode(void)
{
    if (emu_is_empty() || gui_is_rom_loading() || emu_is_rom_loading())
        return false;

    GB_BarcodeBoyStatus status = emu_get_core()->GetBarcodeBoyStatus();

    return status != GB_BarcodeBoyStatus_Disabled && status != GB_BarcodeBoyStatus_Sending;
}

static void file_dialogs(void)
{
    gui_file_dialog_process_results();

    if (open_rom || gui_shortcut_open_rom)
    {
        gui_shortcut_open_rom = false;
        gui_file_dialog_open_rom();
    }
    if (open_ram)
        gui_file_dialog_load_ram();
    if (save_ram)
        gui_file_dialog_save_ram();
    if (open_state)
        gui_file_dialog_load_state();
    if (save_state)
        gui_file_dialog_save_state();
    if (save_screenshot)
        gui_file_dialog_save_screenshot();
    if (save_vgm)
        gui_file_dialog_save_vgm();
    if (save_video)
        gui_file_dialog_save_video();
    if (choose_savestates_path)
        gui_file_dialog_choose_savestate_path();
    if (choose_screenshots_path)
        gui_file_dialog_choose_screenshot_path();
    if (choose_video_recordings_path)
        gui_file_dialog_choose_video_recording_path();
    if (choose_backup_ram_path)
        gui_file_dialog_choose_saves_path();
    if (open_dmg_bootrom)
        gui_file_dialog_load_dmg_bootrom();
    if (open_gbc_bootrom)
        gui_file_dialog_load_gbc_bootrom();
    if (open_sgb_bios)
        gui_file_dialog_load_sgb_bios();
    if (save_debug_settings)
        gui_file_dialog_save_debug_settings();
    if (load_debug_settings)
        gui_file_dialog_load_debug_settings();
    if (open_about)
    {
        gui_dialog_in_use = true;
        ImGui::OpenPopup("About " GEARBOY_TITLE);
    }

    if (open_load_defaults)
    {
        gui_dialog_in_use = true;
        ImGui::OpenPopup("Load Default Settings");
    }

    if (open_barcode || gui_shortcut_scan_barcode)
    {
        gui_shortcut_scan_barcode = false;

        if (can_scan_barcode())
            ImGui::OpenPopup("Scan Barcode");
    }

    gui_popup_modal_barcode();
    gui_popup_modal_about();
    gui_popup_modal_load_defaults();
}

static void keyboard_configuration_item(const char* text, SDL_Scancode* key, int player)
{
    ImGui::Text("%s", text);
    ImGui::SameLine(120);

    char button_label[256];
    snprintf(button_label, 256, "%s##%s%d", SDL_GetKeyName(SDL_GetKeyFromScancode(*key, SDL_KMOD_NONE, false)), text, player);

    if (ImGui::Button(button_label, ImVec2(90,0)))
    {
        gui_configured_key = key;
        ImGui::OpenPopup("Keyboard Configuration");
    }

    ImGui::SameLine();

    char remove_label[256];
    snprintf(remove_label, sizeof(remove_label), "X##rk%s%d", text, player);

    if (ImGui::Button(remove_label))
    {
        *key = SDL_SCANCODE_UNKNOWN;
    }
}

static void gamepad_configuration_item(const char* text, int* button, int player)
{
    ImGui::Text("%s", text);
    ImGui::SameLine(130);

    const char* button_name = "";

    if (*button == SDL_GAMEPAD_BUTTON_INVALID)
    {
        button_name = "";
    }
    else if (*button >= 0 && *button < SDL_GAMEPAD_BUTTON_COUNT)
    {
        static const char* gamepad_names[21] = {"A", "B", "X" ,"Y", "BACK", "GUIDE", "START", "L3", "R3", "L1", "R1", "UP", "DOWN", "LEFT", "RIGHT", "MISC", "PAD1", "PAD2", "PAD3", "PAD4", "TOUCH"};
        button_name = gamepad_names[*button];
    }
    else if (*button >= GAMEPAD_VBTN_AXIS_BASE)
    {
        int axis = *button - GAMEPAD_VBTN_AXIS_BASE;
        if (axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER)
            button_name = "L2";
        else if (axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)
            button_name = "R2";
        else
            button_name = "??";
    }

    char button_label[256];
    snprintf(button_label, sizeof(button_label), "%s##%s%d", button_name, text, player);

    if (ImGui::Button(button_label, ImVec2(70,0)))
    {
        gui_configured_button = button;
        ImGui::OpenPopup("Gamepad Configuration");
    }

    ImGui::SameLine();

    char remove_label[256];
    snprintf(remove_label, sizeof(remove_label), "X##rg%s%d", text, player);

    if (ImGui::Button(remove_label))
    {
        *button = SDL_GAMEPAD_BUTTON_INVALID;
    }
}

static void hotkey_configuration_item(const char* text, config_Hotkey* hotkey)
{
    ImGui::Text("%s", text);
    ImGui::SameLine(150);

    char button_label[256];
    snprintf(button_label, sizeof(button_label), "%s##%s", hotkey->str[0] != '\0' ? hotkey->str : "<None>", text);

    if (ImGui::Button(button_label, ImVec2(150,0)))
    {
        gui_configured_hotkey = hotkey;
        ImGui::OpenPopup("Hotkey Configuration");
    }

    ImGui::SameLine();

    char remove_label[256];
    snprintf(remove_label, sizeof(remove_label), "X##rh%s", text);

    if (ImGui::Button(remove_label))
    {
        hotkey->key = SDL_SCANCODE_UNKNOWN;
        hotkey->mod = SDL_KMOD_NONE;
        config_update_hotkey_string(hotkey);
    }
}

static void gamepad_device_selector(int player)
{
    if (player < 0 || player >= GEARBOY_MAX_GAMEPADS)
        return;

    const int max_detected_gamepads = 32;
    SDL_JoystickID id_map[max_detected_gamepads];
    id_map[0] = 0;
    int count = 1;

    std::string items;
    items.reserve(4096);
    items.append("<None>");
    items.push_back('\0');
    float text_width = ImGui::CalcTextSize("<None>").x;

    Gamepad_Detected_Info detected[max_detected_gamepads];
    int num_detected = gamepad_get_detected(detected, max_detected_gamepads);

    SDL_JoystickID current_id = 0;
    if (IsValidPointer(gamepad_controller[player]))
        current_id = SDL_GetJoystickID(SDL_GetGamepadJoystick(gamepad_controller[player]));

    int selected = 0;

    for (int i = 0; i < num_detected && count < max_detected_gamepads; i++)
    {
        const char* name = detected[i].name;
        if (!IsValidPointer(name))
            name = "Unknown Gamepad";

        id_map[count] = detected[i].id;

        if (current_id == detected[i].id)
            selected = count;

        size_t len = strlen(detected[i].guid_str);
        const char* id_8 = detected[i].guid_str + (len > 8 ? len - 8 : 0);

        char label[192];
        snprintf(label, sizeof(label), "%s (ID: %s)", name, id_8);

        items.append(label);
        items.push_back('\0');
        text_width = MAX(text_width, ImGui::CalcTextSize(label).x);
        count++;
    }

    items.push_back('\0');

    char label[32];
    snprintf(label, sizeof(label), "##device_player%d", player + 1);

    ImGui::PushItemWidth(text_width + (ImGui::GetStyle().FramePadding.x * 2.0f) + ImGui::GetFrameHeight());

    if (ImGui::Combo(label, &selected, items.c_str()))
    {
        SDL_JoystickID instance_id = id_map[selected];
        gamepad_assign(player, instance_id);
    }

    ImGui::PopItemWidth();
}

static void draw_savestate_slot_info(int slot)
{
    if (emu_savestates[slot].rom_name[0] != 0)
    {
        if (emu_savestates[slot].version < GB_SAVESTATE_MIN_VERSION || emu_savestates[slot].version > GB_SAVESTATE_VERSION)
        {
            if (emu_savestates[slot].version == GB_SAVESTATE_LEGACY_VERSION)
            {
                ImGui::TextColored(yellow, "This save state is from an older version");
            }
            else
            {
                ImGui::TextColored(red, "This save state is from an older version and will not work");
                if (emu_savestates[slot].emu_build[0] != 0)
                    ImGui::TextColored(red, "Use %s - %s", GEARBOY_TITLE, emu_savestates[slot].emu_build);
            }
            ImGui::Separator();
        }

        ImGui::Text("%s", emu_savestates[slot].rom_name);

        char date[64];
        get_date_time_string(emu_savestates[slot].timestamp, date, sizeof(date));
        ImGui::Text("%s", date);

        if (IsValidPointer(emu_savestates_screenshots[slot].data))
        {
            float width = (float)emu_savestates_screenshots[slot].width;
            float height = (float)emu_savestates_screenshots[slot].height;
            ImGui::Image((ImTextureID)(intptr_t)ogl_renderer_emu_savestates,
                ImVec2((height / 3.0f) * 4.0f, height),
                ImVec2(0, 0),
                ImVec2(width / (float)SYSTEM_TEXTURE_WIDTH, height / (float)SYSTEM_TEXTURE_HEIGHT));
        }
    }
    else
    {
        ImGui::TextColored(gray, "Slot %d is empty", slot + 1);
    }
}
