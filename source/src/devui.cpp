#include <algorithm>
#include <cstdio>

#include <glad/glad.h>
#include <SDL.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include "../third_party/imgui/imgui_impl_sdl2.h"

#include "cube.h"
#include "perf.h"
#include "postfx.h"
#include "world_shader.h"
#include "modern_ui.h"
#include "bot/bot.h"
#include "devui.h"

#ifdef clamp
#undef clamp
#endif
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

extern int usevbo, modernbots, hrtf;
extern bool strips_using_persistent_vbo();
extern SDL_Window *screen;
extern void inputgrab(bool on, bool delay = false);

VARFP(devoverlay, 0, 0, 1, {
    if(screen) inputgrab(!devoverlay && !modern_ui_menu_interactive());
});

COMMANDF(toggledevui, "", () { devui_toggle(); });

namespace
{
    bool g_initialized = false;
    float g_history_ms[240] = {};
}

void devui_init(SDL_Window *window, SDL_GLContext gl_context)
{
    if(g_initialized || !window || !gl_context) return;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = NULL;

    int dw = 0, dh = 0;
    SDL_GL_GetDrawableSize(window, &dw, &dh);
    modern_ui_init_fonts(dh > 0 ? dh : 1080);
    modern_ui_apply_theme();

    ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
    ImGui_ImplOpenGL3_Init("#version 130");

    g_initialized = true;
}

void devui_shutdown()
{
    if(!g_initialized) return;
    modern_ui_shutdown();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    g_initialized = false;
}

bool devui_is_open()
{
    return g_initialized && devoverlay != 0;
}

void devui_toggle()
{
    devoverlay = devoverlay ? 0 : 1;
    if(screen) inputgrab(!devoverlay && !modern_ui_menu_interactive());
}

bool devui_process_event(const SDL_Event *event)
{
    if(!g_initialized || !event) return false;
    if(!devoverlay && !modern_ui_menu_interactive()) return false;
    ImGui_ImplSDL2_ProcessEvent(event);
    return true;
}

bool devui_wants_mouse()
{
    if(!g_initialized) return false;
    if(!devui_is_open() && !modern_ui_menu_interactive()) return false;
    return ImGui::GetIO().WantCaptureMouse;
}

bool devui_wants_keyboard()
{
    if(!g_initialized) return false;
    if(!devui_is_open() && !modern_ui_menu_interactive()) return false;
    return ImGui::GetIO().WantCaptureKeyboard;
}

void devui_render(int drawable_w, int drawable_h)
{
    const bool dev_open = devui_is_open();
    const bool ui_active = modern_ui_needs_imgui_frame();
    if(!g_initialized || (!dev_open && !ui_active)) return;

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    if(ui_active) modern_ui_render(drawable_w, drawable_h);

    if(dev_open)
    {
        const float scale  = std::clamp(float(std::max(1, drawable_h)) / 1080.0f, 0.75f, 2.0f);
        const float fscale = modern_ui_font_base_scale();
        ImGui::SetNextWindowPos(ImVec2(24.0f * scale, 24.0f * scale), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(376.0f * scale, 0.0f), ImGuiCond_FirstUseEver);

        bool open = true;
        ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.043f, 0.055f, 0.051f, 0.90f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.173f, 0.208f, 0.188f, 0.65f));
        if(ImGui::Begin("##TacticalTelemetryOverlay", &open, flags))
        {
            ImFont *disp = modern_ui_font_display();
            ImFont *mono = modern_ui_font_mono();
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float avail_w = ImGui::GetContentRegionAvail().x;
            ImVec2 hp = ImGui::GetCursorScreenPos();

            // Minimalist header + close action
            if(disp) ImGui::PushFont(disp, 15.0f * fscale);
            ImGui::TextColored(ImVec4(0.847f, 0.635f, 0.227f, 1.0f), "TELEMETRY");
            if(disp) ImGui::PopFont();
            ImGui::SameLine();
            if(mono) ImGui::PushFont(mono, 11.5f * fscale);
            ImGui::TextColored(ImVec4(0.545f, 0.596f, 0.565f, 0.85f), "  [P / F10]");
            if(mono) ImGui::PopFont();

            dl->AddLine(ImVec2(hp.x, hp.y + 24.0f * scale),
                        ImVec2(hp.x + avail_w, hp.y + 24.0f * scale),
                        IM_COL32(44, 53, 48, 170), 1.0f);
            ImGui::Dummy(ImVec2(avail_w, 8.0f * scale));

            const PerfStats &ps = perf_cached_stats();
            if(mono) ImGui::PushFont(mono, 13.5f * fscale);
            ImGui::TextColored(ImVec4(0.925f, 0.937f, 0.914f, 1.0f),
                               "%.1f FPS   ·   1%% %.1f   ·   %.2f ms",
                               ps.avg_fps, ps.low1_fps, ps.avg_ms);
            if(mono) ImGui::PopFont();
            if(mono) ImGui::PushFont(mono, 11.5f * fscale);
            ImGui::TextColored(ImVec4(0.545f, 0.596f, 0.565f, 0.88f),
                               "P99 %.2f ms   ·   MAX %.2f ms", ps.p99_ms, ps.max_ms);
            if(mono) ImGui::PopFont();

            ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
            const int count = perf_copy_history_ms(g_history_ms, 240);
            if(count > 0)
            {
                float plot_max = 16.7f;
                for(int i = 0; i < count; i++) plot_max = std::max(plot_max, g_history_ms[i]);
                modern_ui_draw_frametime_sparkline("tele_ft", g_history_ms, count, 56.0f * scale, plot_max * 1.1f);
                ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
            }

            auto stage_row = [](const char *label, double ms) {
                char vbuf[24];
                std::snprintf(vbuf, sizeof(vbuf), "%.3f ms", ms);
                modern_ui_draw_keyvalue_row(label, vbuf, false);
            };
            stage_row("World + Physics", ps.stage_avg_ms[PERF_STAGE_WORLD]);
            stage_row("Render World",    ps.stage_avg_ms[PERF_STAGE_R_WORLD]);
            stage_row("Render Models",   ps.stage_avg_ms[PERF_STAGE_R_MODELS]);
            stage_row("GLSL Post-FX",    ps.stage_avg_ms[PERF_STAGE_R_POSTFX]);
            stage_row("HUD / UI",        ps.stage_avg_ms[PERF_STAGE_R_HUD]);
            stage_row("Swap Buffers",    ps.stage_avg_ms[PERF_STAGE_SWAP]);

            ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
            if(mono) ImGui::PushFont(mono, 11.0f * fscale);
            ImGui::TextColored(ImVec4(0.545f, 0.596f, 0.565f, 0.85f), "%s · %s · %s · Dlights %d",
                               world_shader_is_active() ? "GLSL330" : "FFP",
                               postfx_is_hdr() ? "HDR16F" : "LDR",
                               usevbo ? (strips_using_persistent_vbo() ? "RingVBO" : "VBO") : "Client",
                               world_shader_active_dlights());
            ImGui::TextColored(ImVec4(0.545f, 0.596f, 0.565f, 0.85f), "%s · Indoor %.0f%% · Occ %d · Bots %d",
                               audiomgr_efx_active() ? (audiomgr.hrtfactive() ? "EFX+HRTF" : "EFX") : (hrtf ? "HRTF" : "Stereo"),
                               audiomgr_room_indoor() * 100.0f,
                               audiomgr_occluded_count(),
                               bots.length());
            if(mono) ImGui::PopFont();

            ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
            if(modern_ui_draw_action_button("Full Diagnostics", 220.0f * scale, false))
            {
                devoverlay = 0;
                modern_ui_open_options(4);
                if(screen) inputgrab(false);
            }
            ImGui::SameLine();
            if(modern_ui_draw_action_button("Hide", 88.0f * scale, false))
                open = false;
        }
        ImGui::End();
        ImGui::PopStyleColor(2);

        if(!open && devoverlay)
        {
            devoverlay = 0;
            if(screen) inputgrab(!modern_ui_menu_interactive());
        }
    }

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}
