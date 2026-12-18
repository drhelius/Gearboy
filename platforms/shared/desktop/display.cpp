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
#include "ogl_renderer.h"
#include "emu.h"
#include "application.h"
#include "rewind.h"
#include "sound_queue.h"

#define DISPLAY_IMPORT
#include "display.h"

static const double k_display_max_rate_skew = 0.01;
static const double k_display_min_divided_rate = 45.0;
static const double k_display_catch_up_decay = 4.0;

static Uint64 frame_time_start = 0;
static Uint64 frame_time_end = 0;
static double monitor_refresh_rate = 60.0;
static double content_frame_rate = 60.0;
static bool emu_frame_skipped = false;
static int last_vsync_state = -1;
static bool multi_monitor_mixed_refresh = false;
static bool last_link_cable_connected = false;
static bool swap_divider_unsupported = false;
static int swap_divider_frames = 0;
static Uint64 swap_divider_start = 0;
static int swap_divider_sync_waits = 0;
static Uint64 catch_up_last_swap = 0;
static int catch_up_interval = 0;
static double catch_up_debt = 0.0;
static double catch_up_work = 0.0;
static bool catch_up_ready = false;
static bool timed_active = false;
static Uint64 timed_start = 0;
static Uint64 timed_refreshes = 0;
static double timed_due = 0.0;
static int timed_pending = 0;

static bool display_is_vrr_enabled(void);
static bool display_is_window_focused(void);
static bool display_is_timed_pacing(void);
static int display_get_timed_frames(void);
static double display_get_pacing_frame_rate(void);
static bool display_is_near_content_rate(double frame_rate);
static int display_get_swap_divider(void);
static void display_check_swap_divider(void);
static void display_disable_swap_divider(int interval);
static double display_get_presented_frame_rate(void);
static bool display_can_catch_up(void);
static void display_update_catch_up(Uint64 swap_start);
static bool display_update_content_frame_rate(void);
static void display_set_swap_interval(bool enabled);

void display_begin_frame(void)
{
    frame_time_start = SDL_GetPerformanceCounter();
}

void display_render(void)
{
    ogl_renderer_begin_render();
    ImGui_ImplSDL3_NewFrame();
    gui_render();
    ogl_renderer_render(!emu_frame_skipped);
    ogl_renderer_end_render();

    Uint64 swap_start = SDL_GetPerformanceCounter();
    SDL_GL_SwapWindow(application_sdl_window);
    display_update_catch_up(swap_start);
}

void display_frame_throttle(void)
{
    frame_time_end = SDL_GetPerformanceCounter();

    if (emu_is_empty() || emu_is_paused() || emu_is_debug_idle() || !emu_is_audio_open() || config_emulator.ffwd)
    {
        Uint64 count_per_sec = SDL_GetPerformanceFrequency();
        float elapsed = (float)(frame_time_end - frame_time_start) / (float)count_per_sec;
        elapsed *= 1000.0f;

        float min = 16.666f;

        if (config_emulator.ffwd)
        {
            switch (config_emulator.ffwd_speed)
            {
                case 0:
                    min = 16.666f / 1.5f;
                    break;
                case 1: 
                    min = 16.666f / 2.0f;
                    break;
                case 2:
                    min = 16.666f / 2.5f;
                    break;
                case 3:
                    min = 16.666f / 3.0f;
                    break;
                default:
                    min = 0.0f;
            }
        }

        if (elapsed < min)
            SDL_Delay((Uint32)(min - elapsed));
    }
}

bool display_should_run_emu_frame(void)
{
    emu_frame_skipped = false;
    timed_pending = 0;

    if (display_is_vrr_enabled())
        return true;

    if (display_update_content_frame_rate() && config_video.sync_mode == config_VideoSync_Fixed)
        display_use_vsync_if_enabled();

    if (config_video.sync_mode == config_VideoSync_Fixed && last_vsync_state >= 1
        && !emu_is_empty() && !emu_is_paused()
        && !emu_is_debug_idle() && emu_is_audio_open() && !config_emulator.ffwd
        && !emu_link_cable_is_cable_connected())
    {
        if (last_vsync_state > 1)
            display_check_swap_divider();
        else if (!display_is_near_content_rate(monitor_refresh_rate))
        {
            int frames = display_get_timed_frames();
            timed_pending = frames - 1;
            emu_frame_skipped = frames == 0;
            return frames > 0;
        }
    }

    timed_active = false;
    return true;
}

void display_use_vsync_if_enabled(void)
{
    if (config_emulator.ffwd && !rewind_is_active())
    {
        display_disable_vsync();
        return;
    }

    display_update_frame_pacing();

    bool effective = config_video.sync_mode != config_VideoSync_Disabled &&
        !display_is_vsync_forced_off() &&
        !emu_link_cable_is_cable_connected();

    if (!display_is_window_focused())
        effective = false;

    display_set_swap_interval(effective);
}

void display_disable_vsync(void)
{
    display_set_swap_interval(false);
    display_update_frame_pacing();
}

void display_update_vsync_state(void)
{
    bool connected = emu_link_cable_is_cable_connected();

    if (connected == last_link_cable_connected)
        return;

    last_link_cable_connected = connected;
    display_use_vsync_if_enabled();
}

void display_update_frame_pacing(void)
{
    SDL_DisplayID display = SDL_GetDisplayForWindow(application_sdl_window);

    if (display == 0)
        display = SDL_GetPrimaryDisplay();

    double refresh_rate = 60.0;
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(display);

    if (mode)
    {
        if (mode->refresh_rate_numerator > 0 && mode->refresh_rate_denominator > 0)
            refresh_rate = (double)mode->refresh_rate_numerator / (double)mode->refresh_rate_denominator;
        else if (mode->refresh_rate > 0.0f)
            refresh_rate = (double)mode->refresh_rate;
    }

    if (refresh_rate < monitor_refresh_rate - 0.000001 || refresh_rate > monitor_refresh_rate + 0.000001)
    {
        monitor_refresh_rate = refresh_rate;
        timed_active = false;
    }

    display_update_content_frame_rate();

    Debug("Monitor refresh rate: %.3f Hz, content frame rate: %.3f FPS%s",
        monitor_refresh_rate, content_frame_rate, display_is_vrr_enabled() ? " (VRR)" : "");
}

void display_check_mixed_refresh_rates(void)
{
    int count = 0;
    SDL_DisplayID* displays = SDL_GetDisplays(&count);

    if (!displays || count <= 1)
    {
        if (displays)
            SDL_free(displays);
        multi_monitor_mixed_refresh = false;
        return;
    }

    int first_rate = 0;
    bool mixed = false;

    for (int i = 0; i < count; i++)
    {
        const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(displays[i]);
        if (mode && mode->refresh_rate > 0)
        {
            int rate = (int)mode->refresh_rate;
            if (first_rate == 0)
                first_rate = rate;
            else if (rate != first_rate)
            {
                mixed = true;
                break;
            }
        }
    }

    SDL_free(displays);

    if (mixed != multi_monitor_mixed_refresh)
    {
        multi_monitor_mixed_refresh = mixed;
        if (mixed)
            Log("Multiple monitors with different refresh rates detected");

        if (display_is_vsync_forced_off())
        {
            display_set_swap_interval(false);
            Debug("Vsync forced off: multi-viewport with mixed refresh rate monitors");
        }
        else if (config_video.sync_mode != config_VideoSync_Disabled)
        {
            display_use_vsync_if_enabled();
        }
    }
}

bool display_is_vsync_forced_off(void)
{
    return config_debug.debug && config_debug.multi_viewport && multi_monitor_mixed_refresh;
}

bool display_is_vsync_pacing(void)
{
    return config_video.sync_mode == config_VideoSync_Fixed && last_vsync_state >= 1 && !config_emulator.ffwd;
}

float display_get_audio_ratio(void)
{
    if (!display_is_vsync_pacing())
        return 1.0f;

    return (float)(display_get_presented_frame_rate() / content_frame_rate);
}

bool display_should_run_catch_up_frame(void)
{
    if (timed_pending > 0)
    {
        timed_pending--;
        return true;
    }

    if (!catch_up_ready || !display_can_catch_up())
        return false;

    catch_up_ready = false;
    catch_up_debt -= 1.0 / content_frame_rate;
    return true;
}

static bool display_init_gl_context(SDL_GLContext context)
{
    if (!SDL_GL_MakeCurrent(application_sdl_window, context))
    {
        Error("Could not bind OpenGL context: %s", SDL_GetError());
        return false;
    }

    if (!ImGui_ImplSDL3_InitForOpenGL(application_sdl_window, context))
    {
        Error("Failed to initialize ImGui for SDL3");
        return false;
    }

    if (!ogl_renderer_init())
    {
        Error("Failed to initialize renderer");
        ImGui_ImplSDL3_Shutdown();
        return false;
    }

    return true;
}

bool display_recreate_gl_context(void)
{
    SDL_GLContext candidate = SDL_GL_CreateContext(application_sdl_window);

    if (!candidate || !SDL_GL_MakeCurrent(application_sdl_window, candidate) ||
        !SDL_GL_MakeCurrent(application_sdl_window, display_gl_context))
    {
        Error("Could not switch OpenGL contexts: %s", SDL_GetError());
        if (candidate)
            SDL_GL_DestroyContext(candidate);

        if (SDL_GL_GetCurrentContext() != display_gl_context &&
            !SDL_GL_MakeCurrent(application_sdl_window, display_gl_context))
        {
            ImGui_ImplSDL3_Shutdown();
            return false;
        }
    }
    else
    {
        ogl_renderer_destroy();
        ImGui_ImplSDL3_Shutdown();

        if (display_init_gl_context(candidate))
        {
            SDL_GL_DestroyContext(display_gl_context);
            display_gl_context = candidate;
        }
        else
        {
            SDL_GL_DestroyContext(candidate);
            if (!display_init_gl_context(display_gl_context))
                return false;
        }
    }

    last_vsync_state = -1;
    display_use_vsync_if_enabled();
    return true;
}

static bool display_is_vrr_enabled(void)
{
#if defined(_WIN32)
    return config_video.sync_mode == config_VideoSync_VRR;
#else
    return false;
#endif
}

static bool display_is_window_focused(void)
{
    return (SDL_GetWindowFlags(application_sdl_window) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

static bool display_is_timed_pacing(void)
{
    return display_is_vsync_pacing() && (last_vsync_state == 1) && !display_is_near_content_rate(monitor_refresh_rate);
}

// Refreshes are counted from the clock, so one missed by a late swap still adds its share of frames
static int display_get_timed_frames(void)
{
    Uint64 now = SDL_GetPerformanceCounter();
    double rate = display_get_pacing_frame_rate() / monitor_refresh_rate;
    int limit = (int)rate + 2;

    if (!timed_active)
    {
        timed_active = true;
        timed_start = now;
        timed_refreshes = 0;
        timed_due = 1.0;
    }

    double elapsed = (double)(now - timed_start) / (double)SDL_GetPerformanceFrequency();
    Uint64 refreshes = (Uint64)(elapsed * monitor_refresh_rate + 0.5);

    if (refreshes > timed_refreshes)
    {
        timed_due += (double)(refreshes - timed_refreshes) * rate;
        timed_refreshes = refreshes;
    }

    int frames = MIN((int)timed_due, limit);
    timed_due -= frames;

    if (timed_due > limit)
        timed_due = 0.0;

    return frames;
}

static double display_get_pacing_frame_rate(void)
{
    int interval = (int)((monitor_refresh_rate / content_frame_rate) + 0.5);

    if (interval > 0)
    {
        double divided_frame_rate = monitor_refresh_rate / interval;

        if (display_is_near_content_rate(divided_frame_rate))
        {
            return divided_frame_rate;
        }
    }

    return content_frame_rate;
}

static bool display_is_near_content_rate(double frame_rate)
{
    double skew = content_frame_rate * k_display_max_rate_skew;
    return (frame_rate > content_frame_rate - skew) && (frame_rate < content_frame_rate + skew);
}

static int display_get_swap_divider(void)
{
    if (swap_divider_unsupported || (config_video.sync_mode != config_VideoSync_Fixed))
        return 1;

    int interval = (int)((monitor_refresh_rate / content_frame_rate) + 0.5);

    if ((interval < 2) || (monitor_refresh_rate / interval < k_display_min_divided_rate))
        return 1;

    if (display_is_near_content_rate(monitor_refresh_rate / interval))
        return interval;

    return 1;
}

static void display_check_swap_divider(void)
{
    Uint64 now = SDL_GetPerformanceCounter();
    int sync_waits = sound_queue_get_sync_wait_count();

    if (swap_divider_frames == 0)
    {
        swap_divider_start = now;
        swap_divider_sync_waits = sync_waits;
    }

    if (++swap_divider_frames <= 120)
        return;

    int frames = swap_divider_frames - 1;
    double elapsed = (double)(now - swap_divider_start) / (double)SDL_GetPerformanceFrequency();
    double expected = (frames * last_vsync_state) / monitor_refresh_rate;
    swap_divider_frames = 0;

    if ((elapsed < expected * 0.75) || (elapsed > expected * 1.05) || ((sync_waits - swap_divider_sync_waits) > (frames / 2)))
        display_disable_swap_divider(last_vsync_state);
}

static void display_disable_swap_divider(int interval)
{
    Log("Swap interval %d is not supported, pacing with swap interval 1", interval);
    swap_divider_unsupported = true;
    display_set_swap_interval(true);
}

static double display_get_presented_frame_rate(void)
{
    if (last_vsync_state > 1)
        return monitor_refresh_rate / last_vsync_state;

    if (display_is_near_content_rate(monitor_refresh_rate))
        return monitor_refresh_rate;

    return display_get_pacing_frame_rate();
}

static bool display_can_catch_up(void)
{
    return display_is_vsync_pacing() && !display_is_timed_pacing() && !emu_is_empty() && !emu_is_paused() &&
        !emu_is_debug_idle() && emu_is_audio_open() && !rewind_is_active();
}

static void display_update_catch_up(Uint64 swap_start)
{
    Uint64 now = SDL_GetPerformanceCounter();
    Uint64 last_swap = catch_up_last_swap;
    int interval = display_can_catch_up() ? last_vsync_state : 0;
    bool measure = (last_swap != 0) && (interval > 0) && (interval == catch_up_interval);
    double frequency = (double)SDL_GetPerformanceFrequency();
    double work = (double)(swap_start - frame_time_start) / frequency;

    catch_up_last_swap = now;
    catch_up_interval = interval;
    catch_up_ready = false;
    catch_up_work += (work - catch_up_work) * 0.1;

    if (!measure)
    {
        catch_up_debt = 0.0;
        return;
    }

    double slot = interval / monitor_refresh_rate;
    double frame = 1.0 / content_frame_rate;
    double gap = (double)(now - last_swap) / frequency;
    double decay = gap / k_display_catch_up_decay;
    double debt = catch_up_debt + (gap - slot);

    if (decay > 1.0)
        decay = 1.0;

    debt -= debt * decay;

    if (debt < -2.0 * frame)
        debt = -2.0 * frame;
    else if (debt > 2.0 * frame)
        debt = 2.0 * frame;

    bool busy = (work > 0.5 * slot) || (catch_up_work > 0.35 * slot);

    catch_up_ready = (catch_up_debt >= 0.5 * frame) && (debt >= 0.5 * frame) && !busy;
    catch_up_debt = debt;
}

static bool display_update_content_frame_rate(void)
{
    double frame_rate = emu_get_frame_rate();

    if (frame_rate <= 0.0)
        frame_rate = 60.0;

    if (frame_rate >= content_frame_rate - 0.000001 && frame_rate <= content_frame_rate + 0.000001)
        return false;

    content_frame_rate = frame_rate;
    return true;
}

static void display_set_swap_interval(bool enabled)
{
    int requested = enabled ? display_get_swap_divider() : 0;

    if (!SDL_GL_SetSwapInterval(requested))
    {
        if (requested > 1)
        {
            display_disable_swap_divider(requested);
            return;
        }

        Log("SDL_GL_SetSwapInterval(%d) failed: %s", requested, SDL_GetError());
        last_vsync_state = -1;
        return;
    }

    int effective = 0;
    if (!SDL_GL_GetSwapInterval(&effective))
    {
        Log("SDL_GL_GetSwapInterval failed: %s", SDL_GetError());
        last_vsync_state = -1;
        return;
    }

    if ((requested > 1) && (effective != requested))
    {
        display_disable_swap_divider(requested);
        return;
    }

    if (effective != last_vsync_state)
    {
        Debug("Swap interval: %d", effective);
        swap_divider_frames = 0;
        timed_active = false;
    }

    last_vsync_state = effective;
}
