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
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "gearboy.h"
#include "config.h"
#include "gui.h"
#include "gui_filedialogs.h"
// #include "gui_debug_disassembler.h"
#include "ogl_renderer.h"
#include "emu.h"
#include "display.h"
#include "utils.h"
#include "single_instance.h"
#include "gamepad.h"
#include "events.h"

#define APPLICATION_IMPORT
#include "application.h"

#if defined(DEBUG_GEARBOY)
#define WINDOW_TITLE GEARBOY_TITLE " " GEARBOY_VERSION " (DEBUG)"
#else
#define WINDOW_TITLE GEARBOY_TITLE " " GEARBOY_VERSION
#endif

enum Init_Stage
{
    Init_None = 0,
    Init_SDL,
    Init_Gamepad,
    Init_Emulator,
    Init_GUI,
    Init_ImGui,
    Init_Renderer
};

static Init_Stage init_stage = Init_None;
static bool running = true;
static bool paused_by_focus_loss = false;
static bool window_settings_pending = false;
static bool window_resizable = true;
static Uint64 mouse_last_motion_time = 0;
static const Uint64 mouse_hide_timeout_ms = 1500;
static SDL_DisplayID current_display_id = 0;
static bool pending_gl_context_recreate = false;

bool g_mcp_stdio_mode = false;

static bool sdl_init(void);
static void sdl_destroy(void);
static void sdl_events(void);
static void sdl_events_quit(const SDL_Event* event);
static void sdl_events_app(const SDL_Event* event);
static bool is_mouse_captured(void);
static bool is_captured_mouse_event(const SDL_Event* event);
static void handle_mouse_cursor(void);
static void handle_menu(void);
static void handle_window_resizable(void);
static void handle_single_instance(void);
static void run_emulator(void);
static void apply_window_settings(void);
static void save_window_size(void);

#if defined(__APPLE__)
static void* macos_nswindow = NULL;
static bool macos_new_instance_enabled = false;
extern "C" void macos_install_fullscreen_observer(void* nswindow, void(*enter_cb)(), void(*exit_cb)());
extern "C" void macos_set_native_fullscreen(void* nswindow, bool enter);
extern "C" void macos_refocus_window(void* nswindow);
extern "C" void macos_install_dock_menu(void);
extern "C" void macos_remove_dock_menu(void);
extern "C" void macos_launch_new_instance(void);
#endif

int application_init(const ApplicationParams& params)
{
    Log("\n%s", GEARBOY_TITLE_ASCII);
    Log("%s %s Desktop App", GEARBOY_TITLE, GEARBOY_VERSION);

    application_show_menu = true;

    if (params.force_fullscreen)
    {
        config_emulator.fullscreen = true;
    }
    else if (params.force_windowed)
    {
        config_emulator.fullscreen = false;
    }

    if (!sdl_init())
    {
        Error("Failed to initialize SDL");
        sdl_destroy();
        return 1;
    }

    init_stage = Init_SDL;

    if (!gamepad_init())
    {
        Error("Failed to initialize gamepad subsystem");
        return 2;
    }

    init_stage = Init_Gamepad;

    if (!emu_init())
    {
        Error("Failed to initialize emulator");
        return 3;
    }

    init_stage = Init_Emulator;

    if (!gui_init())
    {
        Error("Failed to initialize GUI");
        return 4;
    }

    init_stage = Init_GUI;

    if (!ImGui_ImplSDL3_InitForOpenGL(application_sdl_window, display_gl_context))
    {
        Error("Failed to initialize ImGui for SDL3");
        return 5;
    }

    init_stage = Init_ImGui;

    if (!ogl_renderer_init())
    {
        Error("Failed to initialize renderer");
        return 6;
    }

    init_stage = Init_Renderer;

    application_apply_settings();

    bool rom_file_argument = IsValidPointer(params.rom_file) && (strlen(params.rom_file) > 0);
    bool symbol_file_argument = IsValidPointer(params.symbol_file) && (strlen(params.symbol_file) > 0);

    if (rom_file_argument)
    {
        Log("Rom file argument: %s", params.rom_file);
        if (symbol_file_argument)
            Log("Symbol file argument: %s", params.symbol_file);
        gui_load_rom(params.rom_file, params.symbol_file);
    }

    if (!rom_file_argument && symbol_file_argument)
    {
        Log("Symbol file argument: %s", params.symbol_file);
        // gui_debug_reset_symbols();
        // gui_debug_load_symbols_file(params.symbol_file);
    }

    if ((params.state_slot > 0) || IsValidPointer(params.state_file))
        gui_load_state_after_media(params.state_slot, params.state_file);

    if (params.mcp_mode >= 0)
    {
        const char* mcp_http_address = params.mcp_http_address.empty() ? "127.0.0.1" : params.mcp_http_address.c_str();
        if (params.mcp_mode == 0)
            Log("Auto-starting MCP server (mode: stdio)...");
        else
            Log("Auto-starting MCP server (mode: http, address: %s, port: %d)...", mcp_http_address, params.mcp_tcp_port);
        emu_mcp_set_transport(params.mcp_mode, params.mcp_tcp_port, mcp_http_address);
        emu_mcp_start();
    }

    if (params.link_cable_session_set)
        emu_link_cable_connect(params.link_cable_session);

    application_refocus_window();

    return 0;
}

void application_apply_settings(void)
{
    if (config_emulator.allow_screensaver)
        SDL_EnableScreenSaver();
    else
        SDL_DisableScreenSaver();

    paused_by_focus_loss = false;
    window_settings_pending = !config_emulator.fullscreen;
    bool was_fullscreen = (SDL_GetWindowFlags(application_sdl_window) & SDL_WINDOW_FULLSCREEN) != 0;
    application_trigger_fullscreen(config_emulator.fullscreen);

    // Native fullscreen transitions finish asynchronously.
    if (!was_fullscreen)
        apply_window_settings();

    display_use_vsync_if_enabled();
}

void application_destroy(void)
{
#if defined(__APPLE__)
    if (init_stage >= Init_SDL)
        macos_remove_dock_menu();
#endif

    if (init_stage == Init_Renderer)
    {
        save_window_size();
        ogl_renderer_destroy();
    }

    if (init_stage >= Init_ImGui)
        ImGui_ImplSDL3_Shutdown();
    if (init_stage >= Init_GUI)
        gui_destroy();
    if (init_stage >= Init_Emulator)
        emu_destroy();
    if (init_stage >= Init_Gamepad)
        gamepad_destroy();
    if (init_stage >= Init_SDL)
        sdl_destroy();

    init_stage = Init_None;
    single_instance_destroy();
}

void application_mainloop(void)
{
    Log("Running main loop...");

    while (running)
    {
        display_begin_frame();
        sdl_events();

        if (pending_gl_context_recreate && config_video.sync_mode != config_VideoSync_Disabled && !display_is_vsync_forced_off())
        {
            pending_gl_context_recreate = false;
            if (!display_recreate_gl_context())
            {
                Error("Unable to restore the OpenGL renderer");
                init_stage = Init_GUI;
                break;
            }
        }

        handle_mouse_cursor();
        handle_menu();
        handle_window_resizable();
        handle_single_instance();
        run_emulator();
        display_render();
        display_frame_throttle();
    }
}

void application_trigger_quit(void)
{
    SDL_Event event;
    SDL_zero(event);
    event.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&event);
}

#if defined(__APPLE__)

static void on_enter_fullscreen()
{
    config_emulator.fullscreen = true;
}

static void on_exit_fullscreen()
{
    config_emulator.fullscreen = false;
}

#endif

void application_trigger_fullscreen(bool fullscreen)
{
#if defined(__APPLE__)
    macos_set_native_fullscreen(macos_nswindow, fullscreen);
#else
    if (fullscreen)
    {
        if (config_emulator.fullscreen_mode == 1)
        {
            // Exclusive fullscreen: set a display mode
            SDL_DisplayID display = SDL_GetDisplayForWindow(application_sdl_window);
            const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(display);
            SDL_SetWindowFullscreenMode(application_sdl_window, mode);
        }
        else
        {
            // Borderless fullscreen (default): pass NULL for desktop fullscreen
            SDL_SetWindowFullscreenMode(application_sdl_window, NULL);
        }

        SDL_SetWindowFullscreen(application_sdl_window, true);
        SDL_ERROR("SDL_SetWindowFullscreen");
    }
    else
    {
        SDL_SetWindowFullscreen(application_sdl_window, false);
        SDL_ERROR("SDL_SetWindowFullscreen");
    }
    config_emulator.fullscreen = fullscreen;
#endif

    mouse_last_motion_time = SDL_GetTicks();
    display_update_frame_pacing();
}

void application_trigger_fit_to_content(int width, int height)
{
    SDL_SetWindowSize(application_sdl_window, width, height);
}

void application_refocus_window(void)
{
    if (!application_sdl_window)
        return;

    SDL_RaiseWindow(application_sdl_window);

#if defined(__APPLE__)
    macos_refocus_window(macos_nswindow);
#endif
}

void application_update_title_with_rom(const char* rom)
{
    if (!application_sdl_window)
        return;

    char final_title[256];
    snprintf(final_title, 256, "%s - %s", WINDOW_TITLE, rom);
    SDL_SetWindowTitle(application_sdl_window, final_title);
}

bool application_check_single_instance(const char* rom_file, const char* symbol_file)
{
#if defined(__APPLE__)
    macos_new_instance_enabled = !config_debug.single_instance;
#endif

    if (!config_debug.single_instance)
        return true;

    single_instance_init(GEARBOY_TITLE);

    if (!single_instance_try_lock())
    {
        if (rom_file != NULL || symbol_file != NULL)
            single_instance_send_message(rom_file, symbol_file);

        single_instance_destroy();
        return false;
    }

    return true;
}

#if defined(__APPLE__)
bool application_can_launch_new_instance(void)
{
    return macos_new_instance_enabled;
}

void application_launch_new_instance(void)
{
    if (macos_new_instance_enabled)
        macos_launch_new_instance();
}
#endif

static bool sdl_init(void)
{
    Debug("Initializing SDL...");

    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, config_emulator.allow_screensaver ? "1" : "0");

#if defined(_WIN32)
    SDL_SetHint(SDL_HINT_WINDOWS_ENABLE_MENU_MNEMONICS, "1");
#endif

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_SENSOR))
    {
        SDL_ERROR("SDL_Init");
        return false;
    }

    int sdl_version = SDL_GetVersion();
    application_sdl_version_major = SDL_VERSIONNUM_MAJOR(sdl_version);
    application_sdl_version_minor = SDL_VERSIONNUM_MINOR(sdl_version);
    application_sdl_version_patch = SDL_VERSIONNUM_MICRO(sdl_version);

    Log("Using SDL %d.%d.%d", application_sdl_version_major, application_sdl_version_minor, application_sdl_version_patch);

    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BUFFER_SIZE, 32);
    SDL_GL_SetAttribute(SDL_GL_FLOATBUFFERS, 0);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
#if defined(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE)
    SDL_GL_SetAttribute(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE, 0);
#endif
#if defined(__APPLE__)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
#endif
    SDL_WindowFlags window_flags = (SDL_WindowFlags)(SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);

    if (config_emulator.maximized)
        window_flags = (SDL_WindowFlags)(window_flags | SDL_WINDOW_MAXIMIZED);

    float content_scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    if (content_scale <= 0.0f)
        content_scale = 1.0f;

    application_sdl_window = SDL_CreateWindow(WINDOW_TITLE, (int)(config_emulator.window_width * content_scale), (int)(config_emulator.window_height * content_scale), window_flags);

    if (!application_sdl_window)
    {
        SDL_ERROR("SDL_CreateWindow");
        return false;
    }

    SDL_SetWindowPosition(application_sdl_window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);

    display_gl_context = SDL_GL_CreateContext(application_sdl_window);

#if defined(__linux__)
    if (!display_gl_context)
    {
        Log("Unable to create OpenGL 3.3 context, trying the default OpenGL context");
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 0);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, 0);
        display_gl_context = SDL_GL_CreateContext(application_sdl_window);
    }
#endif

    if (!display_gl_context)
    {
        SDL_ERROR("SDL_GL_CreateContext");
        return false;
    }

    if (!SDL_GL_MakeCurrent(application_sdl_window, display_gl_context))
    {
        SDL_ERROR("SDL_GL_MakeCurrent");
        return false;
    }

#if defined(__APPLE__)
    void* nswindow = (void*)SDL_GetPointerProperty(SDL_GetWindowProperties(application_sdl_window), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
    if (nswindow)
    {
        macos_nswindow = nswindow;
        macos_install_fullscreen_observer(nswindow, on_enter_fullscreen, on_exit_fullscreen);
    }

    if (macos_new_instance_enabled)
        macos_install_dock_menu();
#endif

    display_use_vsync_if_enabled();
    display_check_mixed_refresh_rates();

    SDL_SetWindowMinimumSize(application_sdl_window, (int)(500 * content_scale), (int)(300 * content_scale));

    float display_scale = SDL_GetWindowDisplayScale(application_sdl_window);
    Log("Display scale: %.2f", display_scale);

    return true;
}

static void sdl_destroy(void)
{
    if (display_gl_context)
        SDL_GL_DestroyContext(display_gl_context);
    if (application_sdl_window)
        SDL_DestroyWindow(application_sdl_window);

    display_gl_context = NULL;
    application_sdl_window = NULL;
    SDL_Quit();
}

static bool is_mouse_captured(void)
{
    return config_emulator.capture_mouse && !ImGui::IsPopupOpen(NULL, ImGuiPopupFlags_AnyPopup);
}

static bool is_captured_mouse_event(const SDL_Event* event)
{
    if (!is_mouse_captured())
        return false;

    if (event->type != SDL_EVENT_MOUSE_MOTION && event->type != SDL_EVENT_MOUSE_WHEEL &&
        event->type != SDL_EVENT_MOUSE_BUTTON_DOWN)
        return false;

    return SDL_GetWindowFromEvent(event) == application_sdl_window;
}

static void handle_mouse_cursor(void)
{
    if (!config_debug.debug && gui_main_window_hovered && !gui_has_open_window())
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    else if (!config_debug.debug && config_emulator.fullscreen && !config_emulator.always_show_menu)
    {
        Uint64 now = SDL_GetTicks();

        if ((now - mouse_last_motion_time) < mouse_hide_timeout_ms)
            ImGui::SetMouseCursor(ImGuiMouseCursor_Arrow);
        else
            ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    }
    else
        ImGui::SetMouseCursor(ImGuiMouseCursor_Arrow);

    bool mouse_captured = is_mouse_captured();

    if (mouse_captured && !SDL_GetWindowRelativeMouseMode(application_sdl_window))
        ImGui::GetIO().AddMousePosEvent(-FLT_MAX, -FLT_MAX);

    SDL_SetWindowRelativeMouseMode(application_sdl_window, mouse_captured);
}

static void handle_menu(void)
{
    if (config_emulator.always_show_menu)
        application_show_menu = true;
    else if (config_debug.debug)
        application_show_menu = true;
    else if (config_emulator.fullscreen)
        application_show_menu = config_emulator.always_show_menu;
    else
        application_show_menu = true;
}

static void handle_window_resizable(void)
{
    bool resizable = !emu_is_video_recording();

    if (resizable == window_resizable)
        return;

    window_resizable = resizable;
    SDL_SetWindowResizable(application_sdl_window, resizable);
}

static void handle_single_instance(void)
{
    if (!config_debug.single_instance || !single_instance_is_primary())
        return;

    single_instance_poll();

    static char s_pending_rom_path[4096];
    static char s_pending_symbol_path[4096];
    if (single_instance_get_pending_load(s_pending_rom_path, sizeof(s_pending_rom_path), s_pending_symbol_path, sizeof(s_pending_symbol_path)))
    {
        if (s_pending_rom_path[0] != '\0')
            gui_load_rom(s_pending_rom_path, s_pending_symbol_path);
        else if (s_pending_symbol_path[0] != '\0')
        {
            // gui_debug_reset_symbols();
            // gui_debug_load_symbols_file(s_pending_symbol_path);
        }
    }
}

static void sdl_events(void)
{
    SDL_Event event;

    while (SDL_PollEvent(&event))
    {
        bool file_dialog_active = gui_file_dialog_is_active();

        sdl_events_quit(&event);

        if (running)
        {
            sdl_events_app(&event);

            bool captured = events_is_keyboard_captured();
            bool keyboard_available = !file_dialog_active && !gui_entry_popup_active && !ImGui::GetIO().WantCaptureKeyboard &&
                !(captured && gui_in_use);
            bool captured_event = captured && keyboard_available && (event.type == SDL_EVENT_KEY_DOWN ||
                event.type == SDL_EVENT_TEXT_INPUT || event.type == SDL_EVENT_TEXT_EDITING);

            if (!file_dialog_active && !captured_event && !is_captured_mouse_event(&event))
                ImGui_ImplSDL3_ProcessEvent(&event);

            if (event.type == SDL_EVENT_KEY_UP || (event.type == SDL_EVENT_KEY_DOWN && keyboard_available))
                events_shortcuts(&event);

            if (!file_dialog_active)
                events_handle_emu_event(&event);
        }
    }

    gamepad_check_shortcuts(0);
}

static void sdl_events_quit(const SDL_Event* event)
{
    if (event->type == SDL_EVENT_QUIT)
    {
        running = false;
        return;
    }

    if (event->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event->window.windowID == SDL_GetWindowID(application_sdl_window))
    {
        running = false;
        return;
    }
}

static void sdl_events_app(const SDL_Event* event)
{
    switch (event->type)
    {
        case (SDL_EVENT_DROP_FILE):
        {
            const char* dropped_filedir = event->drop.data;
            gui_load_rom(dropped_filedir);
            application_refocus_window();
            break;
        }
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
        {
            display_use_vsync_if_enabled();
            if (config_emulator.pause_when_inactive && !emu_mcp_is_running() && paused_by_focus_loss)
                emu_resume();
            paused_by_focus_loss = false;
            break;
        }
        case SDL_EVENT_WINDOW_FOCUS_LOST:
        {
            events_release_rewind();
            events_set_keyboard_capture(false);
            display_disable_vsync();
            if (config_emulator.pause_when_inactive && !emu_link_cable_is_active() && !emu_mcp_is_running())
            {
                paused_by_focus_loss = !emu_is_paused();
                emu_pause();
            }
            break;
        }
        case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
        case SDL_EVENT_WINDOW_RESTORED:
        {
            if (event->window.windowID == SDL_GetWindowID(application_sdl_window))
                apply_window_settings();
            break;
        }
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        {
            SDL_DisplayID new_display = SDL_GetDisplayForWindow(application_sdl_window);
            if (new_display != current_display_id)
            {
                current_display_id = new_display;
                display_check_mixed_refresh_rates();
                pending_gl_context_recreate = true;

                if (config_video.sync_mode == config_VideoSync_Disabled || display_is_vsync_forced_off())
                    display_update_frame_pacing();
            }
            break;
        }
        case SDL_EVENT_DISPLAY_ADDED:
        case SDL_EVENT_DISPLAY_REMOVED:
        {
            display_check_mixed_refresh_rates();
            break;
        }
        case (SDL_EVENT_MOUSE_MOTION):
        {
            mouse_last_motion_time = SDL_GetTicks();
            break;
        }
        case SDL_EVENT_GAMEPAD_ADDED:
        {
            gamepad_add();
            break;
        }
        case SDL_EVENT_GAMEPAD_REMOVED:
        {
            gamepad_remove(event->gdevice.which);
            break;
        }
    }
}

static void run_emulator(void)
{
    if (!display_should_run_emu_frame())
        return;

    if (!events_input_updated())
        events_emu();

    config_emulator.paused = emu_is_paused();
    emu_audio_sync = config_audio.sync;
    emu_audio_rate_control = display_is_vsync_pacing();
    emu_audio_ratio = display_get_audio_ratio();
    emu_update();

    if (display_should_run_catch_up_frame())
    {
        ogl_renderer_flush_recording();
        emu_update();
    }

    events_reset_input();

    display_update_vsync_state();
}

static void apply_window_settings(void)
{
    if (!window_settings_pending)
        return;

    SDL_WindowFlags flags = SDL_GetWindowFlags(application_sdl_window);
    if (flags & SDL_WINDOW_FULLSCREEN)
        return;

    if (config_emulator.maximized)
    {
        window_settings_pending = false;
        SDL_MaximizeWindow(application_sdl_window);
        SDL_ERROR("SDL_MaximizeWindow");
        return;
    }

    if (flags & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))
    {
        if (!SDL_RestoreWindow(application_sdl_window))
        {
            SDL_ERROR("SDL_RestoreWindow");
            window_settings_pending = false;
        }
        return;
    }

    window_settings_pending = false;
    float content_scale = SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(application_sdl_window));
    if (content_scale <= 0.0f)
        content_scale = 1.0f;
    SDL_SetWindowSize(application_sdl_window, (int)(config_emulator.window_width * content_scale),
        (int)(config_emulator.window_height * content_scale));
    SDL_ERROR("SDL_SetWindowSize");
}

static void save_window_size(void)
{
    if (!config_emulator.fullscreen && !window_settings_pending)
    {
        int width, height;
        SDL_GetWindowSize(application_sdl_window, &width, &height);
        float content_scale = SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(application_sdl_window));
        if (content_scale <= 0.0f)
            content_scale = 1.0f;
        config_emulator.window_width = (int)(width / content_scale);
        config_emulator.window_height = (int)(height / content_scale);
        config_emulator.maximized = (SDL_GetWindowFlags(application_sdl_window) & SDL_WINDOW_MAXIMIZED);
    }
}
