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

#if defined(__APPLE__)
    #define GL_SILENCE_DEPRECATION
    #include <OpenGL/gl3.h>
#else
    #define GLAD_GL_IMPLEMENTATION
    #include <glad.h>
#endif

#include <string>
#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "emu.h"
#include "config.h"
#include "gearboy.h"
#include "rewind.h"
#include "video_recorder.h"

#define OGL_RENDERER_IMPORT
#include "ogl_renderer.h"
#include "ogl_shader_chain.h"
#include "ogl_shader_program.h"

static ShaderPresetSourcePalette applied_shader_source_palette = ShaderPresetSourcePalette_Default;
static GB_RuntimeInfo current_runtime;
static u32 system_frame_buffer[SGB_SCREEN_WIDTH * SGB_SCREEN_HEIGHT];
static OglRendererScreenGeometry screen_geometry;
static int savestates_texture_slot = -1;
static u32 savestates_texture_generation = 0;
static u8* recording_buffer = NULL;
static int recording_buffer_size = 0;
static bool shader_output_valid = false;
static int shader_output_width = 0;
static int shader_output_height = 0;
static int shader_source_width = 0;
static int shader_source_height = 0;
static u64 shader_video_frame_counter = 0;

static uint32_t quad_shader_program = 0;
static uint32_t quad_vao = 0;
static uint32_t quad_vbo = 0;
static int quad_uniform_texture = -1;
static int quad_uniform_color = -1;
static int quad_uniform_tex_scale = -1;

static uint32_t color_program = 0;
static uint32_t color_fbo = 0;
static uint32_t color_raw_texture = 0;
static uint32_t color_texture = 0;
static int color_uniform_tex_scale = -1;
static int color_uniform_matrix = -1;
static int color_uniform_offset = -1;
static int color_uniform_gamma = -1;
static bool color_controls_valid = false;
static config_Monitor color_monitor;
static float color_matrix[9];
static float color_offset[3];
static float color_gamma = 1.0f;

static bool ogl_gui_initialized = false;

static bool init_ogl_gui(void);
static void init_ogl_emu(void);
static void init_ogl_debug(void);
static void init_ogl_savestates(void);
static bool init_shaders(void);
static void render_gui(void);
static bool should_use_internal_shader_chain(void);
static bool render_shader_output(bool new_frame);
static bool render_internal_shader_chain(int advanced_frames);
static bool render_external_shader_chain(void);
static void fill_shader_frame_info(OglShaderChainFrameInfo* info);
static void record_video_frame(bool shader_rendered, bool color_rendered);
static const u8* read_framebuffer(uint32_t framebuffer, int width, int height);
static void render_quad_preset(int pass_index, uint32_t program, uint32_t texture, int input_width, int input_height, int viewport_width, int viewport_height);
static void apply_shader_source_palette(void);
static void apply_configured_dmg_palette(void);
static void update_system_texture(void);
static void update_debug_textures(void);
static void update_savestates_texture(void);
static void update_current_runtime(void);
static void load_configured_shader_preset(void);
static void apply_shader_parameter_config(void);
static bool get_active_shader_preset_file(char* preset_file, size_t preset_file_size);
static float get_original_aspect(void);
static float get_framebuffer_scale(void);
static void configure_texture_2d(bool filter_linear);
static void create_texture_2d(uint32_t* texture, int width, int height, int internal_format, uint32_t format, uint32_t type, const void* pixels, bool filter_linear);
static void resize_texture_2d(uint32_t texture, int width, int height, int internal_format, uint32_t format, uint32_t type, const void* pixels, bool filter_linear);
static void init_color_pass(void);
static bool should_use_color_pass(void);
static bool monitor_equals(const config_Monitor& a, const config_Monitor& b);
static void daylight_to_rgb(double kelvin, double* rgb);
static void update_color_controls(void);
static void render_color_pass(uint32_t target, int width, int height);

bool ogl_renderer_init(void)
{
#if !defined(__APPLE__)
    int version = gladLoadGL((GLADloadfunc) SDL_GL_GetProcAddress);

    if (version == 0)
    {
        Error("GLAD: Failed to initialize OpenGL context");
        return false;
    }

    Log("GLAD: OpenGL %d.%d", GLAD_VERSION_MAJOR(version), GLAD_VERSION_MINOR(version));
#endif

    ogl_renderer_opengl_version = (const char*)glGetString(GL_VERSION);
    Log("Starting OpenGL %s", ogl_renderer_opengl_version);

    glDisable(GL_FRAMEBUFFER_SRGB);

    if (!init_shaders())
    {
        ogl_renderer_destroy();
        return false;
    }

    ogl_gui_initialized = init_ogl_gui();
    if (!ogl_gui_initialized)
    {
        ogl_renderer_destroy();
        return false;
    }

    init_ogl_emu();
    init_color_pass();

    if (!ogl_shader_chain_init("internal shader-chain framebuffer"))
    {
        ogl_renderer_destroy();
        return false;
    }

    load_configured_shader_preset();

    init_ogl_debug();
    init_ogl_savestates();

    return true;
}

void ogl_renderer_destroy(void)
{
    ogl_renderer_flush_recording();

    glDeleteTextures(1, &ogl_renderer_emu_texture);
    ogl_shader_chain_destroy();

    glDeleteTextures(1, &ogl_renderer_emu_debug_vram_background);
    glDeleteTextures(40, ogl_renderer_emu_debug_vram_sprites);
    glDeleteTextures(2, ogl_renderer_emu_debug_vram_tiles);
    glDeleteTextures(1, &ogl_renderer_emu_debug_checkerboard);
    glDeleteTextures(1, &ogl_renderer_emu_savestates);

    if (quad_shader_program)
        glDeleteProgram(quad_shader_program);
    if (quad_vao)
        glDeleteVertexArrays(1, &quad_vao);
    if (quad_vbo)
        glDeleteBuffers(1, &quad_vbo);

    quad_shader_program = 0;
    quad_vao = 0;
    quad_vbo = 0;

    if (color_program)
        glDeleteProgram(color_program);
    if (color_fbo)
        glDeleteFramebuffers(1, &color_fbo);

    glDeleteTextures(1, &color_raw_texture);
    glDeleteTextures(1, &color_texture);

    color_program = 0;
    color_fbo = 0;
    color_raw_texture = 0;
    color_texture = 0;
    color_controls_valid = false;

    SafeDeleteArray(recording_buffer);
    recording_buffer_size = 0;
    shader_output_valid = false;

    if (ogl_gui_initialized)
    {
        ImGui_ImplOpenGL3_Shutdown();
        ogl_gui_initialized = false;
    }
}

void ogl_renderer_begin_render(void)
{
    ImGui_ImplOpenGL3_NewFrame();
}

static void render_frame(bool new_frame)
{
    update_color_controls();

    bool use_internal_shader_chain = should_use_internal_shader_chain();
    bool shader_rendered = false;
    bool color_rendered = false;

    if (use_internal_shader_chain)
        shader_rendered = render_shader_output(new_frame);
    else
    {
        shader_output_valid = false;
        color_rendered = should_use_color_pass();

        if (color_rendered)
            render_color_pass(color_texture, current_runtime.screen_width, current_runtime.screen_height);
        else
            update_system_texture();
    }

    record_video_frame(shader_rendered, color_rendered);
}

void ogl_renderer_flush_recording(void)
{
    if (!emu_video_recording_frame_pending)
        return;

    update_current_runtime();
    apply_shader_source_palette();
    render_frame(true);
}

void ogl_renderer_render(bool new_frame)
{
    update_current_runtime();
    apply_shader_source_palette();

    if (config_debug.debug)
    {
        update_debug_textures();
    }

    update_savestates_texture();

    render_frame(new_frame);

    ImVec4 clear_color = ImVec4(config_video.background_color[config_emulator.theme][0], config_video.background_color[config_emulator.theme][1], config_video.background_color[config_emulator.theme][2], 1.00f);

    ImGuiIO& io = ImGui::GetIO();
    int fb_width = (int)(io.DisplaySize.x * io.DisplayFramebufferScale.x);
    int fb_height = (int)(io.DisplaySize.y * io.DisplayFramebufferScale.y);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_FRAMEBUFFER_SRGB);

    glViewport(0, 0, fb_width, fb_height);
    glClearColor(clear_color.x, clear_color.y, clear_color.z, clear_color.w);
    glClear(GL_COLOR_BUFFER_BIT);

    render_gui();
}

void ogl_renderer_end_render(void)
{
#if defined(__APPLE__) || defined(_WIN32)
    ImGuiIO& io = ImGui::GetIO();
    if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
    {
        SDL_Window* backup_current_window = SDL_GL_GetCurrentWindow();
        SDL_GLContext backup_current_context = SDL_GL_GetCurrentContext();
        ImGui::UpdatePlatformWindows();
        ImGui::RenderPlatformWindowsDefault();
        SDL_GL_MakeCurrent(backup_current_window, backup_current_context);
    }
#endif
}

void ogl_renderer_set_screen_geometry(const OglRendererScreenGeometry* geometry)
{
    if (!geometry)
        return;

    screen_geometry = *geometry;
}

uint32_t ogl_renderer_get_screen_texture(void)
{
    if (should_use_internal_shader_chain() && ogl_shader_chain_get_pass_texture() != 0)
        return ogl_shader_chain_get_pass_texture();

    if (should_use_color_pass())
        return color_texture;

    return ogl_renderer_emu_texture;
}

void ogl_renderer_get_screen_uv(float* u, float* v)
{
    if (should_use_internal_shader_chain())
    {
        if (u)
            *u = 1.0f;
        if (v)
            *v = 1.0f;
        return;
    }

    GB_RuntimeInfo runtime;
    GearboyCore* core = emu_get_core();

    if (IsValidPointer(core))
        core->GetRuntimeInfo(runtime);
    else
    {
        runtime.screen_width = GAMEBOY_WIDTH;
        runtime.screen_height = GAMEBOY_HEIGHT;
    }

    if (u)
        *u = (float)runtime.screen_width / (float)SYSTEM_TEXTURE_WIDTH;
    if (v)
        *v = (float)runtime.screen_height / (float)SYSTEM_TEXTURE_HEIGHT;
}

bool ogl_renderer_get_output_size(int* width, int* height)
{
    if (!should_use_internal_shader_chain())
        return false;

    *width = screen_geometry.physical_width;
    *height = screen_geometry.physical_height;
    return true;
}

bool ogl_renderer_load_shader_preset(const char* path)
{
    char resolved_path[SHADER_PRESET_MAX_PATH];

    if (!shader_preset_resolve_config_path(path, resolved_path, sizeof(resolved_path)))
    {
        Error("Shader preset is not in the bundled shader directory: %s", path ? path : "");
        return false;
    }

    if (!ogl_shader_chain_load_preset(resolved_path))
        return false;

    shader_output_valid = false;
    config_video.shader_mode = config_ShaderMode_External;
    apply_shader_parameter_config();

    char config_path[SHADER_PRESET_MAX_PATH];
    if (shader_preset_get_config_path(resolved_path, config_path, sizeof(config_path)))
        config_video.shader_preset_path.assign(config_path);

    ogl_renderer_save_shader_parameter_config();
    return true;
}

void ogl_renderer_unload_shader_preset(void)
{
    ogl_shader_chain_unload_preset();
    shader_output_valid = false;
    config_video.shader_mode = config_ShaderMode_PixelPerfect;
    config_video.shader_preset_path.clear();
}

void ogl_renderer_save_shader_parameter_config(void)
{
    char preset_file[SHADER_PRESET_MAX_PATH];

    if (!get_active_shader_preset_file(preset_file, sizeof(preset_file)))
        return;

    int count = ogl_shader_chain_get_parameter_count();

    if (ogl_shader_chain_get_variant_count() > 0)
        config_write_shader_variant(preset_file, ogl_shader_chain_get_variant_name(ogl_shader_chain_get_variant()));

    for (int i = 0; i < count; i++)
    {
        const ShaderPresetParameter* parameter = ogl_shader_chain_get_parameter(i);
        if (!parameter)
            continue;

        config_write_shader_parameter(preset_file, parameter->name, parameter->value);
    }
}

static bool init_ogl_gui(void)
{
#if defined(__APPLE__)
    return ImGui_ImplOpenGL3_Init("#version 150");
#else
    return ImGui_ImplOpenGL3_Init("#version 130");
#endif
}

static void init_ogl_emu(void)
{
    create_texture_2d(&ogl_renderer_emu_texture, SYSTEM_TEXTURE_WIDTH, SYSTEM_TEXTURE_HEIGHT,
        GL_RGB8, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, NULL, false);
}

static void init_ogl_debug(void)
{
    create_texture_2d(&ogl_renderer_emu_debug_vram_background, 256, 256, GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, (GLvoid*)emu_debug_background_buffer, false);

    for (int s = 0; s < 40; s++)
    {
        create_texture_2d(&ogl_renderer_emu_debug_vram_sprites[s], 8, 16, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, (GLvoid*)emu_debug_oam_buffers[s], false);
    }

    for (int b = 0; b < 2; b++)
        create_texture_2d(&ogl_renderer_emu_debug_vram_tiles[b], 128, 256, GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, NULL, false);

    const u8 l = EMU_DEBUG_CHECKER_LIGHT;
    const u8 d = EMU_DEBUG_CHECKER_DARK;
    const u8 checkerboard[2 * 2 * 4] = { l, l, l, 255, d, d, d, 255, d, d, d, 255, l, l, l, 255 };

    create_texture_2d(&ogl_renderer_emu_debug_checkerboard, 2, 2, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, (GLvoid*)checkerboard, false);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
}

static void init_ogl_savestates(void)
{
    create_texture_2d(&ogl_renderer_emu_savestates, SYSTEM_TEXTURE_WIDTH, SYSTEM_TEXTURE_HEIGHT, GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE, NULL, false);
    savestates_texture_slot = -1;
    savestates_texture_generation = 0;
}

static void render_gui(void)
{
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

static bool should_use_internal_shader_chain(void)
{
    return ogl_shader_chain_is_initialized() &&
            config_video.shader_mode == config_ShaderMode_External &&
            ogl_shader_chain_has_preset() &&
            !config_debug.debug &&
            screen_geometry.physical_width > 0 &&
            screen_geometry.physical_height > 0;
}

static bool render_shader_output(bool new_frame)
{
    bool same_size = (shader_output_width == screen_geometry.physical_width) &&
        (shader_output_height == screen_geometry.physical_height) &&
        (shader_source_width == current_runtime.screen_width) &&
        (shader_source_height == current_runtime.screen_height);

    if (!new_frame && shader_output_valid && same_size)
        return true;

    int advanced_frames = 0;

    if (emu_video_frame_counter != shader_video_frame_counter)
    {
        u64 delta = emu_video_frame_counter - shader_video_frame_counter;
        advanced_frames = (int)MIN(delta, (u64)0x10000);
        shader_video_frame_counter = emu_video_frame_counter;
    }

    shader_output_valid = render_internal_shader_chain(advanced_frames);
    shader_output_width = screen_geometry.physical_width;
    shader_output_height = screen_geometry.physical_height;
    shader_source_width = current_runtime.screen_width;
    shader_source_height = current_runtime.screen_height;

    return shader_output_valid;
}

static bool render_internal_shader_chain(int advanced_frames)
{
    bool filter_linear = ogl_shader_chain_get_preset_filter_linear();
    bool color = should_use_color_pass();

    OglShaderChainFrameInfo frame_info;
    fill_shader_frame_info(&frame_info);
    ogl_shader_chain_begin_frame(&frame_info, advanced_frames);

    OglShaderChainSourceTexture source_texture;
    source_texture.width = current_runtime.screen_width;
    source_texture.height = current_runtime.screen_height;
    source_texture.pixels = color ? NULL : emu_frame_buffer;
    source_texture.filter_linear = filter_linear;

    if (!ogl_shader_chain_update_source_texture(&source_texture))
    {
        update_system_texture();
        return false;
    }

    if (color)
        render_color_pass(ogl_shader_chain_get_source_texture(), source_texture.width, source_texture.height);

    return render_external_shader_chain();
}

static void fill_shader_frame_info(OglShaderChainFrameInfo* info)
{
    ogl_shader_chain_reset_frame_info(info, current_runtime.screen_width, current_runtime.screen_height);

    info->frame_direction = rewind_is_active() ? -1 : 1;
    info->original_fps = (float)current_runtime.fps;
    info->system_type = current_runtime.system_type;
    info->display_enabled = current_runtime.display_enabled ? 1 : 0;

    for (int i = 0; i < 4; i++)
        info->active_region[i] = (float)current_runtime.active_region[i];

    if (current_runtime.color_correction)
        info->core_flags |= OglShaderChainCoreFlag_ColorCorrection;
}

static bool render_external_shader_chain(void)
{
    glDisable(GL_BLEND);

    int pass_count = ogl_shader_chain_get_preset_pass_count();
    if (pass_count <= 0)
        return false;

    int original_width = current_runtime.screen_width;
    int original_height = current_runtime.screen_height;
    int input_width = original_width;
    int input_height = original_height;
    uint32_t input_texture = ogl_shader_chain_get_source_texture();

    for (int i = 0; i < pass_count; i++)
    {
        int output_width = screen_geometry.physical_width;
        int output_height = screen_geometry.physical_height;
        bool final_pass = i == pass_count - 1;
        OglShaderChainPassSize pass_size;
        pass_size.source_width = original_width;
        pass_size.source_height = original_height;
        pass_size.previous_width = input_width;
        pass_size.previous_height = input_height;
        pass_size.viewport_width = screen_geometry.physical_width;
        pass_size.viewport_height = screen_geometry.physical_height;

        ogl_shader_chain_get_preset_pass_output_size(i, &pass_size, &output_width, &output_height);

        uint32_t output_fbo = 0;
        uint32_t output_texture = 0;
        OglShaderChainFramebufferTexture framebuffer_texture;
        framebuffer_texture.width = output_width;
        framebuffer_texture.height = output_height;
        framebuffer_texture.float_framebuffer = ogl_shader_chain_get_preset_pass_float_framebuffer(i);

        if (final_pass)
        {
            framebuffer_texture.filter_linear = false;
            if (!ogl_shader_chain_resize_pass_texture(&framebuffer_texture))
                return false;
            output_fbo = ogl_shader_chain_get_pass_framebuffer();
            output_texture = ogl_shader_chain_get_pass_texture();
        }
        else
        {
            framebuffer_texture.filter_linear = ogl_shader_chain_get_preset_pass_filter_linear(i + 1);
            if (!ogl_shader_chain_resize_intermediate_texture(i, &framebuffer_texture))
                return false;
            output_fbo = ogl_shader_chain_get_intermediate_framebuffer(i);
            output_texture = ogl_shader_chain_get_intermediate_texture(i);
        }

        glBindFramebuffer(GL_FRAMEBUFFER, output_fbo);
        render_quad_preset(i, ogl_shader_chain_get_preset_pass_program(i), input_texture, input_width, input_height, output_width, output_height);

        input_texture = output_texture;
        input_width = output_width;
        input_height = output_height;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    return true;
}

static void record_video_frame(bool shader_rendered, bool color_rendered)
{
    if (!emu_video_recording_frame_pending)
        return;

    emu_video_recording_frame_pending = false;

    if (!shader_rendered)
    {
        if (color_rendered)
        {
            int width = current_runtime.screen_width;
            int height = current_runtime.screen_height;
            video_recorder_add_video(read_framebuffer(color_fbo, width, height), width, height, 4);
            return;
        }

        video_recorder_add_video((const u8*)emu_frame_buffer, current_runtime.screen_width, current_runtime.screen_height, 3);
        return;
    }

    int width = ogl_shader_chain_get_pass_width();
    int height = ogl_shader_chain_get_pass_height();

    if (width > 1)
        width &= ~1;
    if (height > 1)
        height &= ~1;

    video_recorder_add_video(read_framebuffer(ogl_shader_chain_get_pass_framebuffer(), width, height), width, height, 4);
}

static const u8* read_framebuffer(uint32_t framebuffer, int width, int height)
{
    int size = width * height * 4;

    if (size > recording_buffer_size)
    {
        SafeDeleteArray(recording_buffer);
        recording_buffer = new u8[size];
        recording_buffer_size = size;
    }

    glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, recording_buffer);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);

    return recording_buffer;
}

static void update_system_texture(void)
{
    int count = current_runtime.screen_width * current_runtime.screen_height;

    for (int i = 0; i < count; i++)
    {
        const GB_Color& color = emu_frame_buffer[i];
        system_frame_buffer[i] = 0xFF000000U | ((u32)color.red << 16) | ((u32)color.green << 8) | color.blue;
    }

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, ogl_renderer_emu_texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, current_runtime.screen_width, current_runtime.screen_height,
        GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, system_frame_buffer);
}

static void update_debug_textures(void)
{
    if (config_debug.show_video_nametable)
    {
        glBindTexture(GL_TEXTURE_2D, ogl_renderer_emu_debug_vram_background);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 256,
            GL_RGB, GL_UNSIGNED_BYTE, (GLvoid*) emu_debug_background_buffer);
    }

    if (config_debug.show_video_sprites)
    {
        for (int s = 0; s < 40; s++)
        {
            glBindTexture(GL_TEXTURE_2D, ogl_renderer_emu_debug_vram_sprites[s]);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 8, 16,
                    GL_RGBA, GL_UNSIGNED_BYTE, (GLvoid*) emu_debug_oam_buffers[s]);
        }
    }

    if (config_debug.show_video_tiles)
    {
        for (int b = 0; b < 2; b++)
        {
            glBindTexture(GL_TEXTURE_2D, ogl_renderer_emu_debug_vram_tiles[b]);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 16 * 8, 24 * 8,
                    GL_RGB, GL_UNSIGNED_BYTE, (GLvoid*) emu_debug_tile_buffers[b]);
        }
    }
}

static void update_savestates_texture(void)
{
    int i = config_emulator.save_slot;
    if (i < 0 || i >= 5)
        return;

    if ((savestates_texture_slot == i) && (savestates_texture_generation == emu_savestates_generation))
        return;

    savestates_texture_slot = i;
    savestates_texture_generation = emu_savestates_generation;

    if (IsValidPointer(emu_savestates_screenshots[i].data))
    {
        int width = emu_savestates_screenshots[i].width;
        int height = emu_savestates_screenshots[i].height;
        glBindTexture(GL_TEXTURE_2D, ogl_renderer_emu_savestates);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, (GLvoid*) emu_savestates_screenshots[i].data);
    }
}

static void render_quad_preset(int pass_index, uint32_t program, uint32_t texture, int input_width, int input_height, int viewport_width, int viewport_height)
{
    ogl_shader_chain_bind_preset_textures(pass_index, texture);

    glUseProgram(program);
    OglShaderChainUniforms uniforms;
    uniforms.source_width = current_runtime.screen_width;
    uniforms.source_height = current_runtime.screen_height;
    uniforms.input_width = input_width;
    uniforms.input_height = input_height;
    uniforms.output_width = viewport_width;
    uniforms.output_height = viewport_height;
    uniforms.viewport_width = screen_geometry.physical_width;
    uniforms.viewport_height = screen_geometry.physical_height;
    uniforms.original_aspect = get_original_aspect();
    uniforms.framebuffer_scale = get_framebuffer_scale();
    uniforms.background_color[0] = config_video.background_color[config_emulator.theme][0];
    uniforms.background_color[1] = config_video.background_color[config_emulator.theme][1];
    uniforms.background_color[2] = config_video.background_color[config_emulator.theme][2];

    ogl_shader_chain_apply_preset_uniforms(pass_index, &uniforms);

    glViewport(0, 0, viewport_width, viewport_height);

    glBindVertexArray(quad_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glUseProgram(0);

    glActiveTexture(GL_TEXTURE0);
}

static void apply_shader_source_palette(void)
{
    ShaderPresetSourcePalette source_palette = ShaderPresetSourcePalette_Default;

    if (should_use_internal_shader_chain() && ogl_shader_chain_has_preset())
        source_palette = ogl_shader_chain_get_preset_source_palette();

    if (source_palette == applied_shader_source_palette)
        return;

    if (source_palette == ShaderPresetSourcePalette_BlackWhite)
        emu_dmg_predefined_palette_override(2);
    else
    {
        emu_dmg_predefined_palette_override(-1);
        apply_configured_dmg_palette();
    }

    applied_shader_source_palette = source_palette;
    emu_render_current_frame();
}

static void apply_configured_dmg_palette(void)
{
    int custom = config_video.palette - 6;

    if (custom < 0 || custom >= config_max_custom_palettes)
    {
        emu_dmg_predefined_palette(config_video.palette);
    }
    else
    {
        GB_Color c0 = config_video.color[custom][0];
        GB_Color c1 = config_video.color[custom][1];
        GB_Color c2 = config_video.color[custom][2];
        GB_Color c3 = config_video.color[custom][3];
        emu_dmg_palette(c0, c1, c2, c3);
    }
}

static void update_current_runtime(void)
{
    current_runtime.screen_width = GAMEBOY_WIDTH;
    current_runtime.screen_height = GAMEBOY_HEIGHT;

    GearboyCore* core = emu_get_core();
    if (IsValidPointer(core))
        core->GetRuntimeInfo(current_runtime);
}

static void load_configured_shader_preset(void)
{
    if (config_video.shader_mode != config_ShaderMode_External || config_video.shader_preset_path.empty())
        return;

    char resolved_path[SHADER_PRESET_MAX_PATH];

    if (!shader_preset_resolve_config_path(config_video.shader_preset_path.c_str(), resolved_path, sizeof(resolved_path)))
    {
        Error("Configured shader preset is not available in the bundled shader directory: %s", config_video.shader_preset_path.c_str());
        ogl_renderer_unload_shader_preset();
        return;
    }

    if (!ogl_shader_chain_load_preset(resolved_path))
    {
        Error("Unable to load configured shader preset: %s", ogl_shader_chain_get_last_error());
        ogl_renderer_unload_shader_preset();
        return;
    }

    char config_path[SHADER_PRESET_MAX_PATH];

    if (shader_preset_get_config_path(resolved_path, config_path, sizeof(config_path)))
        config_video.shader_preset_path.assign(config_path);
    else
        config_video.shader_preset_path.clear();

    apply_shader_parameter_config();
}

static void apply_shader_parameter_config(void)
{
    char preset_file[SHADER_PRESET_MAX_PATH];

    if (!get_active_shader_preset_file(preset_file, sizeof(preset_file)))
        return;

    int parameter_count = ogl_shader_chain_get_parameter_count();
    std::string variant;

    if (config_read_shader_variant(preset_file, variant))
    {
        int index = ogl_shader_chain_find_variant(variant.c_str());
        if (index >= 0)
            ogl_shader_chain_set_variant(index);
    }

    for (int i = 0; i < parameter_count; i++)
    {
        const ShaderPresetParameter* parameter = ogl_shader_chain_get_parameter(i);
        if (!parameter)
            continue;

        float value = 0.0f;
        if (config_read_shader_parameter(preset_file, parameter->name, &value))
            ogl_shader_chain_set_parameter(i, value);
    }
}

static bool get_active_shader_preset_file(char* preset_file, size_t preset_file_size)
{
    if (!preset_file || preset_file_size == 0 || !ogl_shader_chain_has_preset())
        return false;

    return shader_preset_get_config_path(ogl_shader_chain_get_preset_path(), preset_file, preset_file_size);
}

static float get_original_aspect(void)
{
    if (current_runtime.screen_height <= 0)
        return 1.0f;

    return (float)current_runtime.screen_width / (float)current_runtime.screen_height;
}

static float get_framebuffer_scale(void)
{
    float scale = roundf(screen_geometry.framebuffer_scale_x);
    return scale < 1.0f ? 1.0f : scale;
}

static void configure_texture_2d(bool filter_linear)
{
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter_linear ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter_linear ? GL_LINEAR : GL_NEAREST);
}

static void create_texture_2d(uint32_t* texture, int width, int height, int internal_format, uint32_t format, uint32_t type, const void* pixels, bool filter_linear)
{
    glGenTextures(1, texture);
    resize_texture_2d(*texture, width, height, internal_format, format, type, pixels, filter_linear);
}

static void resize_texture_2d(uint32_t texture, int width, int height, int internal_format, uint32_t format, uint32_t type, const void* pixels, bool filter_linear)
{
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, internal_format, width, height, 0, format, type, pixels);
    configure_texture_2d(filter_linear);
}

static void init_color_pass(void)
{
    const char* fs_body =
        "in vec2 vTexCoord;\n"
        "out vec4 FragColor;\n"
        "uniform sampler2D uTexture;\n"
        "uniform vec2 uTexScale;\n"
        "uniform mat3 uMatrix;\n"
        "uniform vec3 uOffset;\n"
        "uniform float uGamma;\n"
        "void main() {\n"
        "    vec3 color = clamp(uMatrix * texture(uTexture, vTexCoord * uTexScale).rgb + uOffset, 0.0, 1.0);\n"
        "    FragColor = vec4(pow(color, vec3(uGamma)), 1.0);\n"
        "}\n";

    color_program = ogl_shader_program_create_fragment("Monitor controls", fs_body, NULL, 0);

    if (!color_program)
        return;

    color_uniform_tex_scale = glGetUniformLocation(color_program, "uTexScale");
    color_uniform_matrix = glGetUniformLocation(color_program, "uMatrix");
    color_uniform_offset = glGetUniformLocation(color_program, "uOffset");
    color_uniform_gamma = glGetUniformLocation(color_program, "uGamma");

    glUseProgram(color_program);
    glUniform1i(glGetUniformLocation(color_program, "uTexture"), 0);
    glUseProgram(0);

    create_texture_2d(&color_raw_texture, SYSTEM_TEXTURE_WIDTH, SYSTEM_TEXTURE_HEIGHT,
        GL_RGBA8, GL_RGB, GL_UNSIGNED_BYTE, NULL, false);
    create_texture_2d(&color_texture, SYSTEM_TEXTURE_WIDTH, SYSTEM_TEXTURE_HEIGHT,
        GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, NULL, false);
    glGenFramebuffers(1, &color_fbo);
}

static bool should_use_color_pass(void)
{
    return color_program && color_fbo && !config_debug.debug &&
        !monitor_equals(config_video.monitor, config_monitor_defaults);
}

static bool monitor_equals(const config_Monitor& a, const config_Monitor& b)
{
    return (a.brightness == b.brightness) && (a.contrast == b.contrast) && (a.saturation == b.saturation) &&
        (a.hue == b.hue) && (a.temperature == b.temperature) && (a.gamma == b.gamma);
}

static void daylight_to_rgb(double kelvin, double* rgb)
{
    double t = kelvin;
    double x = t <= 7000.0 ? (-4.6070e9 / (t * t * t)) + (2.9678e6 / (t * t)) + (0.09911e3 / t) + 0.244063 :
        (-2.0064e9 / (t * t * t)) + (1.9018e6 / (t * t)) + (0.24748e3 / t) + 0.237040;
    double y = (-3.0 * x * x) + (2.87 * x) - 0.275;
    double cie_x = x / y;
    double cie_z = (1.0 - x - y) / y;

    rgb[0] = (3.2404542 * cie_x) - 1.5371385 - (0.4985314 * cie_z);
    rgb[1] = (-0.9692660 * cie_x) + 1.8760108 + (0.0415560 * cie_z);
    rgb[2] = (0.0556434 * cie_x) - 0.2040259 + (1.0572252 * cie_z);
}

static void update_color_controls(void)
{
    const config_Monitor& monitor = config_video.monitor;

    if (color_controls_valid && monitor_equals(monitor, color_monitor))
        return;

    color_monitor = monitor;
    color_controls_valid = true;
    shader_output_valid = false;

    double white[3];
    double reference[3];
    double gains[3];
    double peak = 0.0;

    daylight_to_rgb(CLAMP(monitor.temperature, 4000, 25000), white);
    daylight_to_rgb(config_monitor_defaults.temperature, reference);

    for (int i = 0; i < 3; i++)
    {
        white[i] /= reference[i];
        peak = MAX(peak, white[i]);
    }

    for (int i = 0; i < 3; i++)
        gains[i] = pow(white[i] / peak, 1.0 / 2.2);

    double contrast = monitor.contrast / 100.0;
    double saturation = monitor.saturation / 100.0;
    double angle = monitor.hue * 3.14159265358979 / 180.0;
    double hue_cos = saturation * cos(angle);
    double hue_sin = saturation * sin(angle);
    double offset = 0.5 - (0.5 * contrast) + (monitor.brightness / 200.0);

    for (int j = 0; j < 3; j++)
    {
        double rgb[3] = { 0.0, 0.0, 0.0 };
        rgb[j] = 1.0;
        double y = (0.299 * rgb[0]) + (0.587 * rgb[1]) + (0.114 * rgb[2]);
        double u = 0.492111 * (rgb[2] - y);
        double v = 0.877283 * (rgb[0] - y);
        double out[3];
        out[0] = y + (((u * hue_sin) + (v * hue_cos)) / 0.877283);
        out[2] = y + (((u * hue_cos) - (v * hue_sin)) / 0.492111);
        out[1] = (y - (0.299 * out[0]) - (0.114 * out[2])) / 0.587;

        for (int i = 0; i < 3; i++)
            color_matrix[(j * 3) + i] = (float)(out[i] * contrast * gains[i]);
    }

    for (int i = 0; i < 3; i++)
        color_offset[i] = (float)(offset * gains[i]);

    color_gamma = (float)(100.0 / MAX(monitor.gamma, 1));
}

static void render_color_pass(uint32_t target, int width, int height)
{
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, color_raw_texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, (GLvoid*)emu_frame_buffer);

    glBindFramebuffer(GL_FRAMEBUFFER, color_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);
    glDisable(GL_BLEND);
    glViewport(0, 0, width, height);

    glUseProgram(color_program);
    glUniform2f(color_uniform_tex_scale, (float)width / (float)SYSTEM_TEXTURE_WIDTH,
        (float)height / (float)SYSTEM_TEXTURE_HEIGHT);
    glUniformMatrix3fv(color_uniform_matrix, 1, GL_FALSE, color_matrix);
    glUniform3fv(color_uniform_offset, 1, color_offset);
    glUniform1f(color_uniform_gamma, color_gamma);

    glBindVertexArray(quad_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glUseProgram(0);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

static bool init_shaders(void)
{
    const char* version = ogl_shader_program_get_glsl_version();

    const char* vs_body =
        "in vec2 aPos;\n"
        "in vec2 aTexCoord;\n"
        "out vec2 vTexCoord;\n"
        "uniform vec2 uTexScale;\n"
        "void main() {\n"
        "    gl_Position = vec4(aPos, 0.0, 1.0);\n"
        "    vTexCoord = aTexCoord * uTexScale;\n"
        "}\n";

    const char* fs_body =
        "in vec2 vTexCoord;\n"
        "out vec4 FragColor;\n"
        "uniform sampler2D uTexture;\n"
        "uniform vec4 uColor;\n"
        "uniform vec2 uTexScale;\n"
        "void main() {\n"
        "    FragColor = texture(uTexture, vTexCoord) * uColor;\n"
        "}\n";

    const char* vs_sources[2] = { version, vs_body };
    const char* fs_sources[2] = { version, fs_body };

    uint32_t vs = ogl_shader_program_compile_shader(GL_VERTEX_SHADER, "Quad vertex", vs_sources, 2, NULL, 0);
    if (!vs)
        return false;

    uint32_t fs = ogl_shader_program_compile_shader(GL_FRAGMENT_SHADER, "Quad fragment", fs_sources, 2, NULL, 0);
    if (!fs)
    {
        glDeleteShader(vs);
        return false;
    }

    quad_shader_program = ogl_shader_program_link(vs, fs, "Quad shader", NULL, 0);

    glDeleteShader(vs);
    glDeleteShader(fs);

    if (!quad_shader_program)
        return false;

    quad_uniform_tex_scale = glGetUniformLocation(quad_shader_program, "uTexScale");
    quad_uniform_texture = glGetUniformLocation(quad_shader_program, "uTexture");
    quad_uniform_color = glGetUniformLocation(quad_shader_program, "uColor");

    glUseProgram(quad_shader_program);
    glUniform1i(quad_uniform_texture, 0);
    glUseProgram(0);

    float quad_vertices[] = {
        -1.0f, -1.0f,  0.0f,  0.0f,
         3.0f, -1.0f,  2.0f,  0.0f,
        -1.0f,  3.0f,  0.0f,  2.0f,
    };

    glGenVertexArrays(1, &quad_vao);
    glGenBuffers(1, &quad_vbo);

    glBindVertexArray(quad_vao);
    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad_vertices), quad_vertices, GL_STATIC_DRAW);

    GLint pos_attrib = glGetAttribLocation(quad_shader_program, "aPos");
    GLint tex_attrib = glGetAttribLocation(quad_shader_program, "aTexCoord");

    glEnableVertexAttribArray(pos_attrib);
    glVertexAttribPointer(pos_attrib, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);

    glEnableVertexAttribArray(tex_attrib);
    glVertexAttribPointer(tex_attrib, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    Debug("Quad shader initialized (program=%u, vao=%u, vbo=%u)", quad_shader_program, quad_vao, quad_vbo);
    return true;
}