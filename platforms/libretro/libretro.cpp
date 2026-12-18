/*
 * Gearboy - Nintendo Game Boy Emulator
 * Copyright (C) 2012  Ignacio Sanchez
 * Copyright (C) 2017  Andrés Suárez
 * Copyright (C) 2017  Brad Parker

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

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include <string>
#include <vector>

#include <stdio.h>
#include "libretro.h"

#include "../../src/gearboy.h"
#include "libretro_core_options.h"
#include "libretro_link.h"
#include "libretro_barcode.h"
#include "libretro_ps2_keyboard.h"

#define GB_VIDEO_WIDTH 160
#define GB_VIDEO_HEIGHT 144

#define RETRO_DEVICE_GAMEBOY RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 0)

#ifdef _WIN32
static const char slash = '\\';
#else
static const char slash = '/';
#endif

static struct retro_log_callback logging;
retro_log_printf_t log_cb;
static char retro_system_directory[4096];
static char retro_game_path[4096];

static bool force_dmg = false;
static bool force_gba = false;
static bool sgb_enabled = true;
static bool sgb_all_games = false;
static bool sgb_border = true;
static bool allow_up_down = false;
static int8_t dpad_vertical_latch[4] = {0, 0, 0, 0};
static int8_t dpad_horizontal_latch[4] = {0, 0, 0, 0};
static bool bootrom_dmg = false;
static bool bootrom_gbc = false;
static bool color_correction = true;
static bool no_sprite_limit = false;
static bool libretro_supports_bitmasks = false;
static bool categories_supported = false;
static unsigned input_device[4] = {RETRO_DEVICE_GAMEBOY, RETRO_DEVICE_GAMEBOY, RETRO_DEVICE_GAMEBOY, RETRO_DEVICE_GAMEBOY};
static float libretro_tilt_x[2] = {0.0f, 0.0f};
static float libretro_tilt_y[2] = {0.0f, 0.0f};
static int mouse_sensitivity_x = 5;
static int mouse_sensitivity_y = 5;
static bool mouse_invert_x = false;
static bool mouse_invert_y = false;
static int sensor_sensitivity_x = 5;
static int sensor_sensitivity_y = 5;
static bool sensor_invert_x = false;
static bool sensor_invert_y = false;
static int analog_sensitivity_x = 5;
static int analog_sensitivity_y = 5;
static bool analog_invert_x = false;
static bool analog_invert_y = false;
static int tilt_source = 0;
static struct retro_sensor_interface sensor_interface = {NULL, NULL};
static bool sensor_accel_enabled[2] = {false, false};

static void fallback_log(enum retro_log_level level, const char *fmt, ...)
{
    (void)level;
    va_list va;
    va_start(va, fmt);
    vfprintf(stderr, fmt, va);
    va_end(va);
}

static bool IsJoypadDevice(unsigned device)
{
    return ((device == RETRO_DEVICE_JOYPAD) || (device == RETRO_DEVICE_GAMEBOY));
}

static LibretroInstance instances[2];
static unsigned instance_count = 0;
static LibretroLink* link_cable = NULL;
static bool link_enabled = false;
static bool link_vertical = false;
static bool link_switched = false;
static int link_screen = 0;
static int link_audio = 0;
static bool link_subsystem = false;
static bool game_loaded = false;
static bool barcode_enabled = false;
static bool ps2_keyboard_enabled = false;
static Cartridge::CartridgeTypes mapper = Cartridge::CartridgeNotSupported;
static const retro_vfs_interface* vfs_interface = NULL;
static std::vector<std::string> libretro_cheats;

static retro_environment_t environ_cb;

static void init_instances(unsigned count);
static void apply_variables(void);
static void reset_controller_device(void);
static void update_sensors(void);
static void apply_controller_device(unsigned port, unsigned device, bool log_device);
static bool load_rom(GearboyCore* target, const struct retro_game_info* info);
static bool load_game(const struct retro_game_info* first, const struct retro_game_info* second);
static void apply_cheats(void);
static void clear_cheats(void);

// red, green, blue
static GB_Color original_palette[4] = {{0x87, 0x96, 0x03},{0x4D, 0x6B, 0x03},{0x2B, 0x55, 0x03},{0x14, 0x44, 0x03}};
static GB_Color sharp_palette[4] = {{0xF5, 0xFA, 0xEF},{0x86, 0xC2, 0x70},{0x2F, 0x69, 0x57},{0x0B, 0x19, 0x20}};
static GB_Color bw_palette[4] = {{0xFF, 0xFF, 0xFF},{0xAA, 0xAA, 0xAA},{0x55, 0x55, 0x55},{0x00, 0x00, 0x00}};
static GB_Color autumn_palette[4] = {{0xFF, 0xF6, 0xD3},{0xF9, 0xA8, 0x75},{0xEB, 0x6B, 0x6F},{0x7C, 0x3F, 0x58}};
static GB_Color soft_palette[4] = {{0xE0, 0xE0, 0xAA},{0xB0, 0xB8, 0x7C},{0x72, 0x82, 0x5B},{0x39, 0x34, 0x17}};
static GB_Color slime_palette[4] = {{0xD4, 0xEB, 0xA5},{0x62, 0xB8, 0x7C},{0x27, 0x76, 0x5D},{0x1D, 0x39, 0x39}};
static GB_Color frost_palette[4] = {{0xF5, 0xDD, 0xCD},{0x56, 0xC2, 0xC0},{0x6E, 0x76, 0x9C},{0x10, 0x14, 0x1B}};
static GB_Color jade_palette[4] = {{0xF1, 0xED, 0xE7},{0xC4, 0xB1, 0x6A},{0x47, 0x72, 0x7F},{0x3F, 0x23, 0x21}};
static GB_Color sunset_palette[4] = {{0xF1, 0xE7, 0xDA},{0xCC, 0xA3, 0x73},{0xA7, 0x50, 0x65},{0x00, 0x29, 0x3F}};

static GB_Color* current_palette = original_palette;

void retro_init(void)
{
    const char *dir = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &dir) && dir) {
        snprintf(retro_system_directory, sizeof(retro_system_directory), "%s", dir);
    }
    else {
        snprintf(retro_system_directory, sizeof(retro_system_directory), "%s", ".");
    }

    struct retro_vfs_interface_info vfs_interface_info = {};
    vfs_interface_info.required_interface_version = 1;
    vfs_interface_info.iface = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VFS_INTERFACE, &vfs_interface_info) &&
        vfs_interface_info.iface && vfs_interface_info.iface->open &&
        vfs_interface_info.iface->close && vfs_interface_info.iface->size &&
        vfs_interface_info.iface->read)
        vfs_interface = vfs_interface_info.iface;
    else
        vfs_interface = NULL;

    libretro_supports_bitmasks = environ_cb(RETRO_ENVIRONMENT_GET_INPUT_BITMASKS, NULL);
}

static void init_instances(unsigned count)
{
    unsigned max_count = (unsigned)(sizeof(instances) / sizeof(instances[0]));

    if (count > max_count)
        count = max_count;

    instance_count = count;

    for (unsigned i = 0; i < count; i++)
    {
        memset(&instances[i], 0, sizeof(instances[i]));
        instances[i].core = new GearboyCore();
#ifdef PS2
        instances[i].core->Init(GB_PIXEL_BGR555);
#else
        instances[i].core->Init(GB_PIXEL_RGB565);
#endif
    }
}

void retro_deinit(void)
{
    retro_unload_game();
    vfs_interface = NULL;

    libretro_supports_bitmasks = false;

    memset(libretro_tilt_x, 0, sizeof(libretro_tilt_x));
    memset(libretro_tilt_y, 0, sizeof(libretro_tilt_y));

    reset_controller_device();
}

unsigned retro_api_version(void)
{
    return RETRO_API_VERSION;
}

void retro_set_controller_port_device(unsigned port, unsigned device)
{
    if (port > 3)
    {
        if (log_cb)
            log_cb(RETRO_LOG_DEBUG, "retro_set_controller_port_device invalid port number: %u\n", port);
        return;
    }

    input_device[port] = device;

    apply_controller_device(port, device, true);
}

static void reset_controller_device(void)
{
    input_device[0] = input_device[1] = input_device[2] = input_device[3] = RETRO_DEVICE_GAMEBOY;
}

static void apply_controller_device(unsigned port, unsigned device, bool log_device)
{
    if (!log_device || !log_cb)
        return;

    switch (device)
    {
        case RETRO_DEVICE_NONE:
            log_cb(RETRO_LOG_INFO, "Controller %u: Unplugged\n", port);
            break;
        case RETRO_DEVICE_GAMEBOY:
        case RETRO_DEVICE_JOYPAD:
            log_cb(RETRO_LOG_INFO, "Controller %u: Nintendo Game Boy\n", port);
            break;
        default:
            log_cb(RETRO_LOG_DEBUG, "Setting descriptors for unsupported device.\n");
            break;
    }
}

void retro_get_system_info(struct retro_system_info *info)
{
    memset(info, 0, sizeof(*info));
    info->library_name     = GEARBOY_TITLE;
    info->library_version  = GEARBOY_VERSION;
    info->need_fullpath    = false;
    info->valid_extensions = "gb|dmg|gbc|cgb|sgb";
}

static retro_video_refresh_t video_cb;
static retro_audio_sample_batch_t audio_batch_cb;
static retro_input_poll_t input_poll_cb;
static retro_input_state_t input_state_cb;

void retro_get_system_av_info(struct retro_system_av_info *info)
{
    GB_RuntimeInfo rt_info;

    rt_info.screen_width = GB_VIDEO_WIDTH;
    rt_info.screen_height = GB_VIDEO_HEIGHT;
    rt_info.fps = (double)GEARBOY_MASTER_CLOCK_RATE / GAMEBOY_CLOCKS_PER_FRAME;

    if (game_loaded)
        instances[0].core->GetRuntimeInfo(rt_info);

    unsigned width = rt_info.screen_width;
    unsigned height = rt_info.screen_height;

    if (link_cable)
        link_cable->Geometry(link_vertical, link_screen, &width, &height);

    float aspect = (float)width / height;

    info->geometry.base_width   = width;
    info->geometry.base_height  = height;
    info->geometry.max_width    = 320;
    info->geometry.max_height   = 288;
    info->geometry.aspect_ratio = aspect;
    info->timing.fps            = rt_info.fps;
    info->timing.sample_rate    = 44100.0f;
}

void retro_set_environment(retro_environment_t cb)
{
    environ_cb = cb;

    if (cb(RETRO_ENVIRONMENT_GET_LOG_INTERFACE, &logging))
        log_cb = logging.log;
    else
        log_cb = fallback_log;

    static const struct retro_controller_description controllers[] = {
        { "Joypad Auto", RETRO_DEVICE_JOYPAD },
        { "Joypad Port Empty", RETRO_DEVICE_NONE },
        { "Nintendo Game Boy", RETRO_DEVICE_GAMEBOY },
    };

    static const struct retro_controller_info ports[] = {
        { controllers, 3 },
        { controllers, 3 },
        { controllers, 3 },
        { controllers, 3 },
        { NULL, 0 },
    };

    cb(RETRO_ENVIRONMENT_SET_CONTROLLER_INFO, (void*)ports);

    static const struct retro_subsystem_memory_info memory1[] = {
        { "srm", GEARBOY_LINK_RAM_1 }, { "rtc", GEARBOY_LINK_RTC_1 }
    };
    static const struct retro_subsystem_memory_info memory2[] = {
        { "srm2", GEARBOY_LINK_RAM_2 }, { "rtc2", GEARBOY_LINK_RTC_2 }
    };
    static const struct retro_subsystem_rom_info roms[] = {
        { "Screen 1", "gb|dmg|gbc|cgb|sgb", false, false, true, memory1, 2 },
        { "Screen 2", "gb|dmg|gbc|cgb|sgb", false, false, true, memory2, 2 }
    };
    static const struct retro_subsystem_info subsystems[] = {
        { "2 Player Game Boy Link", "gb_link_2p", roms, 2, GEARBOY_LINK_SUBSYSTEM },
        { NULL, NULL, NULL, 0, 0 }
    };

    cb(RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO, (void*)subsystems);

    libretro_barcode_init(environ_cb, option_defs_us);
    libretro_ps2_keyboard_init(environ_cb);
    libretro_set_core_options(environ_cb, &categories_supported);
}

void retro_set_audio_sample(retro_audio_sample_t cb)
{
    (void)cb;
}

void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb)
{
    audio_batch_cb = cb;
}

void retro_set_input_poll(retro_input_poll_t cb)
{
    input_poll_cb = cb;
}

void retro_set_input_state(retro_input_state_t cb)
{
    input_state_cb = cb;
}

void retro_set_video_refresh(retro_video_refresh_t cb)
{
    video_cb = cb;
}

static bool load_bootrom_file(GearboyCore* target, const char* path, bool gbc)
{
    if (!vfs_interface)
    {
        if (gbc)
            target->GetMemory()->LoadBootromGBC(path);
        else
            target->GetMemory()->LoadBootromDMG(path);

        return target->GetMemory()->IsBootromLoaded(gbc);
    }

    target->GetMemory()->UnloadBootrom(gbc);

    retro_vfs_file_handle* file = vfs_interface->open(path, RETRO_VFS_FILE_ACCESS_READ,
        RETRO_VFS_FILE_ACCESS_HINT_NONE);
    if (!file)
    {
        log_cb(RETRO_LOG_ERROR, "There was a problem opening the file %s\n", path);
        return false;
    }

    s64 size = (s64)vfs_interface->size(file);
    s64 expected_size = gbc ? 0x900 : 0x100;
    if (size != expected_size)
    {
        log_cb(RETRO_LOG_ERROR, "Incorrect bootrom size %lld: %s\n", (long long)size, path);
        vfs_interface->close(file);
        return false;
    }

    u8 bootrom[0x900];
    s64 total = 0;

    while (total < size)
    {
        s64 read = (s64)vfs_interface->read(file, bootrom + total, size - total);
        if (read <= 0)
            break;

        total += read;
    }

    vfs_interface->close(file);

    if ((total != size) || !target->GetMemory()->LoadBootromFromBuffer(bootrom, (int)size, gbc))
    {
        log_cb(RETRO_LOG_ERROR, "There was a problem reading the bootrom file %s\n", path);
        return false;
    }

    log_cb(RETRO_LOG_INFO, "Bootrom %s loaded (%lld bytes)\n", path, (long long)size);
    return true;
}

static bool load_sgb_bios_file(GearboyCore* target, const char* path)
{
    if (!vfs_interface)
        return target->GetSGB()->LoadBIOS(path);

    retro_vfs_file_handle* file = vfs_interface->open(path, RETRO_VFS_FILE_ACCESS_READ,
        RETRO_VFS_FILE_ACCESS_HINT_NONE);
    if (!file)
        return false;

    s64 size = (s64)vfs_interface->size(file);
    if ((size <= 0) || (size > 0x80000))
    {
        vfs_interface->close(file);
        return false;
    }

    u8* buffer = new u8[(int)size];
    s64 total = 0;

    while (total < size)
    {
        s64 read = (s64)vfs_interface->read(file, buffer + total, size - total);
        if (read <= 0)
            break;

        total += read;
    }

    vfs_interface->close(file);

    bool loaded = (total == size) && target->GetSGB()->LoadBIOSFromBuffer(buffer, (int)size);
    SafeDeleteArray(buffer);
    return loaded;
}

static void load_sgb_bios(GearboyCore* target)
{
    static const char* const files[] = { "SGB1.sfc", "SGB2.sfc" };

    target->GetSGB()->UnloadBIOS();

    if ((instance_count != 1) || !sgb_enabled)
        return;

    for (int i = 0; i < 2; i++)
    {
        char path[4112];
        snprintf(path, 4112, "%s%c%s", retro_system_directory, slash, files[i]);

        if (load_sgb_bios_file(target, path))
        {
            log_cb(RETRO_LOG_INFO, "SGB BIOS %s loaded\n", path);
            return;
        }
    }
}

static void load_bootroms(GearboyCore* target)
{
    char bootrom_dmg_path[4112];
    char bootrom_gbc_path[4112];

    snprintf(bootrom_dmg_path, 4112, "%s%cdmg_boot.bin", retro_system_directory, slash);
    snprintf(bootrom_gbc_path, 4112, "%s%ccgb_boot.bin", retro_system_directory, slash);

    load_bootrom_file(target, bootrom_dmg_path, false);
    load_bootrom_file(target, bootrom_gbc_path, true);

    target->GetMemory()->EnableBootromDMG(bootrom_dmg);
    target->GetMemory()->EnableBootromGBC(bootrom_gbc);

    load_sgb_bios(target);
}

static void update_input(GearboyCore* target, unsigned port, int player)
{
    int16_t ib = 0;
    if (IsJoypadDevice(input_device[port]))
    {
        if (libretro_supports_bitmasks)
            ib = input_state_cb(port, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_MASK);
        else
        {
            unsigned int i;
            for (i = 0; i <= RETRO_DEVICE_ID_JOYPAD_R3; i++)
                ib |= input_state_cb(port, RETRO_DEVICE_JOYPAD, 0, i) ? (1 << i) : 0;
        }
    }

    if (port == 0 && barcode_enabled)
        libretro_barcode_update_input((u16)ib);
    else if (port == 0 && ps2_keyboard_enabled)
        libretro_ps2_keyboard_update_input();

    bool raw_up = (ib & (1 << RETRO_DEVICE_ID_JOYPAD_UP)) != 0;
    bool raw_down = (ib & (1 << RETRO_DEVICE_ID_JOYPAD_DOWN)) != 0;
    bool raw_left = (ib & (1 << RETRO_DEVICE_ID_JOYPAD_LEFT)) != 0;
    bool raw_right = (ib & (1 << RETRO_DEVICE_ID_JOYPAD_RIGHT)) != 0;

    bool up = raw_up;
    bool down = raw_down;
    bool left = raw_left;
    bool right = raw_right;

    if (!allow_up_down)
    {
        if (raw_up && raw_down)
        {
            if (dpad_vertical_latch[port] > 0)
            {
                up = true;
                down = false;
            }
            else if (dpad_vertical_latch[port] < 0)
            {
                up = false;
                down = true;
            }
            else
            {
                up = true;
                down = false;
                dpad_vertical_latch[port] = 1;
            }
        }
        else if (raw_up)
        {
            up = true;
            down = false;
            dpad_vertical_latch[port] = 1;
        }
        else if (raw_down)
        {
            up = false;
            down = true;
            dpad_vertical_latch[port] = -1;
        }
        else
        {
            up = false;
            down = false;
            dpad_vertical_latch[port] = 0;
        }

        if (raw_left && raw_right)
        {
            if (dpad_horizontal_latch[port] > 0)
            {
                left = true;
                right = false;
            }
            else if (dpad_horizontal_latch[port] < 0)
            {
                left = false;
                right = true;
            }
            else
            {
                left = true;
                right = false;
                dpad_horizontal_latch[port] = 1;
            }
        }
        else if (raw_left)
        {
            left = true;
            right = false;
            dpad_horizontal_latch[port] = 1;
        }
        else if (raw_right)
        {
            left = false;
            right = true;
            dpad_horizontal_latch[port] = -1;
        }
        else
        {
            left = false;
            right = false;
            dpad_horizontal_latch[port] = 0;
        }
    }

    if (up)
        target->KeyPressed(Up_Key, player);
    else
        target->KeyReleased(Up_Key, player);

    if (down)
        target->KeyPressed(Down_Key, player);
    else
        target->KeyReleased(Down_Key, player);

    if (left)
        target->KeyPressed(Left_Key, player);
    else
        target->KeyReleased(Left_Key, player);

    if (right)
        target->KeyPressed(Right_Key, player);
    else
        target->KeyReleased(Right_Key, player);

    if (ib & (1 << RETRO_DEVICE_ID_JOYPAD_B))
        target->KeyPressed(B_Key, player);
    else
        target->KeyReleased(B_Key, player);
    if (ib & (1 << RETRO_DEVICE_ID_JOYPAD_A))
        target->KeyPressed(A_Key, player);
    else
        target->KeyReleased(A_Key, player);
    if (ib & (1 << RETRO_DEVICE_ID_JOYPAD_START))
        target->KeyPressed(Start_Key, player);
    else
        target->KeyReleased(Start_Key, player);
    if (ib & (1 << RETRO_DEVICE_ID_JOYPAD_SELECT))
        target->KeyPressed(Select_Key, player);
    else
        target->KeyReleased(Select_Key, player);

    if (player != 0)
        return;

    // MBC7 tilt input
    if (tilt_source == 1)
    {
        // Sensor-based tilt
        if (sensor_interface.get_sensor_input)
        {
            float ax = sensor_interface.get_sensor_input(port, RETRO_SENSOR_ACCELEROMETER_X);
            float az = sensor_interface.get_sensor_input(port, RETRO_SENSOR_ACCELEROMETER_Z);
            int sx = MAX(sensor_sensitivity_x, 1);
            int sy = MAX(sensor_sensitivity_y, 1);
            libretro_tilt_x[port] = ax * (float)sx / 5.0f;
            libretro_tilt_y[port] = az * (float)sy / 5.0f;
            if (sensor_invert_x)
                libretro_tilt_x[port] = -libretro_tilt_x[port];
            if (sensor_invert_y)
                libretro_tilt_y[port] = -libretro_tilt_y[port];
            libretro_tilt_x[port] = CLAMP(libretro_tilt_x[port], -4.0f, 4.0f);
            libretro_tilt_y[port] = CLAMP(libretro_tilt_y[port], -4.0f, 4.0f);
        }
    }
    else if (tilt_source == 2)
    {
        // Analog stick tilt
        int16_t ax = input_state_cb(port, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X);
        int16_t ay = input_state_cb(port, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_Y);
        int sx = MAX(analog_sensitivity_x, 1);
        int sy = MAX(analog_sensitivity_y, 1);
        libretro_tilt_x[port] = -((float)ax / 32768.0f) * (float)sx / 10.0f;
        libretro_tilt_y[port] = -((float)ay / 32768.0f) * (float)sy / 10.0f;
        if (analog_invert_x)
            libretro_tilt_x[port] = -libretro_tilt_x[port];
        if (analog_invert_y)
            libretro_tilt_y[port] = -libretro_tilt_y[port];
        libretro_tilt_x[port] = CLAMP(libretro_tilt_x[port], -4.0f, 4.0f);
        libretro_tilt_y[port] = CLAMP(libretro_tilt_y[port], -4.0f, 4.0f);
    }
    else
    {
        // Mouse-based tilt (default)
        int mouse_x = input_state_cb(port, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_X);
        int mouse_y = input_state_cb(port, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_Y);
        if (mouse_x != 0 || mouse_y != 0)
        {
            int sx = MAX(mouse_sensitivity_x, 1);
            int sy = MAX(mouse_sensitivity_y, 1);
            float dx = -(float)mouse_x * ((float)sx / 200.0f);
            float dy = -(float)mouse_y * ((float)sy / 200.0f);
            if (mouse_invert_x) dx = -dx;
            if (mouse_invert_y) dy = -dy;
            libretro_tilt_x[port] += dx;
            libretro_tilt_y[port] += dy;
            libretro_tilt_x[port] = CLAMP(libretro_tilt_x[port], -4.0f, 4.0f);
            libretro_tilt_y[port] = CLAMP(libretro_tilt_y[port], -4.0f, 4.0f);
        }
    }

    if (tilt_source == 0)
    {
        libretro_tilt_x[port] *= 0.70f;
        libretro_tilt_y[port] *= 0.70f;
        if (libretro_tilt_x[port] > -0.01f && libretro_tilt_x[port] < 0.01f)
            libretro_tilt_x[port] = 0.0f;
        if (libretro_tilt_y[port] > -0.01f && libretro_tilt_y[port] < 0.01f)
            libretro_tilt_y[port] = 0.0f;
    }

    target->SetAccelerometer((double)libretro_tilt_x[port], (double)libretro_tilt_y[port]);
}

static void update_sensors(void)
{
    if (!sensor_interface.set_sensor_state)
        return;

    for (unsigned port = 0; port < 2; port++)
    {
        bool enabled = game_loaded && tilt_source == 1 && port < instance_count;
        if (enabled != sensor_accel_enabled[port])
        {
            bool success = sensor_interface.set_sensor_state(port, enabled ?
                RETRO_SENSOR_ACCELEROMETER_ENABLE : RETRO_SENSOR_ACCELEROMETER_DISABLE, enabled ? 60 : 0);
            sensor_accel_enabled[port] = enabled && success;
        }
    }
}

static void check_serial_device_variables(void)
{
    bool barcode_was_forced = game_loaded && libretro_barcode_get_mode() == GB_BarcodeBoyMode_Enabled;

    libretro_barcode_check_variables();
    libretro_ps2_keyboard_check_variables();

    if (libretro_barcode_get_mode() != GB_BarcodeBoyMode_Enabled ||
        libretro_ps2_keyboard_get_mode() != GB_PS2KeyboardMode_Enabled)
        return;

    const char* key = barcode_was_forced ? "gearboy_barcode_boy" : "gearboy_ps2_keyboard";
    struct retro_variable mode = { key, "Auto" };
    if (!environ_cb(RETRO_ENVIRONMENT_SET_VARIABLE, &mode))
        return;

    if (barcode_was_forced)
        libretro_barcode_check_variables();
    else
        libretro_ps2_keyboard_check_variables();
}

static void check_variables(void)
{
    check_serial_device_variables();

    struct retro_variable var = {0};

    var.key = "gearboy_link_enable";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        if (strcmp(var.value, "Enabled") == 0)
            link_enabled = true;
        else
            link_enabled = false;
    }

    var.key = "gearboy_link_placement";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        if (strcmp(var.value, "Vertical") == 0)
            link_vertical = true;
        else
            link_vertical = false;
    }

    var.key = "gearboy_link_switch";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        if (strcmp(var.value, "Enabled") == 0)
            link_switched = true;
        else
            link_switched = false;
    }

    var.key = "gearboy_link_screen";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        if (strcmp(var.value, "Screen 1") == 0)
            link_screen = 1;
        else if (strcmp(var.value, "Screen 2") == 0)
            link_screen = 2;
        else
            link_screen = 0;
    }

    var.key = "gearboy_link_audio";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        if (strcmp(var.value, "Screen 2") == 0)
            link_audio = 1;
        else if (strcmp(var.value, "Mix") == 0)
            link_audio = 2;
        else
            link_audio = 0;
    }

    var.key = "gearboy_model";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        if (strcmp(var.value, "Game Boy DMG") == 0)
        {
            force_dmg = true;
            force_gba = false;
        }
        else if (strcmp(var.value, "Game Boy Advance") == 0)
        {
            force_gba = true;
            force_dmg = false;
        }
        else
        {
            force_dmg = false;
            force_gba = false;
        }
    }

    var.key = "gearboy_mapper";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        if (strcmp(var.value, "Auto") == 0)
            mapper = Cartridge::CartridgeNotSupported;
        else if (strcmp(var.value, "ROM Only") == 0)
            mapper = Cartridge::CartridgeNoMBC;
        else if (strcmp(var.value, "MBC 1") == 0)
            mapper = Cartridge::CartridgeMBC1;
        else if (strcmp(var.value, "MBC 2") == 0)
            mapper = Cartridge::CartridgeMBC2;
        else if (strcmp(var.value, "MBC 3") == 0)
            mapper = Cartridge::CartridgeMBC3;
        else if (strcmp(var.value, "MBC 5") == 0)
            mapper = Cartridge::CartridgeMBC5;
        else if (strcmp(var.value, "MBC 6") == 0)
            mapper = Cartridge::CartridgeMBC6;
        else if (strcmp(var.value, "MBC 1 Multicart") == 0)
            mapper = Cartridge::CartridgeMBC1Multi;
        else if (strcmp(var.value, "HuC 1") == 0)
            mapper = Cartridge::CartridgeHuC1;
        else if (strcmp(var.value, "HuC 3") == 0)
            mapper = Cartridge::CartridgeHuC3;
        else if (strcmp(var.value, "MMM01") == 0)
            mapper = Cartridge::CartridgeMMM01;
        else if (strcmp(var.value, "Camera") == 0)
            mapper = Cartridge::CartridgeCamera;
        else if (strcmp(var.value, "MBC 7") == 0)
            mapper = Cartridge::CartridgeMBC7;
        else if (strcmp(var.value, "TAMA5") == 0)
            mapper = Cartridge::CartridgeTAMA5;
        else if (strcmp(var.value, "Wisdom Tree") == 0)
            mapper = Cartridge::CartridgeWisdomTree;
        else if (strcmp(var.value, "M161") == 0)
            mapper = Cartridge::CartridgeM161;
        else if (strcmp(var.value, "Sachen MMC1") == 0)
            mapper = Cartridge::CartridgeSachenMMC1;
        else if (strcmp(var.value, "Sachen MMC2") == 0)
            mapper = Cartridge::CartridgeSachenMMC2;
        else if (strcmp(var.value, "PKJD") == 0)
            mapper = Cartridge::CartridgePKJD;
        else if (strcmp(var.value, "Bung/EMS") == 0)
            mapper = Cartridge::CartridgeBungEMS;
        else if (strcmp(var.value, "Poke 2-in-1") == 0)
            mapper = Cartridge::CartridgePoke2in1;
        else if (strcmp(var.value, "Rocket Games") == 0)
            mapper = Cartridge::CartridgeRocket;
        else if (strcmp(var.value, "BHGOS") == 0)
            mapper = Cartridge::CartridgeBHGOS;
        else if (strcmp(var.value, "Li Cheng") == 0)
            mapper = Cartridge::CartridgeLiCheng;
        else if (strcmp(var.value, "NT newer") == 0)
            mapper = Cartridge::CartridgeNTNew;
        else if (strcmp(var.value, "GGB81") == 0)
            mapper = Cartridge::CartridgeGGB81;
        else if (strcmp(var.value, "Hitek") == 0)
            mapper = Cartridge::CartridgeHitek;
        else if (strcmp(var.value, "VF001") == 0)
            mapper = Cartridge::CartridgeVF001;
        else if (strcmp(var.value, "VF001 (SL)") == 0)
            mapper = Cartridge::CartridgeVF001A;
        else if (strcmp(var.value, "Sintax") == 0)
            mapper = Cartridge::CartridgeSintax;
        else if (strcmp(var.value, "NT old 1") == 0)
            mapper = Cartridge::CartridgeNTOld1;
        else if (strcmp(var.value, "NT old 2") == 0)
            mapper = Cartridge::CartridgeNTOld2;
        else
            mapper = Cartridge::CartridgeNotSupported;
    }

    var.key = "gearboy_sgb";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        sgb_enabled = (strcmp(var.value, "Enabled") == 0);
    }

    var.key = "gearboy_sgb_all_games";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        sgb_all_games = (strcmp(var.value, "Enabled") == 0);
    }

    var.key = "gearboy_sgb_border";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        sgb_border = (strcmp(var.value, "Enabled") == 0);
    }

    var.key = "gearboy_mouse_sensitivity_x";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        mouse_sensitivity_x = atoi(var.value);
    }

    var.key = "gearboy_mouse_sensitivity_y";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        mouse_sensitivity_y = atoi(var.value);
    }

    var.key = "gearboy_mouse_invert_x";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        mouse_invert_x = (strcmp(var.value, "Enabled") == 0);
    }

    var.key = "gearboy_mouse_invert_y";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        mouse_invert_y = (strcmp(var.value, "Enabled") == 0);
    }

    var.key = "gearboy_sensor_sensitivity_x";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        sensor_sensitivity_x = atoi(var.value);
    }

    var.key = "gearboy_sensor_sensitivity_y";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        sensor_sensitivity_y = atoi(var.value);
    }

    var.key = "gearboy_sensor_invert_x";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        sensor_invert_x = (strcmp(var.value, "Enabled") == 0);
    }

    var.key = "gearboy_sensor_invert_y";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        sensor_invert_y = (strcmp(var.value, "Enabled") == 0);
    }

    var.key = "gearboy_tilt_source";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        int new_source = 0;
        if (strcmp(var.value, "Sensor") == 0)
            new_source = 1;
        else if (strcmp(var.value, "Analog Stick") == 0)
            new_source = 2;

        tilt_source = new_source;

        update_sensors();
    }

    var.key = "gearboy_analog_sensitivity_x";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        analog_sensitivity_x = atoi(var.value);
    }

    var.key = "gearboy_analog_sensitivity_y";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        analog_sensitivity_y = atoi(var.value);
    }

    var.key = "gearboy_analog_invert_x";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        analog_invert_x = (strcmp(var.value, "Enabled") == 0);
    }

    var.key = "gearboy_analog_invert_y";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        analog_invert_y = (strcmp(var.value, "Enabled") == 0);
    }

    var.key = "gearboy_palette";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        if (strcmp(var.value, "Original") == 0)
            current_palette = original_palette;
        else if (strcmp(var.value, "Sharp") == 0)
            current_palette = sharp_palette;
        else if (strcmp(var.value, "B/W") == 0)
            current_palette = bw_palette;
        else if (strcmp(var.value, "Autumn") == 0)
            current_palette = autumn_palette;
        else if (strcmp(var.value, "Soft") == 0)
            current_palette = soft_palette;
        else if (strcmp(var.value, "Slime") == 0)
            current_palette = slime_palette;
        else if (strcmp(var.value, "Frost") == 0)
            current_palette = frost_palette;
        else if (strcmp(var.value, "Jade") == 0)
            current_palette = jade_palette;
        else if (strcmp(var.value, "Sunset") == 0)
            current_palette = sunset_palette;
        else
            current_palette = original_palette;
    }

    var.key = "gearboy_bootrom_dmg";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        if (strcmp(var.value, "Enabled") == 0)
            bootrom_dmg = true;
        else
            bootrom_dmg = false;
    }

    var.key = "gearboy_bootrom_gbc";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        if (strcmp(var.value, "Enabled") == 0)
            bootrom_gbc = true;
        else
            bootrom_gbc = false;
    }

    var.key = "gearboy_color_correction";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        if (strcmp(var.value, "Enabled") == 0)
            color_correction = true;
        else
            color_correction = false;
    }

    var.key = "gearboy_no_sprite_limit";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        if (strcmp(var.value, "Enabled") == 0)
            no_sprite_limit = true;
        else
            no_sprite_limit = false;
    }

    var.key = "gearboy_up_down_allowed";
    var.value = NULL;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
    {
        if (strcmp(var.value, "Enabled") == 0)
            allow_up_down = true;
        else
            allow_up_down = false;
    }
}

static void apply_variables(void)
{
    for (unsigned i = 0; i < instance_count; i++)
    {
        GearboyCore* core = instances[i].core;

        core->SetDMGPalette(current_palette[0], current_palette[1], current_palette[2], current_palette[3]);
        core->EnableColorCorrection(color_correction);
        core->GetVideo()->SetNoSpriteLimit(no_sprite_limit);
        core->SetSGBBorder(sgb_border);
    }
}

void retro_run(void)
{
    if (!game_loaded)
        return;

    bool updated = false;

    if (environ_cb(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &updated) && updated)
    {
        check_variables();
        apply_variables();

        if (link_cable)
        {
            struct retro_system_av_info av_info;
            retro_get_system_av_info(&av_info);
            environ_cb(RETRO_ENVIRONMENT_SET_GEOMETRY, &av_info.geometry);
        }
    }

    input_poll_cb();

    for (unsigned i = 0; i < instance_count; i++)
    {
        instances[i].sample_count = 0;
        update_input(instances[i].core, i, 0);
    }

    if (!link_cable)
    {
        for (unsigned p = 1; p < 4; p++)
            update_input(instances[0].core, p, (int)p);
    }

    if (link_cable)
        link_cable->RunFrame();
    else
        instances[0].core->RunToVBlank(instances[0].frame_buffer, instances[0].audio_buffer, &instances[0].sample_count, false, NULL);

    GB_RuntimeInfo rt_info;
    instances[0].core->GetRuntimeInfo(rt_info);

    unsigned width = rt_info.screen_width;
    unsigned height = rt_info.screen_height;
    const u16* video = instances[0].frame_buffer;
    const s16* audio = instances[0].audio_buffer;
    int samples = instances[0].sample_count;

    if (link_cable)
    {
        link_cable->Geometry(link_vertical, link_screen, &width, &height);
        video = link_cable->Video(link_vertical, link_switched, link_screen);
        audio = link_cable->Audio(link_audio, &samples);
    }

    video_cb(video, width, height, width * sizeof(u16));

    if (samples > 0)
        audio_batch_cb(audio, samples / 2);
}

static void set_memory_maps(void)
{
    GearboyCore* core = instances[0].core;

    struct retro_memory_descriptor descs[12];

    memset(descs, 0, sizeof(descs));

    MemoryRule* current_rule = core->GetMemory()->GetCurrentRule();
    bool mbc6 = current_rule->GetMapperType() == Cartridge::CartridgeMBC6;
    size_t cart_ram_size = current_rule->GetRamSize();
    size_t cart_ram_bank_size = (cart_ram_size < 0x2000) ? cart_ram_size : 0x2000;

    // IE
    descs[0].ptr   = core->GetMemory()->GetMemoryMap() + 0xFFFF;
    descs[0].start = 0xFFFF;
    descs[0].len   = 1;
    // HRAM
    descs[1].ptr   = core->GetMemory()->GetMemoryMap() + 0xFF80;
    descs[1].start = 0xFF80;
    descs[1].len   = 0x007F;
    // RAM bank 0
    descs[2].ptr   = core->IsCGB() ? core->GetMemory()->GetCGBRAM() : (core->GetMemory()->GetMemoryMap() + 0xC000);
    descs[2].start = 0xC000;
    descs[2].len   = 0x1000;
    // RAM bank 1
    descs[3].ptr   = core->IsCGB() ? (core->GetMemory()->GetCGBRAM() + (0x1000)) : (core->GetMemory()->GetMemoryMap() + 0xD000);
    descs[3].start = 0xD000;
    descs[3].len   = 0x1000;
    // CART RAM
    descs[4].ptr   = (cart_ram_bank_size > 0) ? current_rule->GetCurrentRamBank() : NULL;
    descs[4].start = 0xA000;
    descs[4].len   = cart_ram_bank_size;
    descs[4].flags = mbc6 ? RETRO_MEMDESC_CONST : 0;
    // VRAM
    descs[5].ptr   = core->GetMemory()->GetMemoryMap() + 0x8000; // todo: fix GBC
    descs[5].start = 0x8000;
    descs[5].len   = 0x2000;
    // ROM bank 0
    descs[6].ptr   = current_rule->GetRomBank0();
    descs[6].start = 0x0000;
    descs[6].len   = 0x4000;
    // ROM bank x
    descs[7].ptr   = current_rule->GetCurrentRomBank1();
    descs[7].start = 0x4000;
    descs[7].len   = 0x4000;
    descs[7].flags = mbc6 ? RETRO_MEMDESC_CONST : 0;
    // OAM
    descs[8].ptr   = core->GetMemory()->GetMemoryMap() + 0xFE00;
    descs[8].start = 0xFE00;
    descs[8].len   = 0x00A0;
    descs[8].select= 0xFFFFFF00;
    // CART RAM banks 1-15
    descs[9].ptr   = (cart_ram_size > 0x2000) ? (current_rule->GetRamBanks() + 0x2000) : NULL;
    descs[9].start = 0x16000;
    descs[9].len   = (cart_ram_size > 0x2000) ? (cart_ram_size - 0x2000) : 0;
    // CGB RAM banks 2-7
    descs[10].ptr   = core->IsCGB() ? (core->GetMemory()->GetCGBRAM() + 0x2000) : (core->GetMemory()->GetMemoryMap() + 0xD000);
    descs[10].start = 0x10000;
    descs[10].len   = core->IsCGB() ? 0x6000 : 0;
    descs[10].select= 0xFFFF0000;
    // IO PORTS
    descs[11].ptr   = core->GetMemory()->GetMemoryMap() + 0xFF00;
    descs[11].start = 0xFF00;
    descs[11].len   = 0x0080;
    descs[11].select= 0xFFFFFF00;

    struct retro_memory_map mmaps;
    mmaps.descriptors = descs;
    mmaps.num_descriptors = sizeof(descs) / sizeof(descs[0]);
    environ_cb(RETRO_ENVIRONMENT_SET_MEMORY_MAPS, &mmaps);
}

void retro_reset(void)
{
    if (!game_loaded)
        return;

    libretro_ps2_keyboard_reset();
    check_variables();
    apply_variables();

    for (unsigned i = 0; i < instance_count; i++)
    {
        GearboyCore* core = instances[i].core;

        load_bootroms(core);
        core->SetSGBEnabled(instance_count == 1 && sgb_enabled);
        core->SetSGBAllGames(sgb_all_games);
        core->ResetROMPreservingRAM(force_dmg, mapper, force_gba);
        memset(instances[i].frame_buffer, 0, sizeof(instances[i].frame_buffer));
        instances[i].sample_count = 0;
    }

    if (link_cable)
        link_cable->Reset();

    set_memory_maps();

    memset(dpad_vertical_latch, 0, sizeof(dpad_vertical_latch));
    memset(dpad_horizontal_latch, 0, sizeof(dpad_horizontal_latch));
}

bool retro_load_game(const struct retro_game_info* info)
{
    return load_game(info, NULL);
}

static bool load_game(const struct retro_game_info* info, const struct retro_game_info* second)
{
    retro_unload_game();

    if (!info)
        return false;

    environ_cb(RETRO_ENVIRONMENT_GET_SENSOR_INTERFACE, &sensor_interface);
    check_variables();
    link_subsystem = second != NULL;
    init_instances(link_enabled || link_subsystem ? 2 : 1);
    apply_variables();

    const struct retro_game_info* roms[2] = { info, second ? second : info };

    for (unsigned i = 0; i < instance_count; i++)
    {
        GearboyCore* core = instances[i].core;

        load_bootroms(core);

        core->SetSGBEnabled(instance_count == 1 && sgb_enabled);
        core->SetSGBAllGames(sgb_all_games);
        core->SetBarcodeBoyMode(instance_count == 1 ? libretro_barcode_get_mode() : GB_BarcodeBoyMode_Disabled);
        core->SetPS2KeyboardMode(instance_count == 1 ? libretro_ps2_keyboard_get_mode() : GB_PS2KeyboardMode_Disabled);

        if (!load_rom(core, roms[i]))
        {
            log_cb(RETRO_LOG_ERROR, "Invalid or corrupted ROM for screen %u.\n", i + 1);
            retro_unload_game();
            return false;
        }
    }

    enum retro_pixel_format fmt = RETRO_PIXEL_FORMAT_RGB565;
    if (!environ_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &fmt))
    {
        log_cb(RETRO_LOG_INFO, "RETRO_PIXEL_FORMAT_RGB565 is not supported.\n");
        retro_unload_game();
        return false;
    }

    GearboyCore* single_core = instance_count == 1 ? instances[0].core : NULL;
    if (single_core && single_core->IsPS2KeyboardEnabled())
    {
        ps2_keyboard_enabled = libretro_ps2_keyboard_load(single_core);
        if (!ps2_keyboard_enabled)
        {
            log_cb(RETRO_LOG_WARN, "Frontend does not support PS/2 keyboard input.\n");
            single_core->SetPS2KeyboardMode(GB_PS2KeyboardMode_Disabled);
        }
    }

    barcode_enabled = libretro_barcode_load(single_core);

    struct retro_input_descriptor desc[] = {
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT,   "Left" },
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP,     "Up" },
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN,   "Down" },
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT,  "Right" },
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_START,  "Start" },
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_SELECT, "Select" },
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B,      "B" },
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A,      "A" },
        { 1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT,   "Left" },
        { 1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP,     "Up" },
        { 1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN,   "Down" },
        { 1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT,  "Right" },
        { 1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_START,  "Start" },
        { 1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_SELECT, "Select" },
        { 1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B,      "B" },
        { 1, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A,      "A" },
        { 2, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT,   "Left" },
        { 2, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP,     "Up" },
        { 2, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN,   "Down" },
        { 2, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT,  "Right" },
        { 2, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_START,  "Start" },
        { 2, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_SELECT, "Select" },
        { 2, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B,      "B" },
        { 2, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A,      "A" },
        { 3, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT,   "Left" },
        { 3, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP,     "Up" },
        { 3, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN,   "Down" },
        { 3, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT,  "Right" },
        { 3, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_START,  "Start" },
        { 3, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_SELECT, "Select" },
        { 3, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B,      "B" },
        { 3, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A,      "A" },
        { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_R, barcode_enabled ? "Scan Barcode" : NULL },
        { 0 },
    };

    environ_cb(RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS, desc);

    snprintf(retro_game_path, sizeof(retro_game_path), "%s", info->path ? info->path : "");

    set_memory_maps();

    if (instance_count == 2)
    {
        link_cable = new LibretroLink(instances);
        link_cable->Reset();
    }

    bool achievements = instance_count == 1;
    environ_cb(RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS, &achievements);

    game_loaded = true;

    update_sensors();

    memset(dpad_vertical_latch, 0, sizeof(dpad_vertical_latch));
    memset(dpad_horizontal_latch, 0, sizeof(dpad_horizontal_latch));
    memset(libretro_tilt_x, 0, sizeof(libretro_tilt_x));
    memset(libretro_tilt_y, 0, sizeof(libretro_tilt_y));

    if (link_cable && !link_subsystem)
    {
        const char* directory = NULL;
        environ_cb(RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY, &directory);
        link_cable->SetSavePath(info->path, directory);
        link_cable->PersistentMemory(false, vfs_interface);
    }

    return true;
}

static bool load_rom(GearboyCore* target, const struct retro_game_info* info)
{
    if (!info)
        return false;

    if (IsValidPointer(info->data) && (info->size > 0) && (info->size <= 0x7FFFFFFF))
        return target->LoadROMFromBuffer(reinterpret_cast<const u8*>(info->data), info->size, force_dmg, mapper, force_gba);

    if (!info->path || !info->path[0])
        return false;

    if (!vfs_interface)
        return target->LoadROM(info->path, force_dmg, mapper, force_gba);

    retro_vfs_file_handle* file = vfs_interface->open(info->path, RETRO_VFS_FILE_ACCESS_READ,
        RETRO_VFS_FILE_ACCESS_HINT_NONE);
    if (!file)
        return false;

    s64 size = (s64)vfs_interface->size(file);
    if ((size <= 0) || (size > 0x7FFFFFFF))
    {
        vfs_interface->close(file);
        return false;
    }

    u8* buffer = new u8[(int)size];
    s64 total = 0;

    while (total < size)
    {
        s64 read = (s64)vfs_interface->read(file, buffer + total, size - total);
        if (read <= 0)
            break;

        total += read;
    }

    bool loaded = vfs_interface->close(file) == 0 && total == size;

    if (loaded)
        loaded = target->LoadROMFromBuffer(buffer, (int)size, force_dmg, mapper, force_gba);

    SafeDeleteArray(buffer);
    return loaded;
}

void retro_unload_game(void)
{
    libretro_barcode_unload();
    barcode_enabled = false;

    libretro_ps2_keyboard_unload();
    ps2_keyboard_enabled = false;

    if (game_loaded && link_cable && !link_subsystem)
        link_cable->PersistentMemory(true, vfs_interface);

    clear_cheats();

    SafeDelete(link_cable);

    for (unsigned i = 0; i < instance_count; i++)
    {
        SafeDelete(instances[i].core);
        instances[i].sample_count = 0;
    }

    instance_count = 0;
    game_loaded = false;
    update_sensors();
    link_subsystem = false;
}

unsigned retro_get_region(void)
{
    return RETRO_REGION_NTSC;
}

bool retro_load_game_special(unsigned type, const struct retro_game_info *info, size_t num)
{
    if (type != GEARBOY_LINK_SUBSYSTEM || !info || num != 2)
        return false;

    return load_game(&info[0], &info[1]);
}

size_t retro_serialize_size(void)
{
    if (!game_loaded)
        return 0;

    if (link_cable)
        return link_cable->StateSize();

    if (barcode_enabled)
        return libretro_barcode_get_state_size();

    if (ps2_keyboard_enabled)
        return libretro_ps2_keyboard_get_state_size();

    size_t size = 0;
    instances[0].core->SaveState(NULL, size);
    return size;
}

bool retro_serialize(void *data, size_t size)
{
    if (!game_loaded)
        return false;

    if (barcode_enabled)
        return libretro_barcode_save_state(data, size);

    if (ps2_keyboard_enabled)
        return libretro_ps2_keyboard_save_state(data, size);

    return link_cable ? link_cable->SaveState(data, size) : instances[0].core->SaveState(reinterpret_cast<u8*>(data), size);
}

bool retro_unserialize(const void *data, size_t size)
{
    if (!game_loaded)
        return false;

    if (barcode_enabled)
        return libretro_barcode_load_state(data, size);

    if (ps2_keyboard_enabled)
        return libretro_ps2_keyboard_load_state(data, size);

    return link_cable ? link_cable->LoadState(data, size) : instances[0].core->LoadState(reinterpret_cast<const u8*>(data), size);
}

void *retro_get_memory_data(unsigned id)
{
    if (!game_loaded)
        return 0;

    GearboyCore* target = instances[0].core;

    if (id == GEARBOY_LINK_RAM_2 || id == GEARBOY_LINK_RTC_2)
    {
        if (instance_count < 2)
            return 0;

        target = instances[1].core;
    }
    else if (id >= 0x100 && id != GEARBOY_LINK_RAM_1 && id != GEARBOY_LINK_RTC_1)
        return 0;

    id &= 0xFF;

    switch (id)
    {
        case RETRO_MEMORY_SAVE_RAM:
            if (target->HasPersistentRam() && (target->GetMemory()->GetCurrentRule()->GetRamSize() > 0))
                return target->GetMemory()->GetCurrentRule()->GetRamBanks();
            return NULL;
        case RETRO_MEMORY_RTC:
            return target->GetMemory()->GetCurrentRule()->GetRTCMemory();
        case RETRO_MEMORY_SYSTEM_RAM:
            return target->IsCGB() ? target->GetMemory()->GetCGBRAM() : target->GetMemory()->GetMemoryMap() + 0xC000;
    }

    return NULL;
}

size_t retro_get_memory_size(unsigned id)
{
    if (!game_loaded)
        return 0;

    GearboyCore* target = instances[0].core;

    if (id == GEARBOY_LINK_RAM_2 || id == GEARBOY_LINK_RTC_2)
    {
        if (instance_count < 2)
            return 0;
        target = instances[1].core;
    }
    else if (id >= 0x100 && id != GEARBOY_LINK_RAM_1 && id != GEARBOY_LINK_RTC_1)
        return 0;

    id &= 0xFF;

    switch (id)
    {
        case RETRO_MEMORY_SAVE_RAM:
           return target->HasPersistentRam() ? target->GetMemory()->GetCurrentRule()->GetRamSize() : 0;
        case RETRO_MEMORY_RTC:
           return target->GetMemory()->GetCurrentRule()->GetRTCSize();
        case RETRO_MEMORY_SYSTEM_RAM:
           return target->IsCGB() ? 0x8000 : 0x2000;
    }

    return 0;
}

static void set_cheat(GearboyCore* target, const std::string& code)
{
    std::vector<std::string> parts;
    size_t begin = 0;

    while (true)
    {
        size_t plus = code.find('+', begin);

        if (plus == std::string::npos)
        {
            parts.push_back(code.substr(begin));
            break;
        }

        parts.push_back(code.substr(begin, plus - begin));
        begin = plus + 1;
    }

    bool split = parts.size() > 1;

    for (size_t i = 0; i < parts.size(); i++)
    {
        size_t length = parts[i].length();

        if ((length != 7) && (length != 8) && (length != 11))
            split = false;
    }

    if (!split)
    {
        target->SetCheat(code.c_str());
        return;
    }

    for (size_t i = 0; i < parts.size(); i++)
        target->SetCheat(parts[i].c_str());
}

static void apply_cheats(void)
{
    for (unsigned i = 0; i < instance_count; i++)
    {
        instances[i].core->ClearCheats();

        for (size_t j = 0; j < libretro_cheats.size(); j++)
        {
            if (!libretro_cheats[j].empty())
                set_cheat(instances[i].core, libretro_cheats[j]);
        }
    }
}

static void clear_cheats(void)
{
    libretro_cheats.clear();

    for (unsigned i = 0; i < instance_count; i++)
        instances[i].core->ClearCheats();
}

void retro_cheat_reset(void)
{
    clear_cheats();
}

void retro_cheat_set(unsigned index, bool enabled, const char *code)
{
    if (enabled)
    {
        if (index >= libretro_cheats.size())
            libretro_cheats.resize(index + 1);

        libretro_cheats[index] = code ? code : "";
    }
    else if (index < libretro_cheats.size())
    {
        libretro_cheats[index].clear();
    }

    apply_cheats();
}
