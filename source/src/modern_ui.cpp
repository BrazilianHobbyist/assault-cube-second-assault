#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#include <glad/glad.h>
#include <imgui.h>

#include "cube.h"
#include "perf.h"
#include "gunplay.h"
#include "weapon_variants.h"
#include "postfx.h"
#include "world_shader.h"
#include "gltf_viewmodel.h"
#include "modern_ui.h"
#include "bot/bot.h"

#ifdef clamp
#undef clamp
#endif
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

VARP(modernui, 0, 1, 1);
VARP(moderncompass, 0, 0, 1); // Deprecated (retained for saved.cfg backwards-compatibility)
VARP(modernheader, 0, 1, 1);
VARP(modernkillfeed, 0, 1, 1);

extern gmenu *curmenu;
extern void *scoremenu;
extern int blankouthud, ispaused, gametimecurrent, gametimemaximum, gametimedisplay, lastgametimeupdate, showmap, conopen;
extern int showstats, showperf, showtargetname, modernfx, maxparticles;
extern char *nextprimary;
extern int vsync, maxfps, minimizedfps, preciseclock, hrtf, waterreflect, stencilshadow;
extern int fastreaddepth, usevbo, usepersistentvbo, cpumatrices;
extern bool strips_using_persistent_vbo();
extern int modernfeel, adstoggle, autoadssens, sprintstyle, sprintcancelads, modernhud, codphysics, tacticalslide, healthregen, modernheadshots, autovault, hitflinch, reloadcancel, weaponrebalance;
extern int codcrosshair, crosshairbloom, crosshairfadeads, adsdot, hitmarker, hitmarkersound, nadewarning, heartbeat, righthanded;
extern int hidedamageindicator, damageindicatortime, damageindicatoralpha, hideradar, radarheight, hidespecthud;
extern int postfx, postfx_hdr, postfx_fxaa, postfx_ssao, postfx_bloom, postfx_atmo, postfx_ads_dof, postfx_filmtweaks, postfx_reactive, postfx_preset, gltfviewmodels;
extern int modernshader;
extern float world_dlights_hdr, world_microrelief, model_rimlight;
extern int modernaudio, audio_reverb, audio_muffle, audio_surface, audio_occlusion, audio_dynreverb, audio_ducking, modernbots, botai_debug;
extern float fov, sensitivity, adssensscale, viewmodelfov, sprintspeed, sprintfovboost, weaponswitchspeed, camviewkick, cam_bob, camrollscale, slidespeed;
extern float vm_hip_x, vm_hip_y, vm_hip_z, vm_ads_x, vm_ads_y, vm_ads_z, vm_sway, vm_bob;
extern float postfx_ssao_strength, postfx_ssao_radius, postfx_bloom_threshold, postfx_bloom_intensity, postfx_atmo_density, postfx_ads_dof_strength;
extern float postfx_sharpen, postfx_contrast, postfx_brightness, postfx_saturation, postfx_filmic, postfx_vignette, postfx_motion;
extern float postfx_dark_r, postfx_dark_g, postfx_dark_b, postfx_light_r, postfx_light_g, postfx_light_b;
extern float audio_reverb_mix;
extern int soundvol, musicvol;
extern SDL_Window *screen;
extern SDL_GLContext glcontext;
extern glmatrixf mvmatrix, projmatrix, mvpmatrix;
extern vector<bounceent *> bounceents;
extern hashtable<const char *, ident> *idents;

extern void calcteamscores(int scores[4]);
extern void fovchanged();
extern playerent *playerincrosshair();

namespace
{
    // -------------------------------------------------------------------------
    // Tactical Minimalist Design System (UiTheme)
    // Dark slate/charcoal #0B0E0D / #121614, crisp off-white #ECEFE9,
    // muted brass #D8A23A, desaturated sage #6E947A, razor-thin 1px hairlines.
    // -------------------------------------------------------------------------
    namespace UiTheme
    {
        inline ImVec4 bg_canvas(float a = 0.94f)   { return ImVec4(0.043f, 0.055f, 0.051f, a); } // #0B0E0D
        inline ImVec4 bg_surface(float a = 0.90f)  { return ImVec4(0.071f, 0.086f, 0.078f, a); } // #121614
        inline ImVec4 bg_elevated(float a = 0.94f) { return ImVec4(0.102f, 0.125f, 0.114f, a); } // #1A201D
        inline ImVec4 bg_hover(float a = 0.96f)    { return ImVec4(0.137f, 0.169f, 0.153f, a); } // #232B27
        inline ImVec4 brass_v4(float a = 1.00f)    { return ImVec4(0.847f, 0.635f, 0.227f, a); } // #D8A23A
        inline ImVec4 sage_v4(float a = 1.00f)     { return ImVec4(0.431f, 0.580f, 0.478f, a); } // #6E947A
        inline ImVec4 text_hi_v4(float a = 1.00f)  { return ImVec4(0.925f, 0.937f, 0.914f, a); } // #ECEFE9
        inline ImVec4 text_dim_v4(float a = 0.92f) { return ImVec4(0.545f, 0.596f, 0.565f, a); } // #8B9890

        inline ImU32 canvas_u32(int a = 230)       { return IM_COL32(11, 14, 13, a); }           // #0B0E0D
        inline ImU32 surface_u32(int a = 224)      { return IM_COL32(18, 22, 20, a); }           // #121614
        inline ImU32 elevated_u32(int a = 232)     { return IM_COL32(26, 32, 29, a); }           // #1A201D
        inline ImU32 hairline_u32(int a = 155)     { return IM_COL32(44, 53, 48, a); }           // #2C3530
        inline ImU32 hairline_hi_u32(int a = 185)  { return IM_COL32(56, 68, 62, a); }           // #38443E
        inline ImU32 brass_u32(int a = 255)        { return IM_COL32(216, 162, 58, a); }         // #D8A23A
        inline ImU32 sage_u32(int a = 255)         { return IM_COL32(110, 148, 122, a); }        // #6E947A
        inline ImU32 text_hi_u32(int a = 255)      { return IM_COL32(236, 239, 233, a); }        // #ECEFE9
        inline ImU32 text_dim_u32(int a = 230)     { return IM_COL32(139, 152, 144, a); }        // #8B9890
        inline ImU32 cla_u32(int a = 255)          { return IM_COL32(209, 91, 82, a); }          // #D15B52
        inline ImU32 rvsf_u32(int a = 255)         { return IM_COL32(91, 154, 209, a); }         // #5B9AD1
        inline ImU32 hp_good_u32(int a = 255)      { return IM_COL32(110, 158, 123, a); }        // #6E9E7B
        inline ImU32 hp_warn_u32(int a = 255)      { return IM_COL32(216, 162, 58, a); }         // #D8A23A
        inline ImU32 hp_crit_u32(int a = 255)      { return IM_COL32(201, 77, 70, a); }          // #C94D46
        inline ImU32 armor_u32(int a = 255)        { return IM_COL32(107, 160, 196, a); }        // #6BA0C4
    }

    ImFont *g_font_ui      = nullptr;
    ImFont *g_font_display = nullptr;
    ImFont *g_font_hud     = nullptr;
    ImFont *g_font_mono    = nullptr;
    ImFont *g_font_small   = nullptr;
    float   g_ui_scale        = 1.0f;
    float   g_font_base_scale = 1.0f;
    float   g_theme_scale     = 1.0f;

    Texture *g_tex_menu_bg = nullptr;
    Texture *g_tex_emblem  = nullptr;
    bool     g_tex_attempted = false;

    enum MenuModal
    {
        MODAL_NONE    = 0,
        MODAL_PLAY    = 1,
        MODAL_ARMORY  = 2,
        MODAL_OPTIONS = 3,
        MODAL_GENERIC = 4
    };

    MenuModal g_active_modal      = MODAL_NONE;
    bool      g_modal_standalone  = false;
    bool      g_main_backdrop_ctx = false;
    int       g_options_tab       = 0;
    int       g_armory_tab        = 0;
    int       g_play_tab          = 0;
    bool      g_force_options_tab = false;
    gmenu    *g_last_seen_menu    = nullptr;
    gmenu    *g_last_generic_menu = nullptr;
    char      g_generic_filter[128] = {};
    float     g_frametime_hist[180] = {};

    struct KillFeedEntry
    {
        std::string actor;
        std::string victim;
        std::string weapon;
        int actor_team = TEAM_SPECT;
        int victim_team = TEAM_SPECT;
        bool actor_is_self = false;
        bool victim_is_self = false;
        bool headshot = false;
        bool suicide = false;
        int timestamp_ms = 0;
    };

    std::deque<KillFeedEntry> g_killfeed;
    constexpr int kMaxKillFeed = 5;
    constexpr int kKillFeedDurationMs = 5600;

    struct ScorePopup
    {
        std::string points;
        std::string subtitle;
        bool headshot = false;
        int timestamp_ms = 0;
    };
    std::deque<ScorePopup> g_score_popups;
    constexpr int kScorePopupDurationMs = 1100;

    struct DamageArcEntry
    {
        vec attacker_pos = vec(0, 0, 0);
        int timestamp_ms = 0;
        float intensity = 1.0f;
        bool armour_hit = false;
    };
    std::deque<DamageArcEntry> g_damage_arcs;
    constexpr int kMaxDamageArcs = 8;

    struct StreakBanner
    {
        std::string title;
        std::string subtitle;
        ImU32 accent_col = IM_COL32(216, 162, 58, 255);
        int timestamp_ms = 0;
    };
    StreakBanner g_streak_banner;
    bool g_streak_active = false;
    constexpr int kStreakBannerDurationMs = 2100;
    int g_rapid_kills = 0;
    int g_last_kill_ms = -100000;
    int g_life_streak = 0;
    int g_hs_streak = 0;

    // Quick-match / Bot / Classic gamemode state
    int  g_qm_mode_idx   = 0;
    int  g_qm_skill_idx  = 1;
    int  g_qm_bots       = 8;
    int  g_qm_map_idx    = 0;
    int  g_qm_length_min = 15;
    bool g_qm_all_maps   = false;

    int  g_surv_map_idx  = 0;
    int  g_surv_diff_idx = 0;

    int  g_cl_mode_idx   = 0;
    int  g_cl_map_idx    = 0;

    const char *kBotMapsVerified[] = {
        "ac_complex", "ac_desert", "ac_desert2", "ac_desert3", "ac_africa",
        "ac_arabian", "ac_arctic", "ac_arctic2", "ac_arid", "ac_douze",
        "ac_dusk", "ac_edifice", "ac_elevation", "ac_gothic", "ac_industrial",
        "ac_ingress", "ac_lainio", "ac_lotus", "ac_mines", "ac_nocturne",
        "ac_origin", "ac_rampart", "ac_rattrap", "ac_scaffold", "ac_snow",
        "ac_stellar", "ac_sunset", "ac_swamp", "ac_toxic", "ac_venison",
        "ac_wasteland", "ac_werk"
    };

    const char *kAllOfficialMaps[] = {
        "ac_complex", "ac_desert", "ac_desert2", "ac_desert3", "ac_africa",
        "ac_alcove", "ac_aqueous", "ac_arabian", "ac_arctic", "ac_arctic2",
        "ac_arid", "ac_avenue", "ac_coal", "ac_depot", "ac_douze",
        "ac_dusk", "ac_edifice", "ac_elevation", "ac_gothic", "ac_industrial",
        "ac_ingress", "ac_kazemat", "ac_keller", "ac_lainio", "ac_lotus",
        "ac_mines", "ac_nocturne", "ac_origin", "ac_outpost", "ac_power",
        "ac_rampart", "ac_rattrap", "ac_scaffold", "ac_shine", "ac_snow",
        "ac_stellar", "ac_sunset", "ac_swamp", "ac_terros", "ac_toxic",
        "ac_urban", "ac_venison", "ac_wasteland", "ac_werk"
    };

    const char *kFlagMaps[] = {
        "ac_africa", "ac_alcove", "ac_aqueous", "ac_arabian", "ac_arctic2",
        "ac_arid", "ac_avenue", "ac_coal", "ac_depot", "ac_desert3",
        "ac_douze", "ac_dusk", "ac_edifice", "ac_elevation", "ac_gothic",
        "ac_industrial", "ac_ingress", "ac_kazemat", "ac_keller", "ac_lainio",
        "ac_lotus", "ac_mines", "ac_nocturne", "ac_origin", "ac_outpost",
        "ac_power", "ac_rampart", "ac_shine", "ac_stellar", "ac_sunset",
        "ac_swamp", "ac_terros", "ac_urban", "ac_venison", "ac_werk"
    };

    const char *kBotModesLabel[] = {
        "Bot Team Deathmatch",
        "Bot Deathmatch",
        "Bot Team Survivor",
        "Bot One Shot, One Kill",
        "Bot Team One Shot, One Kill",
        "Bot Pistol Frenzy",
        "Bot Last Swiss Standing"
    };
    const int kBotModesId[]   = { 7, 8, 20, 12, 21, 18, 19 };
    const int kBotModesTeam[] = { 1, 0,  1,  0,  1,  0,  0 };
    const char *kBotSkills[] = { "best", "good", "medium", "worse", "bad" };
    const char *kBotSkillLabels[] = { "Best (Pro)", "Good (Default)", "Medium", "Worse", "Bad" };
    const char *kSurvDiffLabels[] = { "Easy", "Intermediate", "Hard", "Impossible" };

    const char *kClassicModesLabel[] = {
        "Team Deathmatch (TDM)",
        "Deathmatch (DM)",
        "Capture the Flag (CTF)",
        "Hunt the Flag (HTF)",
        "Keep the Flag (KTF)",
        "Team Keep the Flag (TKTF)",
        "Team Survivor (TSURV)",
        "Survivor (SURV)",
        "Team Pistol Frenzy (TPF)",
        "Pistol Frenzy (PF)",
        "Team Last Swiss Standing (TLSS)",
        "Last Swiss Standing (LSS)",
        "One Shot, One Kill (OSOK)",
        "Team One Shot, One Kill (TOSOK)",
        "Cooperative Editing (COOP)"
    };
    const int kClassicModesId[] = { 0, 2, 5, 13, 15, 14, 4, 3, 16, 6, 17, 9, 10, 11, 1 };

    const char *curmenu_name()
    {
        return (curmenu && curmenu->name) ? curmenu->name : "";
    }

    bool is_primary_shell_or_builtin(const char *n)
    {
        if(!n || !*n) return false;
        return curmenu == scoremenu ||
               !strcmp(n, "main") ||
               !strcmp(n, "ingamemenu") ||
               !strcmp(n, "In-game") ||
               !strcmp(n, "In-game admin") ||
               !strcmp(n, "Weapons") ||
               !strcmp(n, "Settings") ||
               !strcmp(n, "singleplayer");
    }

    void strip_ac_markup(const char *src, std::string &out, bool keep_tabs = false)
    {
        out.clear();
        if(!src) return;
        for(size_t i = 0; src[i] != '\0'; i++)
        {
            unsigned char ch = (unsigned char)src[i];
            if(ch == '\f' || ch == '\a' || ch == '\v')
            {
                if(src[i + 1] != '\0') i++;
                continue;
            }
            if(ch == 1)
            {
                unsigned char next = (unsigned char)src[i + 1];
                if(next != 0)
                {
                    if(next == '\11') out += "[x]";
                    else if(next == '\10') out += "[ ]";
                    i++;
                }
                continue;
            }
            if(ch == '\t')
            {
                if(keep_tabs) out.push_back('\t');
                else out += "   ";
                continue;
            }
            if(ch == '\r') continue;
            if(ch < 0x20 && ch != '\n') continue;
            out.push_back(char(ch));
        }
        while(!out.empty() && (out.back() == ' ' || out.back() == '\n'))
            out.pop_back();
    }

    bool str_icontains(const char *haystack, const char *needle)
    {
        if(!needle || !*needle) return true;
        if(!haystack || !*haystack) return false;
        size_t nlen = std::strlen(needle);
        for(size_t i = 0; haystack[i] != '\0'; i++)
        {
            size_t j = 0;
            while(j < nlen && haystack[i + j] != '\0' &&
                  std::tolower((unsigned char)haystack[i + j]) == std::tolower((unsigned char)needle[j]))
                j++;
            if(j == nlen) return true;
        }
        return false;
    }

    void ensure_brand_textures()
    {
        if(g_tex_attempted) return;
        g_tex_attempted = true;
        g_tex_menu_bg = textureload("packages/misc/modern_menu_bg.png", 3, false, false);
        g_tex_emblem  = textureload("packages/misc/modern_emblem.png", 3, true, false);
        if(!g_tex_menu_bg || g_tex_menu_bg == notexture)
            clientlogf("ModernUI: packages/misc/modern_menu_bg.png not loaded (using procedural backdrop)");
        if(!g_tex_emblem || g_tex_emblem == notexture)
            clientlogf("ModernUI: packages/misc/modern_emblem.png not loaded");
    }

    ImU32 team_color_u32(int team, bool is_self, float alpha = 1.0f)
    {
        int a = std::clamp(int(alpha * 255.0f), 0, 255);
        if(is_self) return UiTheme::brass_u32(a);
        int tb = team_base(team);
        if(tb == TEAM_CLA)  return UiTheme::cla_u32(a);
        if(tb == TEAM_RVSF) return UiTheme::rvsf_u32(a);
        return UiTheme::text_hi_u32(a);
    }

    ImU32 lerp_col_u32(ImU32 a, ImU32 b, float t)
    {
        t = std::clamp(t, 0.0f, 1.0f);
        int ar = (a >> IM_COL32_R_SHIFT) & 0xFF, ag = (a >> IM_COL32_G_SHIFT) & 0xFF;
        int ab = (a >> IM_COL32_B_SHIFT) & 0xFF, aa = (a >> IM_COL32_A_SHIFT) & 0xFF;
        int br = (b >> IM_COL32_R_SHIFT) & 0xFF, bg = (b >> IM_COL32_G_SHIFT) & 0xFF;
        int bb = (b >> IM_COL32_B_SHIFT) & 0xFF, ba = (b >> IM_COL32_A_SHIFT) & 0xFF;
        return IM_COL32(int(ar + (br - ar) * t),
                        int(ag + (bg - ag) * t),
                        int(ab + (bb - ab) * t),
                        int(aa + (ba - aa) * t));
    }

    // Per-widget smooth animation value stored in ImGui state storage
    float anim_state(ImGuiID id, float target, float speed = 14.0f)
    {
        ImGuiStorage *st = ImGui::GetStateStorage();
        float cur = st->GetFloat(id, target);
        float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.001f, 0.1f);
        float k = 1.0f - std::exp(-speed * dt);
        cur += (target - cur) * k;
        if(std::fabs(target - cur) < 0.002f) cur = target;
        st->SetFloat(id, cur);
        return cur;
    }

    void draw_shadow_text(ImDrawList *dl, ImFont *font, float font_size, ImVec2 pos, ImU32 col, const char *txt, float alpha = 1.0f)
    {
        if(!dl || !font || !txt || !*txt) return;
        int sh_a = std::clamp(int(alpha * 175.0f), 0, 255);
        dl->AddText(font, font_size, ImVec2(pos.x + 1.0f, pos.y + 1.0f), IM_COL32(5, 7, 6, sh_a), txt);
        dl->AddText(font, font_size, pos, col, txt);
    }

    // Subtle edge-faded horizontal scrim (zero hard boxes or borders)
    void draw_edge_scrim(ImDrawList *dl, ImVec2 p0, ImVec2 p1, bool fade_right, int peak_alpha)
    {
        ImU32 c_solid = UiTheme::canvas_u32(peak_alpha);
        ImU32 c_clear = UiTheme::canvas_u32(0);
        if(fade_right)
            dl->AddRectFilledMultiColor(p0, p1, c_solid, c_clear, c_clear, c_solid);
        else
            dl->AddRectFilledMultiColor(p0, p1, c_clear, c_solid, c_solid, c_clear);
    }

    // -------------------------------------------------------------------------
    // Custom Minimalist Widget Primitives (UiWidgets)
    // -------------------------------------------------------------------------
    namespace UiWidgets
    {
        void draw_hairline_fade(ImDrawList *dl, float x0, float x1, float y, int alpha = 160)
        {
            float mid = x0 + (x1 - x0) * 0.65f;
            ImU32 c_hi = UiTheme::hairline_u32(alpha);
            ImU32 c_lo = UiTheme::hairline_u32(0);
            dl->AddRectFilledMultiColor(ImVec2(x0, y), ImVec2(mid, y + 1.0f), c_hi, c_hi, c_hi, c_hi);
            dl->AddRectFilledMultiColor(ImVec2(mid, y), ImVec2(x1, y + 1.0f), c_hi, c_lo, c_lo, c_hi);
        }

        void section_header(const char *label)
        {
            ImGui::Dummy(ImVec2(0.0f, 8.0f * g_ui_scale));
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float avail_w = ImGui::GetContentRegionAvail().x;
            const float fs = 12.0f * g_ui_scale;
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImVec2 sz = g_font_display->CalcTextSizeA(fs, FLT_MAX, 0.0f, label);

            dl->AddRectFilled(ImVec2(p.x, p.y + 2.0f * g_ui_scale),
                              ImVec2(p.x + 2.0f * g_ui_scale, p.y + sz.y - 1.0f * g_ui_scale),
                              UiTheme::brass_u32(220));
            dl->AddText(g_font_display, fs, ImVec2(p.x + 8.0f * g_ui_scale, p.y), UiTheme::text_dim_u32(235), label);
            draw_hairline_fade(dl, p.x, p.x + avail_w, p.y + sz.y + 4.0f * g_ui_scale, 165);
            ImGui::Dummy(ImVec2(avail_w, sz.y + 9.0f * g_ui_scale));
        }

        bool draw_toggle(const char *label, bool *v, const char *hint = nullptr)
        {
            ImGui::PushID(label);
            const float row_w = ImGui::GetContentRegionAvail().x;
            const float row_h = 28.0f * g_ui_scale;
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            ImVec2 p1(p0.x + row_w, p0.y + row_h);

            bool clicked = ImGui::InvisibleButton("##tgl", ImVec2(row_w, row_h));
            if(clicked) *v = !(*v);
            const bool hovered = ImGui::IsItemHovered();

            const ImGuiID id = ImGui::GetItemID();
            const float hover_t = anim_state(id + 1, hovered ? 1.0f : 0.0f, 16.0f);
            const float val_t   = anim_state(id + 2, *v ? 1.0f : 0.0f, 18.0f);

            ImDrawList *dl = ImGui::GetWindowDrawList();
            if(hover_t > 0.01f)
            {
                dl->AddRectFilled(p0, p1, UiTheme::elevated_u32(int(hover_t * 140.0f)), 2.0f);
                dl->AddRectFilled(p0, ImVec2(p0.x + 2.0f * g_ui_scale, p1.y),
                                  UiTheme::brass_u32(int(hover_t * 200.0f)));
            }

            const float lfs = 15.0f * g_ui_scale;
            ImVec2 lsz = g_font_ui->CalcTextSizeA(lfs, FLT_MAX, 0.0f, label);
            ImU32 label_col = lerp_col_u32(UiTheme::text_hi_u32(*v ? 245 : 210), UiTheme::text_hi_u32(255), hover_t);
            dl->AddText(g_font_ui, lfs, ImVec2(p0.x + 10.0f * g_ui_scale, p0.y + (row_h - lsz.y) * 0.5f), label_col, label);

            if(hint && *hint)
            {
                const float hfs = 12.0f * g_ui_scale;
                ImVec2 hsz = g_font_mono->CalcTextSizeA(hfs, FLT_MAX, 0.0f, hint);
                dl->AddText(g_font_mono, hfs,
                            ImVec2(p1.x - 46.0f * g_ui_scale - hsz.x, p0.y + (row_h - hsz.y) * 0.5f),
                            UiTheme::text_dim_u32(190), hint);
            }

            // Minimalist hairline pill switch on right
            const float sw_w = 30.0f * g_ui_scale;
            const float sw_h = 14.0f * g_ui_scale;
            const float sx0 = p1.x - sw_w - 8.0f * g_ui_scale;
            const float sy0 = p0.y + (row_h - sw_h) * 0.5f;
            ImU32 track_bg = lerp_col_u32(UiTheme::surface_u32(220), IM_COL32(46, 37, 20, 235), val_t);
            ImU32 track_bd = lerp_col_u32(UiTheme::hairline_hi_u32(200), UiTheme::brass_u32(230), val_t);
            dl->AddRectFilled(ImVec2(sx0, sy0), ImVec2(sx0 + sw_w, sy0 + sw_h), track_bg, sw_h * 0.5f);
            dl->AddRect(ImVec2(sx0, sy0), ImVec2(sx0 + sw_w, sy0 + sw_h), track_bd, sw_h * 0.5f, 0, 1.0f);

            const float kr = 4.5f * g_ui_scale;
            const float kx = sx0 + (sw_h * 0.5f) + val_t * (sw_w - sw_h);
            const float ky = sy0 + sw_h * 0.5f;
            ImU32 knob_col = lerp_col_u32(UiTheme::text_dim_u32(215), UiTheme::brass_u32(255), val_t);
            dl->AddCircleFilled(ImVec2(kx, ky), kr, knob_col, 16);

            ImGui::PopID();
            return clicked;
        }

        bool draw_toggle_int(const char *label, int *v, const char *hint = nullptr)
        {
            bool b = (*v != 0);
            if(draw_toggle(label, &b, hint))
            {
                *v = b ? 1 : 0;
                return true;
            }
            return false;
        }

        bool draw_toggle_inv(const char *label, int *hide_var, const char *hint = nullptr)
        {
            bool b = (*hide_var == 0);
            if(draw_toggle(label, &b, hint))
            {
                *hide_var = b ? 0 : 1;
                return true;
            }
            return false;
        }

        bool draw_slider_core(const char *label, float &frac, const char *val_str)
        {
            ImGui::PushID(label);
            const float row_w = ImGui::GetContentRegionAvail().x;
            const float row_h = 34.0f * g_ui_scale;
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            ImVec2 p1(p0.x + row_w, p0.y + row_h);

            const float track_w = std::min(220.0f * g_ui_scale, row_w * 0.42f);
            const float val_w   = 64.0f * g_ui_scale;
            const float tx1     = p1.x - val_w - 10.0f * g_ui_scale;
            const float tx0     = tx1 - track_w;
            const float ty      = p0.y + row_h * 0.5f;

            ImGui::InvisibleButton("##sld", ImVec2(row_w, row_h));
            const bool active  = ImGui::IsItemActive();
            const bool hovered = ImGui::IsItemHovered();

            bool dragged = false;
            if(active)
            {
                float mx = ImGui::GetIO().MousePos.x;
                frac = std::clamp((mx - tx0) / std::max(1.0f, track_w), 0.0f, 1.0f);
                dragged = true;
            }

            const ImGuiID id = ImGui::GetItemID();
            const float hover_t = anim_state(id + 1, (hovered || active) ? 1.0f : 0.0f, 16.0f);
            const float cfrac = std::clamp(frac, 0.0f, 1.0f);

            ImDrawList *dl = ImGui::GetWindowDrawList();
            if(hover_t > 0.01f)
            {
                dl->AddRectFilled(p0, p1, UiTheme::elevated_u32(int(hover_t * 130.0f)), 2.0f);
                dl->AddRectFilled(p0, ImVec2(p0.x + 2.0f * g_ui_scale, p1.y),
                                  UiTheme::brass_u32(int(hover_t * 210.0f)));
            }

            const float lfs = 15.0f * g_ui_scale;
            ImVec2 lsz = g_font_ui->CalcTextSizeA(lfs, FLT_MAX, 0.0f, label);
            dl->AddText(g_font_ui, lfs, ImVec2(p0.x + 10.0f * g_ui_scale, p0.y + (row_h - lsz.y) * 0.5f),
                        lerp_col_u32(UiTheme::text_hi_u32(225), UiTheme::text_hi_u32(255), hover_t), label);

            // Razor-thin 2px hairline track
            const float th = 2.0f * g_ui_scale;
            dl->AddRectFilled(ImVec2(tx0, ty - th * 0.5f), ImVec2(tx1, ty + th * 0.5f), UiTheme::hairline_hi_u32(200), 1.0f);
            if(cfrac > 0.0f)
            {
                ImU32 fill_col = lerp_col_u32(UiTheme::sage_u32(235), UiTheme::brass_u32(255), hover_t);
                dl->AddRectFilled(ImVec2(tx0, ty - th * 0.5f), ImVec2(tx0 + track_w * cfrac, ty + th * 0.5f), fill_col, 1.0f);
            }

            const float kx = tx0 + track_w * cfrac;
            const float kr = (4.2f + 1.4f * hover_t) * g_ui_scale;
            dl->AddCircleFilled(ImVec2(kx, ty), kr, lerp_col_u32(UiTheme::text_hi_u32(240), UiTheme::brass_u32(255), hover_t), 16);

            const float vfs = 13.5f * g_ui_scale;
            ImVec2 vsz = g_font_mono->CalcTextSizeA(vfs, FLT_MAX, 0.0f, val_str);
            dl->AddText(g_font_mono, vfs, ImVec2(p1.x - vsz.x - 8.0f * g_ui_scale, p0.y + (row_h - vsz.y) * 0.5f),
                        lerp_col_u32(UiTheme::text_dim_u32(235), UiTheme::brass_u32(255), hover_t), val_str);

            ImGui::PopID();
            return dragged;
        }

        bool draw_slider_float(const char *label, float *v, float v_min, float v_max, const char *fmt = "%.2f")
        {
            float frac = (v_max > v_min) ? std::clamp((*v - v_min) / (v_max - v_min), 0.0f, 1.0f) : 0.0f;
            char vbuf[32];
            std::snprintf(vbuf, sizeof(vbuf), fmt, *v);
            if(draw_slider_core(label, frac, vbuf) && v_max > v_min)
            {
                float nv = v_min + frac * (v_max - v_min);
                if(std::fabs(nv - *v) > 1e-5f) { *v = nv; return true; }
            }
            return false;
        }

        bool draw_slider_int(const char *label, int *v, int v_min, int v_max, const char *fmt = "%d")
        {
            float frac = (v_max > v_min) ? std::clamp(float(*v - v_min) / float(v_max - v_min), 0.0f, 1.0f) : 0.0f;
            char vbuf[32];
            std::snprintf(vbuf, sizeof(vbuf), fmt, *v);
            if(draw_slider_core(label, frac, vbuf) && v_max > v_min)
            {
                int nv = std::clamp(v_min + int(std::round(frac * float(v_max - v_min))), v_min, v_max);
                if(nv != *v) { *v = nv; return true; }
            }
            return false;
        }

        bool draw_segmented(const char *label, int *v, const char *const *items, int count)
        {
            if(count <= 0) return false;
            ImGui::PushID(label ? label : "##seg");
            const float row_w = ImGui::GetContentRegionAvail().x;
            const float seg_h = 28.0f * g_ui_scale;
            ImVec2 p0 = ImGui::GetCursorScreenPos();

            float seg_x0 = p0.x;
            float seg_w  = row_w;
            if(label && *label)
            {
                const float lfs = 15.0f * g_ui_scale;
                ImVec2 lsz = g_font_ui->CalcTextSizeA(lfs, FLT_MAX, 0.0f, label);
                ImGui::GetWindowDrawList()->AddText(g_font_ui, lfs,
                                                    ImVec2(p0.x + 10.0f * g_ui_scale, p0.y + (seg_h - lsz.y) * 0.5f),
                                                    UiTheme::text_hi_u32(235), label);
                seg_w  = std::min(row_w * 0.56f, float(count) * 140.0f * g_ui_scale);
                seg_x0 = p0.x + row_w - seg_w - 4.0f * g_ui_scale;
            }

            ImDrawList *dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(ImVec2(seg_x0, p0.y), ImVec2(seg_x0 + seg_w, p0.y + seg_h), UiTheme::surface_u32(220), 2.0f);
            dl->AddRect(ImVec2(seg_x0, p0.y), ImVec2(seg_x0 + seg_w, p0.y + seg_h), UiTheme::hairline_u32(180), 2.0f);

            const float cell_w = seg_w / float(count);
            bool changed = false;
            for(int i = 0; i < count; i++)
            {
                ImVec2 cp0(seg_x0 + float(i) * cell_w, p0.y);
                ImVec2 cp1(cp0.x + cell_w, p0.y + seg_h);
                ImGui::SetCursorScreenPos(cp0);
                ImGui::PushID(i);
                bool clk = ImGui::InvisibleButton("##sbtn", ImVec2(cell_w, seg_h));
                bool hov = ImGui::IsItemHovered();
                if(clk && *v != i) { *v = i; changed = true; }

                const bool act = (*v == i);
                if(act)
                {
                    dl->AddRectFilled(ImVec2(cp0.x + 1.0f, cp0.y + 1.0f), ImVec2(cp1.x - 1.0f, cp1.y - 1.0f),
                                      IM_COL32(48, 39, 22, 215), 1.5f);
                    dl->AddRectFilled(ImVec2(cp0.x + 2.0f, cp1.y - 2.0f * g_ui_scale), ImVec2(cp1.x - 2.0f, cp1.y),
                                      UiTheme::brass_u32(245));
                }
                else if(hov)
                {
                    dl->AddRectFilled(ImVec2(cp0.x + 1.0f, cp0.y + 1.0f), ImVec2(cp1.x - 1.0f, cp1.y - 1.0f),
                                      UiTheme::elevated_u32(160), 1.5f);
                }
                if(i > 0)
                    dl->AddLine(ImVec2(cp0.x, cp0.y + 4.0f), ImVec2(cp0.x, cp1.y - 4.0f), UiTheme::hairline_u32(140), 1.0f);

                const float fs = 13.0f * g_ui_scale;
                ImVec2 tsz = g_font_ui->CalcTextSizeA(fs, FLT_MAX, 0.0f, items[i]);
                ImU32 fg = act ? UiTheme::brass_u32(255) : (hov ? UiTheme::text_hi_u32(245) : UiTheme::text_dim_u32(225));
                dl->AddText(g_font_ui, fs, ImVec2(cp0.x + (cell_w - tsz.x) * 0.5f, cp0.y + (seg_h - tsz.y) * 0.5f), fg, items[i]);
                ImGui::PopID();
            }

            ImGui::SetCursorScreenPos(p0);
            ImGui::Dummy(ImVec2(row_w, seg_h));
            ImGui::PopID();
            return changed;
        }

        bool draw_selector(const char *label, int *v, const char *const *items, int count)
        {
            if(count <= 0) return false;
            *v = std::clamp(*v, 0, count - 1);
            ImGui::PushID(label);
            const float row_w = ImGui::GetContentRegionAvail().x;
            const float row_h = 32.0f * g_ui_scale;
            ImVec2 p0 = ImGui::GetCursorScreenPos();

            const float box_w  = std::min(340.0f * g_ui_scale, row_w * 0.58f);
            const float box_x0 = p0.x + row_w - box_w - 4.0f * g_ui_scale;

            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float lfs = 15.0f * g_ui_scale;
            ImVec2 lsz = g_font_ui->CalcTextSizeA(lfs, FLT_MAX, 0.0f, label);
            dl->AddText(g_font_ui, lfs, ImVec2(p0.x + 10.0f * g_ui_scale, p0.y + (row_h - lsz.y) * 0.5f),
                        UiTheme::text_hi_u32(235), label);

            ImGui::SetCursorScreenPos(ImVec2(box_x0, p0.y));
            bool open_click = ImGui::InvisibleButton("##selbox", ImVec2(box_w, row_h));
            bool hovered = ImGui::IsItemHovered();
            const bool popup_open = ImGui::IsPopupOpen("##selpop");

            ImU32 bg = (hovered || popup_open) ? UiTheme::elevated_u32(230) : UiTheme::surface_u32(210);
            ImU32 bd = (hovered || popup_open) ? UiTheme::brass_u32(205) : UiTheme::hairline_u32(180);
            dl->AddRectFilled(ImVec2(box_x0, p0.y), ImVec2(box_x0 + box_w, p0.y + row_h), bg, 2.0f);
            dl->AddRect(ImVec2(box_x0, p0.y), ImVec2(box_x0 + box_w, p0.y + row_h), bd, 2.0f);

            const float vfs = 14.0f * g_ui_scale;
            ImVec2 vsz = g_font_ui->CalcTextSizeA(vfs, FLT_MAX, 0.0f, items[*v]);
            dl->AddText(g_font_ui, vfs, ImVec2(box_x0 + 10.0f * g_ui_scale, p0.y + (row_h - vsz.y) * 0.5f),
                        UiTheme::text_hi_u32(245), items[*v]);

            // Minimalist chevron indicator
            const float cx = box_x0 + box_w - 16.0f * g_ui_scale;
            const float cy = p0.y + row_h * 0.5f;
            const float cr = 4.0f * g_ui_scale;
            ImU32 chev_col = (hovered || popup_open) ? UiTheme::brass_u32(240) : UiTheme::text_dim_u32(210);
            dl->AddTriangleFilled(ImVec2(cx - cr, cy - cr * 0.45f),
                                  ImVec2(cx + cr, cy - cr * 0.45f),
                                  ImVec2(cx, cy + cr * 0.65f), chev_col);

            if(open_click) ImGui::OpenPopup("##selpop");

            bool changed = false;
            ImGui::SetNextWindowPos(ImVec2(box_x0, p0.y + row_h + 2.0f * g_ui_scale), ImGuiCond_Always);
            ImGui::SetNextWindowSizeConstraints(ImVec2(box_w, 0.0f), ImVec2(box_w, 280.0f * g_ui_scale));
            ImGui::PushStyleColor(ImGuiCol_PopupBg, UiTheme::bg_canvas(0.98f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.22f, 0.27f, 0.24f, 0.85f));
            if(ImGui::BeginPopup("##selpop"))
            {
                for(int i = 0; i < count; i++)
                {
                    ImGui::PushID(i);
                    const float ih = 26.0f * g_ui_scale;
                    const float iw = ImGui::GetContentRegionAvail().x;
                    ImVec2 ip0 = ImGui::GetCursorScreenPos();
                    bool pick = ImGui::InvisibleButton("##opt", ImVec2(iw, ih));
                    bool ihov = ImGui::IsItemHovered();
                    ImDrawList *pdl = ImGui::GetWindowDrawList();
                    const bool is_cur = (i == *v);
                    if(is_cur || ihov)
                    {
                        pdl->AddRectFilled(ip0, ImVec2(ip0.x + iw, ip0.y + ih),
                                           is_cur ? IM_COL32(48, 39, 22, 200) : UiTheme::elevated_u32(210), 1.5f);
                        pdl->AddRectFilled(ip0, ImVec2(ip0.x + 2.0f * g_ui_scale, ip0.y + ih), UiTheme::brass_u32(245));
                    }
                    ImVec2 itsz = g_font_ui->CalcTextSizeA(vfs, FLT_MAX, 0.0f, items[i]);
                    pdl->AddText(g_font_ui, vfs, ImVec2(ip0.x + 10.0f * g_ui_scale, ip0.y + (ih - itsz.y) * 0.5f),
                                 is_cur ? UiTheme::brass_u32(255) : UiTheme::text_hi_u32(240), items[i]);
                    if(pick)
                    {
                        *v = i;
                        changed = true;
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::PopID();
                }
                ImGui::EndPopup();
            }
            ImGui::PopStyleColor(2);

            ImGui::SetCursorScreenPos(p0);
            ImGui::Dummy(ImVec2(row_w, row_h));
            ImGui::PopID();
            return changed;
        }

        bool draw_action_button(const char *label, float width = 0.0f, bool primary = false)
        {
            ImGui::PushID(label);
            const float fs = 14.0f * g_ui_scale;
            ImVec2 tsz = g_font_display->CalcTextSizeA(fs, FLT_MAX, 0.0f, label);
            const float bw = (width > 0.0f) ? width : (tsz.x + 28.0f * g_ui_scale);
            const float bh = 30.0f * g_ui_scale;
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            ImVec2 p1(p0.x + bw, p0.y + bh);

            bool clicked = ImGui::InvisibleButton("##actbtn", ImVec2(bw, bh));
            bool hovered = ImGui::IsItemHovered();
            bool held    = ImGui::IsItemActive();

            const float hov_t = anim_state(ImGui::GetItemID(), (hovered || held) ? 1.0f : 0.0f, 18.0f);
            ImDrawList *dl = ImGui::GetWindowDrawList();

            ImU32 bg = primary
                ? lerp_col_u32(IM_COL32(46, 36, 18, 225), IM_COL32(216, 162, 58, 235), held ? 1.0f : hov_t * 0.85f)
                : lerp_col_u32(UiTheme::surface_u32(220), UiTheme::elevated_u32(245), hov_t);
            ImU32 bd = primary
                ? UiTheme::brass_u32(int(190.0f + 65.0f * hov_t))
                : lerp_col_u32(UiTheme::hairline_hi_u32(180), UiTheme::brass_u32(210), hov_t);
            ImU32 fg = primary
                ? lerp_col_u32(UiTheme::brass_u32(255), UiTheme::canvas_u32(255), held ? 1.0f : hov_t * 0.85f)
                : lerp_col_u32(UiTheme::text_hi_u32(230), UiTheme::text_hi_u32(255), hov_t);

            dl->AddRectFilled(p0, p1, bg, 2.0f);
            dl->AddRect(p0, p1, bd, 2.0f, 0, 1.0f);
            dl->AddText(g_font_display, fs, ImVec2(p0.x + (bw - tsz.x) * 0.5f, p0.y + (bh - tsz.y) * 0.5f), fg, label);
            ImGui::PopID();
            return clicked;
        }

        bool draw_nav_button(const char *id, const char *label, const char *hint, bool active, bool primary_cta = false)
        {
            ImGui::PushID(id);
            const float item_w = ImGui::GetContentRegionAvail().x;
            const float item_h = (primary_cta ? 34.0f : 29.0f) * g_ui_scale;
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            ImVec2 p1(p0.x + item_w, p0.y + item_h);

            bool clicked = ImGui::InvisibleButton("##navbtn", ImVec2(item_w, item_h));
            bool hovered = ImGui::IsItemHovered();

            const ImGuiID wid = ImGui::GetItemID();
            const float hov_t = anim_state(wid + 1, (hovered || active) ? 1.0f : 0.0f, 16.0f);

            ImDrawList *dl = ImGui::GetWindowDrawList();
            if(hov_t > 0.01f || primary_cta)
            {
                int wash_a = active ? 155 : int(hov_t * 115.0f + (primary_cta ? 45.0f : 0.0f));
                dl->AddRectFilledMultiColor(p0, p1,
                                            UiTheme::elevated_u32(wash_a), UiTheme::elevated_u32(0),
                                            UiTheme::elevated_u32(0),      UiTheme::elevated_u32(wash_a));
                float bar_t = active ? 1.0f : (primary_cta ? std::max(0.45f, hov_t) : hov_t);
                if(bar_t > 0.01f)
                {
                    float inset = (1.0f - bar_t) * (item_h * 0.32f);
                    dl->AddRectFilled(ImVec2(p0.x, p0.y + inset),
                                      ImVec2(p0.x + 2.0f * g_ui_scale, p1.y - inset),
                                      UiTheme::brass_u32(int(bar_t * 245.0f)));
                }
            }

            const float fs = (primary_cta ? 17.5f : 15.5f) * g_ui_scale;
            ImU32 fg = active ? UiTheme::brass_u32(255)
                              : lerp_col_u32(UiTheme::text_hi_u32(primary_cta ? 250 : 210), UiTheme::text_hi_u32(255), hov_t);
            ImVec2 tsz = g_font_display->CalcTextSizeA(fs, FLT_MAX, 0.0f, label);
            float tx = p0.x + (10.0f + 5.0f * hov_t) * g_ui_scale;
            draw_shadow_text(dl, g_font_display, fs, ImVec2(tx, p0.y + (item_h - tsz.y) * 0.5f), fg, label);

            if(hint && *hint)
            {
                const float hfs = 11.5f * g_ui_scale;
                ImVec2 hsz = g_font_mono->CalcTextSizeA(hfs, FLT_MAX, 0.0f, hint);
                dl->AddText(g_font_mono, hfs,
                            ImVec2(p1.x - hsz.x - 8.0f * g_ui_scale, p0.y + (item_h - hsz.y) * 0.5f),
                            lerp_col_u32(UiTheme::text_dim_u32(150), UiTheme::brass_u32(225), hov_t), hint);
            }
            ImGui::PopID();
            return clicked;
        }

        void draw_tab_bar(const char *id, const char *const *tabs, int count, int *selected)
        {
            ImGui::PushID(id);
            const float avail_w = ImGui::GetContentRegionAvail().x;
            const float bar_h   = 30.0f * g_ui_scale;
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            ImDrawList *dl = ImGui::GetWindowDrawList();

            const float fs = 14.0f * g_ui_scale;
            float cx = p0.x;
            for(int i = 0; i < count; i++)
            {
                ImVec2 tsz = g_font_display->CalcTextSizeA(fs, FLT_MAX, 0.0f, tabs[i]);
                float tw = tsz.x + 22.0f * g_ui_scale;
                ImVec2 tp0(cx, p0.y);
                ImVec2 tp1(cx + tw, p0.y + bar_h);
                ImGui::SetCursorScreenPos(tp0);
                ImGui::PushID(i);
                bool clk = ImGui::InvisibleButton("##tab", ImVec2(tw, bar_h));
                bool hov = ImGui::IsItemHovered();
                if(clk) *selected = i;

                const bool act = (*selected == i);
                const float sel_t = anim_state(ImGui::GetItemID(), act ? 1.0f : 0.0f, 18.0f);
                ImU32 fg = act ? UiTheme::brass_u32(255) : (hov ? UiTheme::text_hi_u32(245) : UiTheme::text_dim_u32(215));
                dl->AddText(g_font_display, fs, ImVec2(tp0.x + 11.0f * g_ui_scale, tp0.y + (bar_h - tsz.y) * 0.5f - 2.0f), fg, tabs[i]);
                if(sel_t > 0.02f)
                {
                    float uw = tw * sel_t;
                    float ux0 = tp0.x + (tw - uw) * 0.5f;
                    dl->AddRectFilled(ImVec2(ux0, tp1.y - 2.0f * g_ui_scale), ImVec2(ux0 + uw, tp1.y), UiTheme::brass_u32(255));
                }
                ImGui::PopID();
                cx += tw + 4.0f * g_ui_scale;
            }
            dl->AddLine(ImVec2(p0.x, p0.y + bar_h), ImVec2(p0.x + avail_w, p0.y + bar_h), UiTheme::hairline_u32(180), 1.0f);
            ImGui::SetCursorScreenPos(p0);
            ImGui::Dummy(ImVec2(avail_w, bar_h + 6.0f * g_ui_scale));
            ImGui::PopID();
        }

        bool draw_collapsible(const char *label, bool default_open = false)
        {
            ImGui::PushID(label);
            ImGuiStorage *st = ImGui::GetStateStorage();
            ImGuiID key = ImGui::GetID("##open");
            bool open = st->GetBool(key, default_open);

            const float row_w = ImGui::GetContentRegionAvail().x;
            const float row_h = 28.0f * g_ui_scale;
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            ImVec2 p1(p0.x + row_w, p0.y + row_h);

            if(ImGui::InvisibleButton("##colhdr", ImVec2(row_w, row_h)))
            {
                open = !open;
                st->SetBool(key, open);
            }
            bool hovered = ImGui::IsItemHovered();
            ImDrawList *dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(p0, p1, UiTheme::surface_u32(hovered ? 210 : 150), 2.0f);
            dl->AddLine(ImVec2(p0.x, p1.y - 1.0f), ImVec2(p1.x, p1.y - 1.0f),
                        open ? UiTheme::brass_u32(140) : UiTheme::hairline_u32(155), 1.0f);

            const float cx = p0.x + 12.0f * g_ui_scale;
            const float cy = p0.y + row_h * 0.5f;
            const float r  = 3.5f * g_ui_scale;
            ImU32 chev = open ? UiTheme::brass_u32(240) : UiTheme::text_dim_u32(215);
            if(open)
                dl->AddTriangleFilled(ImVec2(cx - r, cy - r * 0.45f), ImVec2(cx + r, cy - r * 0.45f), ImVec2(cx, cy + r * 0.65f), chev);
            else
                dl->AddTriangleFilled(ImVec2(cx - r * 0.45f, cy - r), ImVec2(cx + r * 0.65f, cy), ImVec2(cx - r * 0.45f, cy + r), chev);

            const float fs = 13.5f * g_ui_scale;
            ImVec2 tsz = g_font_display->CalcTextSizeA(fs, FLT_MAX, 0.0f, label);
            dl->AddText(g_font_display, fs, ImVec2(p0.x + 24.0f * g_ui_scale, p0.y + (row_h - tsz.y) * 0.5f),
                        open ? UiTheme::brass_u32(250) : (hovered ? UiTheme::text_hi_u32(245) : UiTheme::text_dim_u32(230)), label);

            ImGui::PopID();
            return open;
        }

        void draw_keyvalue_row(const char *label, const char *value, bool highlight = false)
        {
            const float row_w = ImGui::GetContentRegionAvail().x;
            const float row_h = 21.0f * g_ui_scale;
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            ImDrawList *dl = ImGui::GetWindowDrawList();

            const float lfs = 13.5f * g_ui_scale;
            const float vfs = 13.0f * g_ui_scale;
            ImVec2 lsz = g_font_ui->CalcTextSizeA(lfs, FLT_MAX, 0.0f, label);
            ImVec2 vsz = g_font_mono->CalcTextSizeA(vfs, FLT_MAX, 0.0f, value);
            dl->AddText(g_font_ui, lfs, ImVec2(p0.x + 6.0f * g_ui_scale, p0.y + (row_h - lsz.y) * 0.5f),
                        highlight ? UiTheme::text_hi_u32(250) : UiTheme::text_dim_u32(225), label);
            dl->AddText(g_font_mono, vfs, ImVec2(p0.x + row_w - vsz.x - 6.0f * g_ui_scale, p0.y + (row_h - vsz.y) * 0.5f),
                        highlight ? UiTheme::brass_u32(255) : UiTheme::text_hi_u32(240), value);
            dl->AddLine(ImVec2(p0.x, p0.y + row_h), ImVec2(p0.x + row_w, p0.y + row_h), UiTheme::hairline_u32(75), 1.0f);
            ImGui::Dummy(ImVec2(row_w, row_h));
        }

        void draw_frametime_sparkline(const char *id, const float *values, int count, float height, float max_ref_ms)
        {
            ImGui::PushID(id);
            const float avail_w = ImGui::GetContentRegionAvail().x;
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            ImVec2 p1(p0.x + avail_w, p0.y + height);
            ImDrawList *dl = ImGui::GetWindowDrawList();

            dl->AddRectFilled(p0, p1, UiTheme::canvas_u32(215), 2.0f);
            dl->AddRect(p0, p1, UiTheme::hairline_u32(160), 2.0f);

            const float ceiling = std::max(max_ref_ms, 16.7f);
            // Subtle 60Hz (16.67ms) reference hairline
            const float y60 = p1.y - std::clamp(16.67f / ceiling, 0.0f, 1.0f) * (height - 8.0f * g_ui_scale) - 4.0f * g_ui_scale;
            dl->AddLine(ImVec2(p0.x + 2.0f, y60), ImVec2(p1.x - 2.0f, y60), UiTheme::sage_u32(70), 1.0f);

            if(values && count >= 2)
            {
                const float pad_x = 4.0f * g_ui_scale;
                const float pad_y = 4.0f * g_ui_scale;
                const float gw = avail_w - pad_x * 2.0f;
                const float gh = height - pad_y * 2.0f;
                ImVec2 prev;
                for(int i = 0; i < count; i++)
                {
                    float u = float(i) / float(count - 1);
                    float v = std::clamp(values[i] / ceiling, 0.0f, 1.0f);
                    ImVec2 pt(p0.x + pad_x + u * gw, p1.y - pad_y - v * gh);
                    if(i > 0)
                    {
                        bool spike = (values[i] > 22.0f || values[i - 1] > 22.0f);
                        ImU32 lc = spike ? UiTheme::hp_crit_u32(235) : UiTheme::brass_u32(230);
                        dl->AddLine(prev, pt, lc, 1.4f * g_ui_scale);
                    }
                    prev = pt;
                }
            }

            char rbuf[24];
            std::snprintf(rbuf, sizeof(rbuf), "0..%.0fms", ceiling);
            const float rfs = 10.5f * g_ui_scale;
            ImVec2 rsz = g_font_mono->CalcTextSizeA(rfs, FLT_MAX, 0.0f, rbuf);
            dl->AddText(g_font_mono, rfs, ImVec2(p1.x - rsz.x - 6.0f * g_ui_scale, p0.y + 3.0f * g_ui_scale),
                        UiTheme::text_dim_u32(170), rbuf);

            ImGui::Dummy(ImVec2(avail_w, height));
            ImGui::PopID();
        }
    }

    // -------------------------------------------------------------------------
    // HUD Modules (Frameless Tactical Minimalism)
    // -------------------------------------------------------------------------
    void render_match_header(ImDrawList *dl, float w, float h)
    {
        (void)h;
        if(!modernheader || editmode || showmap) return;

        const float cx = w * 0.5f;
        const float y0 = 14.0f * g_ui_scale;
        const float bar_h = 26.0f * g_ui_scale;

        char time_buf[16] = "";
        if(lastgametimeupdate != 0 && gametimedisplay)
        {
            int cssec = (gametimecurrent + (lastmillis - lastgametimeupdate)) / 1000;
            if(cssec < 0) cssec = 0;
            int gtsec = cssec % 60;
            int gtmin = cssec / 60;
            if(gametimedisplay == 1)
            {
                int gtmax = gametimemaximum / 60000;
                gtmin = gtmax - gtmin;
                if(gtsec != 0) { gtmin -= 1; gtsec = 60 - gtsec; }
                if(gtmin < 0) { gtmin = 0; gtsec = 0; }
            }
            std::snprintf(time_buf, sizeof(time_buf), "%02d:%02d", gtmin, gtsec);
        }

        if(m_teammode || m_flags_)
        {
            int scores[4] = {};
            calcteamscores(scores);
            const int off = m_flags_ ? 0 : 2;
            const int my_team = player1 ? team_base(player1->team) : TEAM_SPECT;

            const float mid_w  = time_buf[0] ? (62.0f * g_ui_scale) : (26.0f * g_ui_scale);
            const float side_w = 78.0f * g_ui_scale;
            const float total_w = side_w * 2.0f + mid_w;
            const float x0 = cx - total_w * 0.5f;
            const float x1 = cx + total_w * 0.5f;

            // Single ultra-compact translucent match pill
            dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y0 + bar_h), UiTheme::canvas_u32(190), 2.0f);
            dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y0 + bar_h), UiTheme::hairline_u32(150), 2.0f);

            // Slim 2px team accent ticks on outer edges
            dl->AddRectFilled(ImVec2(x0, y0 + 2.0f), ImVec2(x0 + 2.0f * g_ui_scale, y0 + bar_h - 2.0f), UiTheme::cla_u32(235));
            dl->AddRectFilled(ImVec2(x1 - 2.0f * g_ui_scale, y0 + 2.0f), ImVec2(x1, y0 + bar_h - 2.0f), UiTheme::rvsf_u32(235));

            if(my_team == TEAM_CLA)
                dl->AddLine(ImVec2(x0 + 4.0f, y0 + bar_h), ImVec2(x0 + side_w - 2.0f, y0 + bar_h), UiTheme::cla_u32(220), 1.5f);
            else if(my_team == TEAM_RVSF)
                dl->AddLine(ImVec2(x1 - side_w + 2.0f, y0 + bar_h), ImVec2(x1 - 4.0f, y0 + bar_h), UiTheme::rvsf_u32(220), 1.5f);

            const char *mid_txt = time_buf[0] ? time_buf : "VS";
            const float mfs = time_buf[0] ? (13.5f * g_ui_scale) : (11.5f * g_ui_scale);
            ImFont *mfont = time_buf[0] ? g_font_mono : g_font_display;
            ImVec2 msz = mfont->CalcTextSizeA(mfs, FLT_MAX, 0.0f, mid_txt);
            draw_shadow_text(dl, mfont, mfs, ImVec2(cx - msz.x * 0.5f, y0 + (bar_h - msz.y) * 0.5f),
                             time_buf[0] ? UiTheme::text_hi_u32(245) : UiTheme::text_dim_u32(210), mid_txt);

            // Hairline vertical dividers around clock
            dl->AddLine(ImVec2(cx - mid_w * 0.5f, y0 + 5.0f), ImVec2(cx - mid_w * 0.5f, y0 + bar_h - 5.0f), UiTheme::hairline_u32(150), 1.0f);
            dl->AddLine(ImVec2(cx + mid_w * 0.5f, y0 + 5.0f), ImVec2(cx + mid_w * 0.5f, y0 + bar_h - 5.0f), UiTheme::hairline_u32(150), 1.0f);

            char cla_buf[16], rvsf_buf[16];
            std::snprintf(cla_buf, sizeof(cla_buf), "CLA %d", scores[off + 0]);
            std::snprintf(rvsf_buf, sizeof(rvsf_buf), "%d RVSF", scores[off + 1]);
            const float sfs = 13.5f * g_ui_scale;
            ImVec2 csz = g_font_mono->CalcTextSizeA(sfs, FLT_MAX, 0.0f, cla_buf);
            ImVec2 rsz = g_font_mono->CalcTextSizeA(sfs, FLT_MAX, 0.0f, rvsf_buf);
            draw_shadow_text(dl, g_font_mono, sfs,
                             ImVec2(x0 + (side_w - csz.x) * 0.5f + 2.0f * g_ui_scale, y0 + (bar_h - csz.y) * 0.5f),
                             UiTheme::text_hi_u32(245), cla_buf);
            draw_shadow_text(dl, g_font_mono, sfs,
                             ImVec2(x1 - side_w + (side_w - rsz.x) * 0.5f - 2.0f * g_ui_scale, y0 + (bar_h - rsz.y) * 0.5f),
                             UiTheme::text_hi_u32(245), rvsf_buf);

            if(m_flags_)
            {
                float pulse = 0.55f + 0.45f * std::sin(float(totalmillis) * 0.012f);
                auto flag_dot = [&](int idx, float fx) {
                    int st = flaginfos[idx].state;
                    ImU32 fcol = (st == CTFF_INBASE) ? (idx == 0 ? UiTheme::cla_u32(235) : UiTheme::rvsf_u32(235)) :
                                 (st == CTFF_STOLEN) ? UiTheme::brass_u32(int(pulse * 255.0f)) :
                                                       UiTheme::text_dim_u32(170);
                    float fy = y0 + bar_h * 0.5f;
                    if(st == CTFF_DROPPED) dl->AddCircle(ImVec2(fx, fy), 2.5f * g_ui_scale, fcol, 10, 1.2f);
                    else dl->AddCircleFilled(ImVec2(fx, fy), 2.5f * g_ui_scale, fcol, 10);
                };
                flag_dot(0, x0 + 9.0f * g_ui_scale);
                flag_dot(1, x1 - 9.0f * g_ui_scale);
            }
        }
        else
        {
            char ffa_buf[48];
            int frags = player1 ? player1->frags : 0;
            if(time_buf[0]) std::snprintf(ffa_buf, sizeof(ffa_buf), "%s  ·  %d KILLS", time_buf, frags);
            else            std::snprintf(ffa_buf, sizeof(ffa_buf), "%d KILLS", frags);

            const float fs = 13.5f * g_ui_scale;
            ImVec2 sz = g_font_mono->CalcTextSizeA(fs, FLT_MAX, 0.0f, ffa_buf);
            const float pw = sz.x + 24.0f * g_ui_scale;
            const float x0 = cx - pw * 0.5f;
            dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + pw, y0 + bar_h), UiTheme::canvas_u32(185), 2.0f);
            dl->AddRect(ImVec2(x0, y0), ImVec2(x0 + pw, y0 + bar_h), UiTheme::hairline_u32(145), 2.0f);
            draw_shadow_text(dl, g_font_mono, fs, ImVec2(cx - sz.x * 0.5f, y0 + (bar_h - sz.y) * 0.5f),
                             UiTheme::text_hi_u32(245), ffa_buf);
        }
    }

    void render_killfeed(ImDrawList *dl, float w, float h)
    {
        (void)h;
        if(!modernkillfeed || g_killfeed.empty() || editmode || showmap) return;

        while(!g_killfeed.empty() && totalmillis - g_killfeed.front().timestamp_ms > kKillFeedDurationMs)
            g_killfeed.pop_front();

        const float fs      = 13.5f * g_ui_scale;
        const float wfs     = 11.5f * g_ui_scale;
        const float row_h   = 21.0f * g_ui_scale;
        const float right_x = w - 24.0f * g_ui_scale;
        float y = 20.0f * g_ui_scale; // Top-right is clear (UAV radar lives at top-left)

        for(int i = int(g_killfeed.size()) - 1; i >= 0; i--)
        {
            const KillFeedEntry &e = g_killfeed[i];
            int age = totalmillis - e.timestamp_ms;
            if(age < 0 || age > kKillFeedDurationMs) continue;

            float alpha = 1.0f;
            if(age > kKillFeedDurationMs - 900)
                alpha = float(kKillFeedDurationMs - age) / 900.0f;
            float slide_in = std::min(1.0f, float(age) / 140.0f);
            float slide_off = (1.0f - slide_in) * 20.0f * g_ui_scale;

            char mid[48];
            if(e.suicide)       std::snprintf(mid, sizeof(mid), "SELF");
            else if(e.headshot) std::snprintf(mid, sizeof(mid), "%s  HS", e.weapon.c_str());
            else                std::snprintf(mid, sizeof(mid), "%s", e.weapon.c_str());

            ImVec2 sa = e.suicide ? ImVec2(0, 0) : g_font_display->CalcTextSizeA(fs, FLT_MAX, 0.0f, e.actor.c_str());
            ImVec2 sm = g_font_mono->CalcTextSizeA(wfs, FLT_MAX, 0.0f, mid);
            ImVec2 sv = g_font_display->CalcTextSizeA(fs, FLT_MAX, 0.0f, e.victim.c_str());

            const float pad_x = 8.0f * g_ui_scale;
            const float gap   = 8.0f * g_ui_scale;
            const float total_w = pad_x * 2.0f + sv.x + gap + sm.x + (e.suicide ? 0.0f : (gap + sa.x));
            const float x0 = right_x - total_w + slide_off;

            // Frameless soft edge-faded scrim with subtle brass right-edge tick when self is involved
            const bool involves_self = e.actor_is_self || e.victim_is_self;
            draw_edge_scrim(dl, ImVec2(x0 - 16.0f * g_ui_scale, y), ImVec2(right_x + slide_off, y + row_h),
                            false, int(alpha * (involves_self ? 145.0f : 95.0f)));
            if(involves_self)
            {
                dl->AddRectFilled(ImVec2(right_x + slide_off - 2.0f * g_ui_scale, y + 3.0f),
                                  ImVec2(right_x + slide_off, y + row_h - 3.0f),
                                  UiTheme::brass_u32(int(alpha * 235.0f)));
            }

            float tx = x0 + pad_x;
            float ty = y + (row_h - sv.y) * 0.5f;
            float wty = y + (row_h - sm.y) * 0.5f;
            if(!e.suicide)
            {
                draw_shadow_text(dl, g_font_display, fs, ImVec2(tx, ty),
                                 team_color_u32(e.actor_team, e.actor_is_self, alpha), e.actor.c_str(), alpha);
                tx += sa.x + gap;
            }
            ImU32 mid_col = e.headshot ? UiTheme::brass_u32(int(alpha * 255.0f)) : UiTheme::text_dim_u32(int(alpha * 225.0f));
            draw_shadow_text(dl, g_font_mono, wfs, ImVec2(tx, wty), mid_col, mid, alpha);
            tx += sm.x + gap;
            draw_shadow_text(dl, g_font_display, fs, ImVec2(tx, ty),
                             team_color_u32(e.victim_team, e.victim_is_self, alpha), e.victim.c_str(), alpha);

            y += row_h + 3.0f * g_ui_scale;
        }
    }

    void render_score_popups(ImDrawList *dl, float w, float h)
    {
        if(g_score_popups.empty() || editmode || showmap) return;
        while(!g_score_popups.empty() && totalmillis - g_score_popups.front().timestamp_ms > kScorePopupDurationMs)
            g_score_popups.pop_front();

        const float cx = w * 0.5f;
        const float cy = h * 0.5f;
        float stack_y = 0.0f;
        for(int i = int(g_score_popups.size()) - 1; i >= 0; i--)
        {
            const ScorePopup &sp = g_score_popups[i];
            int age = totalmillis - sp.timestamp_ms;
            if(age < 0) continue;
            float t = std::clamp(float(age) / float(kScorePopupDurationMs), 0.0f, 1.0f);
            float alpha = (t > 0.68f) ? (1.0f - (t - 0.68f) / 0.32f) : std::min(1.0f, t / 0.10f);
            float rise  = t * 22.0f * g_ui_scale;

            float fs = 19.0f * g_ui_scale;
            ImU32 pcol = sp.headshot ? UiTheme::brass_u32(int(alpha * 255.0f))
                                     : UiTheme::text_hi_u32(int(alpha * 245.0f));
            ImVec2 pos(cx + 32.0f * g_ui_scale, cy - 16.0f * g_ui_scale - rise - stack_y);
            draw_shadow_text(dl, g_font_mono, fs, pos, pcol, sp.points.c_str(), alpha);

            if(!sp.subtitle.empty())
            {
                float sfs = 11.5f * g_ui_scale;
                ImVec2 psz = g_font_mono->CalcTextSizeA(fs, FLT_MAX, 0.0f, sp.points.c_str());
                draw_shadow_text(dl, g_font_display, sfs,
                                 ImVec2(pos.x + psz.x + 7.0f * g_ui_scale, pos.y + 4.0f * g_ui_scale),
                                 UiTheme::brass_u32(int(alpha * 235.0f)), sp.subtitle.c_str(), alpha);
            }
            stack_y += 22.0f * g_ui_scale;
        }
    }

    void render_damage_arcs(ImDrawList *dl, float w, float h)
    {
        playerent *p = camera1->type < ENT_CAMERA ? (playerent *)camera1 : player1;
        if(!p || p != player1 || p->state != CS_ALIVE || hidedamageindicator || g_damage_arcs.empty()) return;

        const int dur_ms = std::max(250, damageindicatortime);
        while(!g_damage_arcs.empty() && totalmillis - g_damage_arcs.front().timestamp_ms > dur_ms)
            g_damage_arcs.pop_front();
        if(g_damage_arcs.empty()) return;

        const float cx = w * 0.5f;
        const float cy = h * 0.5f;
        const float base_r = std::min(w, h) * 0.16f;
        const float base_alpha = std::clamp(float(damageindicatoralpha) / 100.0f, 0.2f, 1.0f);
        const float half_span = 0.34f;
        constexpr int kSegs = 20;

        for(const DamageArcEntry &da : g_damage_arcs)
        {
            const int age = totalmillis - da.timestamp_ms;
            if(age < 0 || age > dur_ms) continue;
            const float remain = 1.0f - std::clamp(float(age) / float(dur_ms), 0.0f, 1.0f);
            const float pulse_r = base_r + (1.0f - remain) * 14.0f * g_ui_scale;
            const float thick = (6.0f + 5.0f * da.intensity) * g_ui_scale * (0.6f + 0.4f * remain);

            vec base_d = p->o;
            base_d.sub(da.attacker_pos);
            const float dir_rad = (720.0f - p->yaw - base_d.anglexy()) * RAD;
            const float alpha = base_alpha * remain * std::clamp(0.70f + 0.35f * da.intensity, 0.65f, 1.05f);

            ImVec2 prev_in, prev_out;
            for(int k = 0; k <= kSegs; k++)
            {
                const float u = float(k) / float(kSegs);
                const float taper = std::sin(u * 3.14159265f);
                const float a = dir_rad + (u - 0.5f) * 2.0f * half_span;
                const float sx = std::sin(a);
                const float cy_dir = -std::cos(a);

                const float r_in  = pulse_r - thick * 0.35f * taper;
                const float r_out = pulse_r + thick * 0.65f * taper;
                ImVec2 pin(cx + sx * r_in, cy + cy_dir * r_in);
                ImVec2 pout(cx + sx * r_out, cy + cy_dir * r_out);

                const int a_in = std::clamp(int(alpha * taper * 215.0f), 0, 255);
                ImU32 cin = da.armour_hit ? UiTheme::armor_u32(a_in) : UiTheme::hp_crit_u32(a_in);

                if(k > 0)
                    dl->AddQuadFilled(prev_in, pin, pout, prev_out, cin);
                prev_in = pin;
                prev_out = pout;
            }
        }
    }

    void render_grenade_warnings(ImDrawList *dl, float w, float h)
    {
        playerent *p = camera1->type < ENT_CAMERA ? (playerent *)camera1 : player1;
        if(!nadewarning || !p || p != player1 || p->state != CS_ALIVE || editmode || showmap)
            return;

        struct NadeCand { float dist; vec pos; };
        NadeCand cands[2];
        int ncand = 0;
        loopv(bounceents)
        {
            bounceent *b = bounceents[i];
            if(!b || b->bouncetype != BT_NADE || !b->applyphysics()) continue;
            float dist = b->o.dist(p->o);
            if(dist > 16.0f) continue;
            if(ncand < 2) cands[ncand++] = { dist, b->o };
            else if(dist < cands[1].dist) cands[1] = { dist, b->o };
            if(ncand == 2 && cands[1].dist < cands[0].dist) std::swap(cands[0], cands[1]);
        }
        if(!ncand) return;

        const float cx = w * 0.5f;
        const float cy = h * 0.5f;
        const float margin = 72.0f * g_ui_scale;
        const float orbit_rx = std::min(w, h) * 0.24f;
        const float orbit_ry = std::min(w, h) * 0.22f;
        const float pulse = 0.5f + 0.5f * std::sin(float(totalmillis) * 0.018f);

        for(int i = 0; i < ncand; i++)
        {
            const vec &gp = cands[i].pos;
            const float dist = cands[i].dist;

            const float clip_x = mvpmatrix[0] * gp.x + mvpmatrix[4] * gp.y + mvpmatrix[8]  * gp.z + mvpmatrix[12];
            const float clip_y = mvpmatrix[1] * gp.x + mvpmatrix[5] * gp.y + mvpmatrix[9]  * gp.z + mvpmatrix[13];
            const float clip_w = mvpmatrix[3] * gp.x + mvpmatrix[7] * gp.y + mvpmatrix[11] * gp.z + mvpmatrix[15];

            const float eye_x = mvmatrix[0] * gp.x + mvmatrix[4] * gp.y + mvmatrix[8]  * gp.z + mvmatrix[12];
            const float eye_y = mvmatrix[1] * gp.x + mvmatrix[5] * gp.y + mvmatrix[9]  * gp.z + mvmatrix[13];
            float dir_x = eye_x, dir_y = -eye_y;
            float dir_len = std::sqrt(dir_x * dir_x + dir_y * dir_y);
            if(dir_len > 1e-4f) { dir_x /= dir_len; dir_y /= dir_len; }
            else { dir_x = 0.0f; dir_y = -1.0f; }

            bool on_screen = false;
            float bx = cx + dir_x * orbit_rx;
            float by = cy + dir_y * orbit_ry;
            if(clip_w > 0.05f)
            {
                const float sx = (clip_x / clip_w * 0.5f + 0.5f) * w;
                const float sy = (0.5f - clip_y / clip_w * 0.5f) * h;
                if(sx >= margin && sx <= w - margin && sy >= margin && sy <= h - margin)
                {
                    bx = sx;
                    by = sy;
                    on_screen = true;
                }
            }

            const bool critical = (dist <= 9.5f);
            const float prox_a = std::clamp(1.18f - dist / 16.5f, 0.45f, 1.0f);
            const float ring_a = critical ? (0.72f + 0.28f * pulse) : (0.78f * prox_a);
            ImU32 accent = critical ? UiTheme::hp_crit_u32(int(ring_a * 255.0f))
                                    : UiTheme::brass_u32(int(ring_a * 255.0f));
            ImU32 bg_col = UiTheme::canvas_u32(int(prox_a * 205.0f));

            const float br = 16.0f * g_ui_scale;
            dl->AddCircleFilled(ImVec2(bx, by), br, bg_col, 24);
            dl->AddCircle(ImVec2(bx, by), br, accent, 24, 1.3f * g_ui_scale);

            const float gs_u = g_ui_scale;
            dl->AddRectFilled(ImVec2(bx - 3.5f * gs_u, by - 6.5f * gs_u),
                              ImVec2(bx + 3.5f * gs_u, by - 4.0f * gs_u), accent, 1.0f);
            dl->AddCircleFilled(ImVec2(bx, by + 1.5f * gs_u), 4.8f * gs_u, accent, 16);

            char dbuf[16];
            std::snprintf(dbuf, sizeof(dbuf), "%.1fm", dist);
            const float dfs = 11.0f * g_ui_scale;
            ImVec2 dsz = g_font_mono->CalcTextSizeA(dfs, FLT_MAX, 0.0f, dbuf);
            draw_shadow_text(dl, g_font_mono, dfs, ImVec2(bx - dsz.x * 0.5f, by + br + 3.0f * g_ui_scale),
                             UiTheme::text_hi_u32(int(prox_a * 245.0f)), dbuf, prox_a);

            if(!on_screen)
            {
                const float px = -dir_y, py = dir_x;
                const float tip_d = br + 10.0f * g_ui_scale;
                const float base_d = br + 3.0f * g_ui_scale;
                dl->AddTriangleFilled(
                    ImVec2(bx + dir_x * tip_d, by + dir_y * tip_d),
                    ImVec2(bx + dir_x * base_d + px * 5.0f * g_ui_scale, by + dir_y * base_d + py * 5.0f * g_ui_scale),
                    ImVec2(bx + dir_x * base_d - px * 5.0f * g_ui_scale, by + dir_y * base_d - py * 5.0f * g_ui_scale),
                    accent);
            }
        }
    }

    void render_streak_banner(ImDrawList *dl, float w, float h)
    {
        if(!g_streak_active || editmode || showmap) return;
        const int age = totalmillis - g_streak_banner.timestamp_ms;
        if(age < 0 || age > kStreakBannerDurationMs)
        {
            g_streak_active = false;
            return;
        }

        const float t = float(age) / float(kStreakBannerDurationMs);
        float alpha = 1.0f;
        if(t < 0.12f) alpha = t / 0.12f;
        else if(t > 0.78f) alpha = (1.0f - t) / 0.22f;
        alpha = std::clamp(alpha, 0.0f, 1.0f);

        const float tfs = 19.0f * g_ui_scale;
        const float sfs = 11.5f * g_ui_scale;
        ImVec2 tsz = g_font_display->CalcTextSizeA(tfs, FLT_MAX, 0.0f, g_streak_banner.title.c_str());
        ImVec2 ssz = g_streak_banner.subtitle.empty()
                         ? ImVec2(0, 0)
                         : g_font_mono->CalcTextSizeA(sfs, FLT_MAX, 0.0f, g_streak_banner.subtitle.c_str());

        const float cx = w * 0.5f;
        const float y0 = h * 0.15f - (1.0f - std::min(1.0f, t / 0.14f)) * 8.0f * g_ui_scale;
        const float line_w = std::max(tsz.x, ssz.x) * 0.72f + 36.0f * g_ui_scale;

        ImU32 acc = (g_streak_banner.accent_col & 0x00FFFFFF) | (ImU32(alpha * 245.0f) << 24);
        draw_shadow_text(dl, g_font_display, tfs, ImVec2(cx - tsz.x * 0.5f, y0), acc, g_streak_banner.title.c_str(), alpha);
        dl->AddLine(ImVec2(cx - line_w * 0.5f, y0 + tsz.y + 3.0f * g_ui_scale),
                    ImVec2(cx + line_w * 0.5f, y0 + tsz.y + 3.0f * g_ui_scale),
                    UiTheme::hairline_hi_u32(int(alpha * 180.0f)), 1.0f);
        if(!g_streak_banner.subtitle.empty())
        {
            draw_shadow_text(dl, g_font_mono, sfs,
                             ImVec2(cx - ssz.x * 0.5f, y0 + tsz.y + 6.0f * g_ui_scale),
                             UiTheme::text_dim_u32(int(alpha * 225.0f)), g_streak_banner.subtitle.c_str(), alpha);
        }
    }

    void render_bot_ai_debug(ImDrawList *dl, float w, float h)
    {
        if(!botai_debug || bots.empty() || !g_font_mono) return;
        const float fs = 12.0f * g_ui_scale;
        loopv(bots)
        {
            botent *b = bots[i];
            if(!b || !b->pBot || b->state != CS_ALIVE) continue;
            vec gp = b->o;
            gp.z += 1.05f;
            const float clip_x = mvpmatrix[0] * gp.x + mvpmatrix[4] * gp.y + mvpmatrix[8]  * gp.z + mvpmatrix[12];
            const float clip_y = mvpmatrix[1] * gp.x + mvpmatrix[5] * gp.y + mvpmatrix[9]  * gp.z + mvpmatrix[13];
            const float clip_w = mvpmatrix[3] * gp.x + mvpmatrix[7] * gp.y + mvpmatrix[11] * gp.z + mvpmatrix[15];
            if(clip_w <= 0.05f) continue;

            const float sx = (clip_x / clip_w * 0.5f + 0.5f) * w;
            const float sy = (0.5f - clip_y / clip_w * 0.5f) * h;
            if(sx < 10.0f || sx > w - 10.0f || sy < 10.0f || sy > h - 10.0f) continue;

            char tag[96];
            std::snprintf(tag, sizeof(tag), "%s [%s] %dHP %s",
                          b->name,
                          b->pBot->m_szTacticalState ? b->pBot->m_szTacticalState : "NAV",
                          b->health,
                          weapon_variant_short_label(b, b->gunselect));
            ImVec2 sz = g_font_mono->CalcTextSizeA(fs, FLT_MAX, 0.0f, tag);
            const float pad = 4.5f * g_ui_scale;
            const float x0 = sx - sz.x * 0.5f - pad;
            const float y0 = sy - sz.y - pad * 2.0f;
            dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + sz.x + pad * 2.0f, y0 + sz.y + pad * 2.0f), UiTheme::canvas_u32(205), 2.0f);
            dl->AddRect(ImVec2(x0, y0), ImVec2(x0 + sz.x + pad * 2.0f, y0 + sz.y + pad * 2.0f), team_color_u32(b->team, false, 0.70f), 2.0f);
            draw_shadow_text(dl, g_font_mono, fs, ImVec2(x0 + pad, y0 + pad), UiTheme::text_hi_u32(245), tag, 1.0f);
        }
    }

    void render_spectator_banner(ImDrawList *dl, float w, float h)
    {
        if(!player1 || !player1->isspectating() || player1->spectatemode == SM_DEATHCAM || hidespecthud || editmode || showmap)
            return;

        static const char *kModeLabels[] = {
            "NONE", "DEATHCAM", "1ST PERSON", "3RD PERSON [O]", "3RD PERSON [A]", "FREE FLY", "OVERVIEW"
        };
        const int sm = std::clamp(int(player1->spectatemode), 0, 6);
        const bool is_follow = (sm >= SM_FOLLOW1ST && sm <= SM_FOLLOW3RD_TRANSPARENT &&
                                players.inrange(player1->followplayercn) && players[player1->followplayercn]);

        char buf[160];
        if(is_follow)
        {
            std::string clean_name;
            strip_ac_markup(players[player1->followplayercn]->name, clean_name);
            std::snprintf(buf, sizeof(buf), "SPECTATING  %s  ·  %s  ·  [SPACE] View  [SCROLL] Player",
                          clean_name.c_str(), kModeLabels[sm]);
        }
        else
        {
            std::snprintf(buf, sizeof(buf), "SPECTATOR  %s  ·  [SPACE] Change View", kModeLabels[sm]);
        }

        const float fs = 12.5f * g_ui_scale;
        ImVec2 sz = g_font_mono->CalcTextSizeA(fs, FLT_MAX, 0.0f, buf);
        const float bw = sz.x + 26.0f * g_ui_scale;
        const float bh = 25.0f * g_ui_scale;
        const float x0 = w * 0.5f - bw * 0.5f;
        const float y0 = h - (is_follow ? 96.0f : 32.0f) * g_ui_scale;

        dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + bw, y0 + bh), UiTheme::canvas_u32(195), 2.0f);
        dl->AddRect(ImVec2(x0, y0), ImVec2(x0 + bw, y0 + bh), UiTheme::hairline_u32(150), 2.0f);
        draw_shadow_text(dl, g_font_mono, fs, ImVec2(x0 + 13.0f * g_ui_scale, y0 + (bh - sz.y) * 0.5f),
                         UiTheme::text_hi_u32(238), buf);
    }

    void render_tactical_cards_and_prompts(ImDrawList *dl, float w, float h)
    {
        playerent *p = camera1->type < ENT_CAMERA ? (playerent *)camera1 : player1;
        if(!p || p->state != CS_ALIVE || editmode || showmap) return;

        // Crosshair Target Nameplate (minimalist, non-overlapping)
        float prompt_offset_y = 46.0f * g_ui_scale;
        if(showtargetname && p == player1)
        {
            playerent *tp = playerincrosshair();
            if(tp && tp->state == CS_ALIVE)
            {
                const bool friendly = (m_teammode && isteam(tp->team, p->team));
                const float nfs = 13.0f * g_ui_scale;
                ImU32 ncol = friendly ? UiTheme::sage_u32(245) : UiTheme::cla_u32(245);
                std::string clean_tp;
                strip_ac_markup(tp->name, clean_tp);
                ImVec2 nsz = g_font_display->CalcTextSizeA(nfs, FLT_MAX, 0.0f, clean_tp.c_str());
                const float ny = h * 0.5f + 22.0f * g_ui_scale;
                draw_shadow_text(dl, g_font_display, nfs, ImVec2(w * 0.5f - nsz.x * 0.5f, ny), ncol, clean_tp.c_str());
                if(friendly)
                {
                    const float hbw = 42.0f * g_ui_scale;
                    const float hbx = w * 0.5f - hbw * 0.5f;
                    const float hby = ny + nsz.y + 3.0f * g_ui_scale;
                    float frac = std::clamp(float(tp->health) / 100.0f, 0.0f, 1.0f);
                    dl->AddRectFilled(ImVec2(hbx, hby), ImVec2(hbx + hbw, hby + 2.0f * g_ui_scale), UiTheme::hairline_u32(180));
                    dl->AddRectFilled(ImVec2(hbx, hby), ImVec2(hbx + hbw * frac, hby + 2.0f * g_ui_scale), ncol);
                    prompt_offset_y = 58.0f * g_ui_scale;
                }
                else
                {
                    prompt_offset_y = 50.0f * g_ui_scale;
                }
            }
        }

        // Reload progress hairline or low-ammo prompt
        if(p == player1 && p->weaponsel && valid_weapon(p->weaponsel->type))
        {
            weapon *wp = p->weaponsel;
            int reltime = weapon_variant_reload(p, wp->type);
            int eff_mag = std::max(1, weapon_variant_magsize(p, wp->type));
            bool is_rel = (wp->reloading && reltime > 0 && (lastmillis - wp->reloading) < reltime);
            if(is_rel)
            {
                float rprog = std::clamp(float(lastmillis - wp->reloading) / float(reltime), 0.0f, 1.0f);
                float bw = 92.0f * g_ui_scale;
                float bh = 2.0f * g_ui_scale;
                float bx = w * 0.5f - bw * 0.5f;
                float by = h * 0.5f + prompt_offset_y;
                dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh), UiTheme::hairline_u32(170));
                dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw * rprog, by + bh), UiTheme::brass_u32(250));
                float fs = 10.5f * g_ui_scale;
                ImVec2 rsz = g_font_mono->CalcTextSizeA(fs, FLT_MAX, 0.0f, "RELOAD");
                draw_shadow_text(dl, g_font_mono, fs, ImVec2(w * 0.5f - rsz.x * 0.5f, by + bh + 4.0f * g_ui_scale),
                                 UiTheme::brass_u32(220), "RELOAD");
            }
            else if(wp->type != GUN_KNIFE && wp->type != GUN_GRENADE &&
               wp->mag <= std::max(1, eff_mag / 4) && gunplay_ads_alpha() < 0.45f)
            {
                const char *msg = (wp->mag == 0) ? (wp->ammo > 0 ? "[R] RELOAD" : "EMPTY") : "LOW AMMO";
                float pulse = 0.62f + 0.30f * std::sin(float(totalmillis) * 0.008f);
                ImU32 col = (wp->mag == 0) ? UiTheme::hp_crit_u32(int(pulse * 245.0f))
                                           : UiTheme::brass_u32(int(pulse * 225.0f));
                float fs = 12.5f * g_ui_scale;
                ImVec2 sz = g_font_mono->CalcTextSizeA(fs, FLT_MAX, 0.0f, msg);
                draw_shadow_text(dl, g_font_mono, fs, ImVec2(w * 0.5f - sz.x * 0.5f, h * 0.5f + prompt_offset_y), col, msg, pulse);
            }
        }

        // Corner metrics (frameless edge-faded gradient scrims, zero heavy boxes)
        const float pad_x = 28.0f * g_ui_scale;
        const float pad_y = 24.0f * g_ui_scale;
        const float zone_h = 66.0f * g_ui_scale;
        const float zone_y = h - pad_y - zone_h;
        const float lw     = 220.0f * g_ui_scale;

        // Frameless Perf Telemetry Strip above Bottom-Left Vitals
        if(showstats > 0)
        {
            const PerfStats &ps = perf_cached_stats();
            if(ps.sample_count > 0)
            {
                char pbuf[128];
                if(showperf >= 2 || showstats == 2)
                {
                    std::snprintf(pbuf, sizeof(pbuf), "%.0f FPS  ·  %.1f ms  ·  1%% %.0f  ·  W %.1f R %.1f S %.1f",
                                  ps.avg_fps, ps.avg_ms, ps.low1_fps,
                                  ps.stage_avg_ms[PERF_STAGE_WORLD],
                                  ps.stage_avg_ms[PERF_STAGE_RENDER],
                                  ps.stage_avg_ms[PERF_STAGE_SWAP]);
                }
                else if(showperf == 1)
                {
                    std::snprintf(pbuf, sizeof(pbuf), "%.0f FPS  ·  %.1f ms  ·  1%% %.0f",
                                  ps.avg_fps, ps.avg_ms, ps.low1_fps);
                }
                else
                {
                    std::snprintf(pbuf, sizeof(pbuf), "%.0f FPS", ps.avg_fps);
                }
                const float pfs = 11.5f * g_ui_scale;
                ImVec2 psz = g_font_mono->CalcTextSizeA(pfs, FLT_MAX, 0.0f, pbuf);
                float strip_y = zone_y - psz.y - 8.0f * g_ui_scale;
                draw_edge_scrim(dl, ImVec2(pad_x - 8.0f * g_ui_scale, strip_y - 2.0f),
                                ImVec2(pad_x + psz.x + 28.0f * g_ui_scale, strip_y + psz.y + 2.0f), true, 105);
                draw_shadow_text(dl, g_font_mono, pfs, ImVec2(pad_x, strip_y), UiTheme::text_dim_u32(225), pbuf);
            }
        }

        // ---------------------------------------------------------------------
        // Bottom-Left: Vitals (Tabular HP readout, slim segmented bar, armor if > 0)
        // ---------------------------------------------------------------------
        const bool low_hp = (p->health < 35);
        const bool warn_hp = (p->health >= 35 && p->health < 65);
        ImU32 hp_bar_col = low_hp  ? UiTheme::hp_crit_u32(245) :
                           warn_hp ? UiTheme::hp_warn_u32(245) :
                                     UiTheme::hp_good_u32(235);
        ImU32 hp_num_col = low_hp  ? UiTheme::hp_crit_u32(255) :
                           warn_hp ? UiTheme::brass_u32(250) :
                                     UiTheme::text_hi_u32(255);

        draw_edge_scrim(dl, ImVec2(pad_x - 14.0f * g_ui_scale, zone_y),
                        ImVec2(pad_x + lw + 36.0f * g_ui_scale, zone_y + zone_h), true, low_hp ? 155 : 130);

        // Subtle vertical accent hairline at left anchor
        dl->AddRectFilled(ImVec2(pad_x - 8.0f * g_ui_scale, zone_y + 6.0f * g_ui_scale),
                          ImVec2(pad_x - 6.0f * g_ui_scale, zone_y + zone_h - 6.0f * g_ui_scale),
                          hp_bar_col);

        char hp_buf[16];
        std::snprintf(hp_buf, sizeof(hp_buf), "%d", p->health);
        const float big_fs = 34.0f * g_ui_scale;
        ImVec2 hp_sz = g_font_hud->CalcTextSizeA(big_fs, FLT_MAX, 0.0f, hp_buf);
        draw_shadow_text(dl, g_font_hud, big_fs, ImVec2(pad_x, zone_y + 2.0f * g_ui_scale), hp_num_col, hp_buf);
        draw_shadow_text(dl, g_font_mono, 11.0f * g_ui_scale,
                         ImVec2(pad_x + hp_sz.x + 6.0f * g_ui_scale, zone_y + hp_sz.y - 12.0f * g_ui_scale),
                         UiTheme::text_dim_u32(195), "HP");

        const char *stance = "";
        ImU32 st_col = UiTheme::brass_u32(230);
        if(gunplay_is_sliding())            { stance = "SLIDE";  st_col = UiTheme::brass_u32(240); }
        else if(gunplay_is_sprinting())     { stance = "SPRINT"; st_col = UiTheme::sage_u32(235); }
        else if(gunplay_ads_alpha() > 0.35f){ stance = "ADS";    st_col = UiTheme::brass_u32(235); }
        else if(gunplay_is_regenerating())  { stance = "+REGEN"; st_col = UiTheme::sage_u32(245); }

        if(p->armour > 0)
        {
            char arm_buf[24];
            std::snprintf(arm_buf, sizeof(arm_buf), "ARM %d", p->armour);
            ImVec2 asz = g_font_mono->CalcTextSizeA(12.5f * g_ui_scale, FLT_MAX, 0.0f, arm_buf);
            draw_shadow_text(dl, g_font_mono, 12.5f * g_ui_scale,
                             ImVec2(pad_x + lw - asz.x, zone_y + 6.0f * g_ui_scale),
                             UiTheme::armor_u32(240), arm_buf);
        }
        if(*stance)
        {
            ImVec2 ssz = g_font_mono->CalcTextSizeA(11.0f * g_ui_scale, FLT_MAX, 0.0f, stance);
            float sy = (p->armour > 0) ? (zone_y + 22.0f * g_ui_scale) : (zone_y + 8.0f * g_ui_scale);
            draw_shadow_text(dl, g_font_mono, 11.0f * g_ui_scale, ImVec2(pad_x + lw - ssz.x, sy), st_col, stance);
        }

        // Slim segmented health bar (10 clean segments)
        constexpr int kHpSegs = 10;
        const float seg_gap = 3.0f * g_ui_scale;
        const float seg_w   = (lw - seg_gap * float(kHpSegs - 1)) / float(kHpSegs);
        const float seg_h   = 3.0f * g_ui_scale;
        const float seg_y   = zone_y + zone_h - 10.0f * g_ui_scale;
        const float hp_frac = std::clamp(float(p->health) / 100.0f, 0.0f, 1.0f);
        for(int s = 0; s < kHpSegs; s++)
        {
            float s0 = float(s) / float(kHpSegs);
            float s1 = float(s + 1) / float(kHpSegs);
            float sx0 = pad_x + float(s) * (seg_w + seg_gap);
            dl->AddRectFilled(ImVec2(sx0, seg_y), ImVec2(sx0 + seg_w, seg_y + seg_h), UiTheme::hairline_u32(150));
            if(hp_frac > s0)
            {
                float fill = std::clamp((hp_frac - s0) / (s1 - s0), 0.0f, 1.0f);
                dl->AddRectFilled(ImVec2(sx0, seg_y), ImVec2(sx0 + seg_w * fill, seg_y + seg_h), hp_bar_col);
            }
        }

        // Armor hairline bar shown cleanly only when armour > 0
        if(p->armour > 0)
        {
            const float arm_frac = std::clamp(float(p->armour) / 100.0f, 0.0f, 1.0f);
            const float ay = seg_y - 6.0f * g_ui_scale;
            dl->AddRectFilled(ImVec2(pad_x, ay), ImVec2(pad_x + lw, ay + 2.0f * g_ui_scale), UiTheme::hairline_u32(120));
            dl->AddRectFilled(ImVec2(pad_x, ay), ImVec2(pad_x + lw * arm_frac, ay + 2.0f * g_ui_scale), UiTheme::armor_u32(235));
        }

        // ---------------------------------------------------------------------
        // Bottom-Right: Weapon / Ammo (MAG / RESERVE, thin reload hairline, compact ticks)
        // ---------------------------------------------------------------------
        const float rw = 248.0f * g_ui_scale;
        const float rx = w - pad_x - rw;
        const float r_right = w - pad_x;

        draw_edge_scrim(dl, ImVec2(rx - 36.0f * g_ui_scale, zone_y),
                        ImVec2(r_right + 14.0f * g_ui_scale, zone_y + zone_h), false, 130);

        if(p->weaponsel && valid_weapon(p->weaponsel->type))
        {
            weapon *wp = p->weaponsel;
            int reltime = weapon_variant_reload(p, wp->type);
            int eff_mag = std::max(1, weapon_variant_magsize(p, wp->type));
            bool is_rel = (wp->reloading && reltime > 0 && (lastmillis - wp->reloading) < reltime);

            ImU32 mc = (wp->type != GUN_KNIFE && wp->mag == 0) ? UiTheme::hp_crit_u32(255) :
                       (wp->type != GUN_KNIFE && wp->mag <= std::max(1, eff_mag / 4)) ? UiTheme::brass_u32(255) :
                                                                                        UiTheme::text_hi_u32(255);

            // Right accent hairline
            dl->AddRectFilled(ImVec2(r_right + 6.0f * g_ui_scale, zone_y + 6.0f * g_ui_scale),
                              ImVec2(r_right + 8.0f * g_ui_scale, zone_y + zone_h - 6.0f * g_ui_scale),
                              is_rel ? UiTheme::brass_u32(245) : mc);

            // Compose right-aligned MAG / RESERVE
            char mag_buf[24];
            if(wp->type == GUN_KNIFE) std::snprintf(mag_buf, sizeof(mag_buf), "MELEE");
            else                      std::snprintf(mag_buf, sizeof(mag_buf), "%d", wp->mag);

            char res_buf[24] = "";
            if(wp->type != GUN_KNIFE && wp->type != GUN_GRENADE)
                std::snprintf(res_buf, sizeof(res_buf), " / %d", wp->ammo);

            const float res_fs = 16.0f * g_ui_scale;
            ImVec2 msz = g_font_hud->CalcTextSizeA(big_fs, FLT_MAX, 0.0f, mag_buf);
            ImVec2 rsz = res_buf[0] ? g_font_mono->CalcTextSizeA(res_fs, FLT_MAX, 0.0f, res_buf) : ImVec2(0, 0);

            float num_x = r_right - rsz.x - msz.x;
            draw_shadow_text(dl, g_font_hud, big_fs, ImVec2(num_x, zone_y + 2.0f * g_ui_scale), mc, mag_buf);
            if(res_buf[0])
            {
                draw_shadow_text(dl, g_font_mono, res_fs,
                                 ImVec2(num_x + msz.x, zone_y + msz.y - res_fs - 4.0f * g_ui_scale),
                                 UiTheme::text_dim_u32(220), res_buf);
            }

            // Left of ammo readout: compact 1 2 3 slot ticks + optional grenade / akimbo
            const bool is_prim  = (wp->type == GUN_CARBINE || wp->type == GUN_SHOTGUN || wp->type == GUN_SUBGUN || wp->type == GUN_SNIPER || wp->type == GUN_ASSAULT);
            const bool is_sec   = (wp->type == GUN_PISTOL || wp->type == GUN_AKIMBO);
            const bool is_melee = (wp->type == GUN_KNIFE);
            const bool is_nade  = (wp->type == GUN_GRENADE);

            float tick_x = rx;
            const float tick_y = zone_y + 8.0f * g_ui_scale;
            const float tfs = 11.5f * g_ui_scale;
            auto draw_slot_tick = [&](const char *txt, bool active, bool available) {
                ImVec2 tsz = g_font_mono->CalcTextSizeA(tfs, FLT_MAX, 0.0f, txt);
                ImU32 fg = active ? UiTheme::brass_u32(255)
                                  : (available ? UiTheme::text_dim_u32(205) : UiTheme::text_dim_u32(85));
                draw_shadow_text(dl, g_font_mono, tfs, ImVec2(tick_x, tick_y), fg, txt);
                if(active)
                {
                    dl->AddRectFilled(ImVec2(tick_x, tick_y + tsz.y + 2.0f * g_ui_scale),
                                      ImVec2(tick_x + tsz.x, tick_y + tsz.y + 4.0f * g_ui_scale),
                                      UiTheme::brass_u32(245));
                }
                tick_x += tsz.x + 12.0f * g_ui_scale;
            };
            draw_slot_tick("1", is_prim, !m_noprimary);
            draw_slot_tick("2", is_sec, true);
            draw_slot_tick("3", is_melee, true);
            if(p->mag[GUN_GRENADE] > 0 || is_nade)
            {
                char gtxt[16];
                std::snprintf(gtxt, sizeof(gtxt), "G:%d", p->mag[GUN_GRENADE]);
                draw_slot_tick(gtxt, is_nade, p->mag[GUN_GRENADE] > 0);
            }
            if(p->akimbo || wp->type == GUN_AKIMBO)
            {
                draw_shadow_text(dl, g_font_mono, 10.5f * g_ui_scale,
                                 ImVec2(rx, tick_y + 18.0f * g_ui_scale),
                                 UiTheme::brass_u32(215), "AKIMBO");
            }

            // Thin reload progress hairline (or subtle mag fullness hairline)
            const float line_y = zone_y + zone_h - 10.0f * g_ui_scale;
            if(is_rel)
            {
                float rprog = std::clamp(float(lastmillis - wp->reloading) / float(reltime), 0.0f, 1.0f);
                dl->AddRectFilled(ImVec2(rx, line_y), ImVec2(r_right, line_y + 2.0f * g_ui_scale), UiTheme::hairline_u32(150));
                dl->AddRectFilled(ImVec2(rx, line_y), ImVec2(rx + rw * rprog, line_y + 2.0f * g_ui_scale), UiTheme::brass_u32(250));
            }
            else if(wp->type != GUN_KNIFE && wp->type != GUN_GRENADE && eff_mag > 0)
            {
                float mfrac = std::clamp(float(wp->mag) / float(eff_mag), 0.0f, 1.0f);
                dl->AddRectFilled(ImVec2(rx, line_y), ImVec2(r_right, line_y + 1.5f * g_ui_scale), UiTheme::hairline_u32(115));
                dl->AddRectFilled(ImVec2(r_right - rw * mfrac, line_y), ImVec2(r_right, line_y + 1.5f * g_ui_scale), mc);
            }

            // Compact weapon title / reload countdown aligned bottom-right
            char sub_buf[64];
            if(is_rel)
            {
                float rem_s = std::max(0.0f, float(reltime - (lastmillis - wp->reloading)) * 0.001f);
                std::snprintf(sub_buf, sizeof(sub_buf), "RELOADING  %.1fs", rem_s);
            }
            else
            {
                std::snprintf(sub_buf, sizeof(sub_buf), "%s", weapon_variant_title(p, wp->type));
            }
            const float sub_fs = 12.0f * g_ui_scale;
            ImFont *sub_font = is_rel ? g_font_mono : g_font_display;
            ImVec2 ssz = sub_font->CalcTextSizeA(sub_fs, FLT_MAX, 0.0f, sub_buf);
            draw_shadow_text(dl, sub_font, sub_fs,
                             ImVec2(r_right - ssz.x, zone_y + zone_h - ssz.y - 14.0f * g_ui_scale),
                             is_rel ? UiTheme::brass_u32(240) : UiTheme::text_dim_u32(220), sub_buf);
        }
    }

    // -------------------------------------------------------------------------
    // Unified Scoreboard (TAB) — Translucent Glass + Custom Hairline Rows
    // -------------------------------------------------------------------------
    void render_modern_scoreboard(float w, float h)
    {
        if(curmenu != scoremenu) return;
        ensure_brand_textures();

        const float win_w = std::min(w * 0.82f, 760.0f * g_ui_scale);
        ImGui::SetNextWindowPos(ImVec2(w * 0.5f, h * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(win_w, 0.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(w * 0.90f, h * 0.84f));
        ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
                                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize;

        ImGui::PushStyleColor(ImGuiCol_WindowBg, UiTheme::bg_canvas(0.88f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.173f, 0.208f, 0.188f, 0.65f));
        if(ImGui::Begin("##ModernScoreboard", nullptr, flags))
        {
            const char *rawmap = getclientmap();
            const char *mapname = (rawmap && rawmap[0]) ? rawmap : "ac_avenue";
            const char *mname = modestr(gamemode, false);

            ImDrawList *dl = ImGui::GetWindowDrawList();
            ImVec2 hp0 = ImGui::GetCursorScreenPos();
            float text_x = hp0.x;
            if(g_tex_emblem && g_tex_emblem != notexture && g_tex_emblem->id)
            {
                const float esz = 30.0f * g_ui_scale;
                dl->AddImage((ImTextureID)(intptr_t)g_tex_emblem->id, hp0, ImVec2(hp0.x + esz, hp0.y + esz));
                text_x += esz + 12.0f * g_ui_scale;
            }

            const float tfs = 18.0f * g_ui_scale;
            const float mfs = 13.0f * g_ui_scale;
            dl->AddText(g_font_display, tfs, ImVec2(text_x, hp0.y), UiTheme::brass_u32(250), mname);
            ImVec2 tsz = g_font_display->CalcTextSizeA(tfs, FLT_MAX, 0.0f, mname);
            char map_buf[96];
            std::snprintf(map_buf, sizeof(map_buf), "  //  %s", mapname);
            dl->AddText(g_font_mono, mfs, ImVec2(text_x + tsz.x, hp0.y + 4.0f * g_ui_scale), UiTheme::text_dim_u32(220), map_buf);

            const float avail_w = ImGui::GetContentRegionAvail().x;
            if(m_teammode || m_flags_)
            {
                int scores[4] = {};
                calcteamscores(scores);
                int off = m_flags_ ? 0 : 2;
                char sbuf[48];
                std::snprintf(sbuf, sizeof(sbuf), "CLA %d   :   %d RVSF", scores[off + 0], scores[off + 1]);
                ImVec2 ssz = g_font_mono->CalcTextSizeA(15.0f * g_ui_scale, FLT_MAX, 0.0f, sbuf);
                float sx = hp0.x + avail_w - ssz.x;
                char c_str[16], r_str[16];
                std::snprintf(c_str, sizeof(c_str), "CLA %d", scores[off + 0]);
                std::snprintf(r_str, sizeof(r_str), "RVSF %d", scores[off + 1]);
                ImVec2 csz = g_font_mono->CalcTextSizeA(15.0f * g_ui_scale, FLT_MAX, 0.0f, c_str);
                ImVec2 rsz = g_font_mono->CalcTextSizeA(15.0f * g_ui_scale, FLT_MAX, 0.0f, r_str);
                dl->AddText(g_font_mono, 15.0f * g_ui_scale, ImVec2(hp0.x + avail_w - rsz.x, hp0.y + 3.0f * g_ui_scale),
                            UiTheme::rvsf_u32(245), r_str);
                dl->AddText(g_font_mono, 15.0f * g_ui_scale, ImVec2(hp0.x + avail_w - rsz.x - csz.x - 18.0f * g_ui_scale, hp0.y + 3.0f * g_ui_scale),
                            UiTheme::cla_u32(245), c_str);
                (void)sx;
            }

            ImGui::Dummy(ImVec2(avail_w, 34.0f * g_ui_scale));
            dl->AddLine(ImVec2(hp0.x, hp0.y + 34.0f * g_ui_scale),
                        ImVec2(hp0.x + avail_w, hp0.y + 34.0f * g_ui_scale),
                        UiTheme::hairline_u32(180), 1.0f);
            ImGui::Dummy(ImVec2(avail_w, 6.0f * g_ui_scale));

            std::vector<playerent *> list;
            if(!watchingdemo && player1) list.push_back(player1);
            loopv(players) if(players[i]) list.push_back(players[i]);

            for(size_t i = 1; i < list.size(); i++)
            {
                playerent *key = list[i];
                size_t j = i;
                while(j > 0)
                {
                    const playerent *a = key;
                    const playerent *b = list[j - 1];
                    const bool a_spect = (a->team == TEAM_SPECT);
                    const bool b_spect = (b->team == TEAM_SPECT);
                    bool better = (a_spect != b_spect) ? !a_spect
                                : (m_flags_ && a->flagscore != b->flagscore ? (a->flagscore > b->flagscore)
                                : (a->frags != b->frags ? (a->frags > b->frags) : (a->deaths < b->deaths)));
                    if(!better) break;
                    list[j] = list[j - 1];
                    j--;
                }
                list[j] = key;
            }

            // Custom-drawn borderless table rows
            const float col_ping  = avail_w - 48.0f * g_ui_scale;
            const float col_kd    = col_ping - 64.0f * g_ui_scale;
            const float col_death = col_kd - 62.0f * g_ui_scale;
            const float col_kill  = col_death - 62.0f * g_ui_scale;
            const float col_score = col_kill - 68.0f * g_ui_scale;
            const float col_team  = col_score - 66.0f * g_ui_scale;

            const float hfs = 11.0f * g_ui_scale;
            const float hdr_h = 20.0f * g_ui_scale;
            ImVec2 rp = ImGui::GetCursorScreenPos();
            dl->AddText(g_font_display, hfs, ImVec2(rp.x + 10.0f * g_ui_scale, rp.y), UiTheme::text_dim_u32(190), "PLAYER");
            if(m_teammode) dl->AddText(g_font_display, hfs, ImVec2(rp.x + col_team, rp.y), UiTheme::text_dim_u32(190), "TEAM");
            dl->AddText(g_font_display, hfs, ImVec2(rp.x + col_score, rp.y), UiTheme::text_dim_u32(190), m_flags_ ? "FLAGS" : "SCORE");
            dl->AddText(g_font_display, hfs, ImVec2(rp.x + col_kill, rp.y), UiTheme::text_dim_u32(190), "KILLS");
            dl->AddText(g_font_display, hfs, ImVec2(rp.x + col_death, rp.y), UiTheme::text_dim_u32(190), "DEATHS");
            dl->AddText(g_font_display, hfs, ImVec2(rp.x + col_kd, rp.y), UiTheme::text_dim_u32(190), "K/D");
            dl->AddText(g_font_display, hfs, ImVec2(rp.x + col_ping, rp.y), UiTheme::text_dim_u32(190), "PING");
            dl->AddLine(ImVec2(rp.x, rp.y + hdr_h), ImVec2(rp.x + avail_w, rp.y + hdr_h), UiTheme::hairline_u32(150), 1.0f);
            ImGui::Dummy(ImVec2(avail_w, hdr_h + 4.0f * g_ui_scale));

            const float row_h = 24.0f * g_ui_scale;
            const float rfs = 14.0f * g_ui_scale;
            const float m_fs = 13.0f * g_ui_scale;

            for(size_t idx = 0; idx < list.size(); idx++)
            {
                const playerent *d = list[idx];
                const bool self = (d == player1);
                ImVec2 r0 = ImGui::GetCursorScreenPos();
                ImVec2 r1(r0.x + avail_w, r0.y + row_h);

                if(self)
                {
                    dl->AddRectFilled(r0, r1, IM_COL32(46, 37, 20, 145), 1.5f);
                    dl->AddRectFilled(r0, ImVec2(r0.x + 2.0f * g_ui_scale, r1.y), UiTheme::brass_u32(245));
                }
                else if(idx % 2 == 1)
                {
                    dl->AddRectFilled(r0, r1, UiTheme::surface_u32(80));
                }

                // Subtle team accent tick
                if(m_teammode && d->team != TEAM_SPECT && !self)
                {
                    ImU32 tc = (team_base(d->team) == TEAM_CLA) ? UiTheme::cla_u32(170) : UiTheme::rvsf_u32(170);
                    dl->AddRectFilled(ImVec2(r0.x, r0.y + 4.0f), ImVec2(r0.x + 2.0f * g_ui_scale, r1.y - 4.0f), tc);
                }

                std::string clean_pname;
                strip_ac_markup(d->name, clean_pname);
                char name_buf[128];
                std::snprintf(name_buf, sizeof(name_buf), "%s%s", clean_pname.c_str(), d->type == ENT_BOT ? "  [BOT]" : "");
                ImU32 ncol = self ? UiTheme::brass_u32(255) :
                             (d->state == CS_DEAD ? UiTheme::text_dim_u32(150) : UiTheme::text_hi_u32(245));
                dl->AddText(g_font_ui, rfs, ImVec2(r0.x + 10.0f * g_ui_scale, r0.y + (row_h - rfs) * 0.45f), ncol, name_buf);

                const float my = r0.y + (row_h - m_fs) * 0.45f;
                if(m_teammode)
                {
                    int tb = team_base(d->team);
                    const char *tlbl = (d->team == TEAM_SPECT) ? "SPEC" : (tb == TEAM_CLA ? "CLA" : "RVSF");
                    ImU32 tcol = (d->team == TEAM_SPECT) ? UiTheme::text_dim_u32(180)
                                                         : (tb == TEAM_CLA ? UiTheme::cla_u32(235) : UiTheme::rvsf_u32(235));
                    dl->AddText(g_font_mono, m_fs, ImVec2(r0.x + col_team, my), tcol, tlbl);
                }

                char b_sc[16], b_k[16], b_d[16], b_kd[16], b_p[16];
                std::snprintf(b_sc, sizeof(b_sc), "%d", m_flags_ ? d->flagscore : (d->frags * 100));
                std::snprintf(b_k,  sizeof(b_k),  "%d", d->frags);
                std::snprintf(b_d,  sizeof(b_d),  "%d", d->deaths);
                std::snprintf(b_kd, sizeof(b_kd), "%.2f", float(std::max(0, d->frags)) / float(std::max(1, d->deaths)));
                if(d->type == ENT_BOT) std::snprintf(b_p, sizeof(b_p), "BOT");
                else                   std::snprintf(b_p, sizeof(b_p), "%d", d->ping);

                ImU32 val_col = (d->state == CS_DEAD) ? UiTheme::text_dim_u32(180) : UiTheme::text_hi_u32(235);
                dl->AddText(g_font_mono, m_fs, ImVec2(r0.x + col_score, my), val_col, b_sc);
                dl->AddText(g_font_mono, m_fs, ImVec2(r0.x + col_kill,  my), val_col, b_k);
                dl->AddText(g_font_mono, m_fs, ImVec2(r0.x + col_death, my), val_col, b_d);
                dl->AddText(g_font_mono, m_fs, ImVec2(r0.x + col_kd,    my), val_col, b_kd);
                dl->AddText(g_font_mono, m_fs, ImVec2(r0.x + col_ping,  my),
                            d->type == ENT_BOT ? UiTheme::text_dim_u32(165) : val_col, b_p);

                dl->AddLine(ImVec2(r0.x, r1.y), ImVec2(r1.x, r1.y), UiTheme::hairline_u32(65), 1.0f);
                ImGui::Dummy(ImVec2(avail_w, row_h));
            }

            if(player1 && player1->weaponsel && valid_weapon(player1->weaponsel->type))
            {
                int wt = player1->weaponsel->type;
                int shots = player1->pstatshots[wt], dmg = player1->pstatdamage[wt];
                ImGui::Dummy(ImVec2(avail_w, 6.0f * g_ui_scale));
                ImVec2 fp = ImGui::GetCursorScreenPos();
                dl->AddLine(fp, ImVec2(fp.x + avail_w, fp.y), UiTheme::hairline_u32(140), 1.0f);
                ImGui::Dummy(ImVec2(avail_w, 6.0f * g_ui_scale));
                ImGui::PushFont(g_font_mono, 12.0f * g_font_base_scale);
                ImGui::TextColored(UiTheme::text_dim_v4(0.85f), "%s   ·   SHOTS %d   ·   DAMAGE %d   ·   [P / F10] TELEMETRY",
                                   weapon_variant_title(player1, wt), shots, dmg);
                ImGui::PopFont();
            }
        }
        ImGui::End();
        ImGui::PopStyleColor(2);
    }

    // -------------------------------------------------------------------------
    // Armory / Loadout Panel (Sleek Weapon Comparison Cards with Stat Bars)
    // -------------------------------------------------------------------------
    void render_armory_card(int gun_type, int var_idx, const char *gun_id, bool is_primary_tab, float card_w)
    {
        const WeaponVariantSpec &sp   = weapon_variant_spec(gun_type, var_idx);
        const WeaponVariantSpec &base = weapon_variant_spec(gun_type, 0);
        const int cur_var  = weapon_variant_get(gun_type);
        const int cur_prim = (player1 && player1->nextprimweap) ? player1->nextprimweap->type : GUN_ASSAULT;

        const bool var_selected = (cur_var == var_idx);
        const bool is_equipped  = is_primary_tab ? (cur_prim == gun_type && var_selected) : var_selected;

        ImGui::PushID(gun_type * 10 + var_idx);
        const float card_h = 104.0f * g_ui_scale;
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImVec2 p1(p0.x + card_w, p0.y + card_h);

        bool clicked = ImGui::InvisibleButton("##armorycard", ImVec2(card_w, card_h));
        bool hovered = ImGui::IsItemHovered();
        const float hov_t = anim_state(ImGui::GetItemID(), hovered ? 1.0f : 0.0f, 16.0f);

        ImU32 bg_col = is_equipped
            ? lerp_col_u32(IM_COL32(28, 24, 15, 228), IM_COL32(38, 32, 19, 240), hov_t)
            : (var_selected
                ? lerp_col_u32(UiTheme::surface_u32(220), UiTheme::elevated_u32(235), hov_t)
                : lerp_col_u32(UiTheme::canvas_u32(200), UiTheme::surface_u32(230), hov_t));
        ImU32 border_col = is_equipped
            ? UiTheme::brass_u32(225)
            : (var_selected ? UiTheme::sage_u32(175) : lerp_col_u32(UiTheme::hairline_u32(160), UiTheme::hairline_hi_u32(220), hov_t));

        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0, p1, bg_col, 2.0f);
        dl->AddRect(p0, p1, border_col, 2.0f, 0, 1.0f);

        // Crisp 2px left accent bar
        ImU32 accent = is_equipped ? UiTheme::brass_u32(250) : IM_COL32(sp.swatch_rgb[0], sp.swatch_rgb[1], sp.swatch_rgb[2], 210);
        dl->AddRectFilled(p0, ImVec2(p0.x + 2.5f * g_ui_scale, p1.y), accent);

        const float tx = p0.x + 14.0f * g_ui_scale;
        const float ty = p0.y + 9.0f * g_ui_scale;
        dl->AddText(g_font_display, 15.5f * g_ui_scale, ImVec2(tx, ty),
                    is_equipped ? UiTheme::brass_u32(255) : UiTheme::text_hi_u32(250), sp.title);

        if(is_equipped)
        {
            const char *badge = is_primary_tab ? "EQUIPPED" : "ACTIVE";
            const float bfs = 10.5f * g_ui_scale;
            ImVec2 bsz = g_font_mono->CalcTextSizeA(bfs, FLT_MAX, 0.0f, badge);
            dl->AddText(g_font_mono, bfs, ImVec2(p1.x - bsz.x - 12.0f * g_ui_scale, ty + 2.0f * g_ui_scale),
                        UiTheme::brass_u32(250), badge);
        }

        dl->AddText(g_font_small, 12.0f * g_ui_scale, ImVec2(tx, ty + 20.0f * g_ui_scale),
                    UiTheme::text_dim_u32(220), sp.trait);

        // 4 clean minimalist horizontal stat bars (2x2 grid)
        struct StatBar { const char *lbl; char val[20]; float frac; bool better; };
        StatBar bars[4] = {};
        if(gun_type == GUN_KNIFE)
        {
            bars[0].lbl = "DAMAGE";   std::snprintf(bars[0].val, 20, "%d", sp.damage);
            bars[0].frac = std::clamp(float(sp.damage) / 100.0f, 0.1f, 1.0f);
            bars[0].better = sp.damage > base.damage;

            bars[1].lbl = "CADENCE";  std::snprintf(bars[1].val, 20, "%dms", sp.attackdelay);
            bars[1].frac = std::clamp(1.0f - float(sp.attackdelay - 200) / 600.0f, 0.15f, 1.0f);
            bars[1].better = sp.attackdelay < base.attackdelay;

            bars[2].lbl = "REACH";    std::snprintf(bars[2].val, 20, "%.1fm", sp.melee_range);
            bars[2].frac = std::clamp(sp.melee_range / 6.0f, 0.15f, 1.0f);
            bars[2].better = sp.melee_range > base.melee_range;

            bars[3].lbl = "MOBILITY"; std::snprintf(bars[3].val, 20, "+%.0f%%", (sp.move_speed_mult - 1.0f) * 100.0f);
            bars[3].frac = std::clamp((sp.move_speed_mult - 0.85f) / 0.35f, 0.15f, 1.0f);
            bars[3].better = sp.move_speed_mult > base.move_speed_mult;
        }
        else if(gun_type == GUN_GRENADE)
        {
            bars[0].lbl = "DAMAGE";   std::snprintf(bars[0].val, 20, "%d", sp.damage);
            bars[0].frac = std::clamp(float(sp.damage) / 200.0f, 0.2f, 1.0f);

            bars[1].lbl = "RADIUS";   std::snprintf(bars[1].val, 20, "%.1fu", sp.blast_radius);
            bars[1].frac = std::clamp(sp.blast_radius / 20.0f, 0.2f, 1.0f);
            bars[1].better = sp.blast_radius > base.blast_radius;

            bars[2].lbl = "TRIGGER";  std::snprintf(bars[2].val, 20, sp.is_impact_nade ? "IMPACT" : "%.1fs", sp.fuse_ms * 0.001f);
            bars[2].frac = sp.is_impact_nade ? 1.0f : 0.6f;
            bars[2].better = sp.is_impact_nade;

            bars[3].lbl = "CAPACITY"; std::snprintf(bars[3].val, 20, "%d", sp.max_ammo);
            bars[3].frac = std::clamp(float(sp.max_ammo) / 3.0f, 0.25f, 1.0f);
        }
        else
        {
            bars[0].lbl = "DAMAGE";
            if(gun_type == GUN_SHOTGUN && !sp.is_slug) { std::snprintf(bars[0].val, 20, "BUCK"); bars[0].frac = 0.82f; }
            else { std::snprintf(bars[0].val, 20, "%d", sp.damage); bars[0].frac = std::clamp(float(sp.damage) / 100.0f, 0.12f, 1.0f); }
            bars[0].better = (sp.damage > base.damage) || sp.is_slug;

            int rpm = (sp.attackdelay > 0) ? (60000 / sp.attackdelay) : 0;
            bars[1].lbl = "FIRE RATE";
            if(sp.isauto) std::snprintf(bars[1].val, 20, "%d RPM", rpm);
            else          std::snprintf(bars[1].val, 20, "%dms", sp.attackdelay);
            bars[1].frac = std::clamp(float(rpm) / 800.0f, 0.10f, 1.0f);
            bars[1].better = sp.attackdelay < base.attackdelay;

            bars[2].lbl = "MAGAZINE";
            std::snprintf(bars[2].val, 20, "%d", sp.magsize);
            bars[2].frac = std::clamp(float(sp.magsize) / 36.0f, 0.12f, 1.0f);
            bars[2].better = sp.magsize > base.magsize;

            bars[3].lbl = "RELOAD";
            std::snprintf(bars[3].val, 20, "%.2fs", sp.reloadtime * 0.001f);
            bars[3].frac = std::clamp(1.0f - float(sp.reloadtime - 900) / 2600.0f, 0.15f, 1.0f);
            bars[3].better = sp.reloadtime < base.reloadtime;
        }

        const float grid_w = card_w - 28.0f * g_ui_scale;
        const float col_gap = 16.0f * g_ui_scale;
        const float cell_w = (grid_w - col_gap) * 0.5f;
        const float gy0 = p0.y + 50.0f * g_ui_scale;
        const float row_step = 24.0f * g_ui_scale;
        const float sfs = 10.5f * g_ui_scale;

        for(int b = 0; b < 4; b++)
        {
            int col = b % 2;
            int row = b / 2;
            float bx = tx + float(col) * (cell_w + col_gap);
            float by = gy0 + float(row) * row_step;

            dl->AddText(g_font_mono, sfs, ImVec2(bx, by), UiTheme::text_dim_u32(195), bars[b].lbl);
            ImVec2 vsz = g_font_mono->CalcTextSizeA(sfs, FLT_MAX, 0.0f, bars[b].val);
            dl->AddText(g_font_mono, sfs, ImVec2(bx + cell_w - vsz.x, by),
                        bars[b].better ? UiTheme::brass_u32(250) : UiTheme::text_hi_u32(230), bars[b].val);

            float bar_y = by + 13.5f * g_ui_scale;
            dl->AddRectFilled(ImVec2(bx, bar_y), ImVec2(bx + cell_w, bar_y + 2.0f * g_ui_scale), UiTheme::hairline_u32(160));
            dl->AddRectFilled(ImVec2(bx, bar_y), ImVec2(bx + cell_w * bars[b].frac, bar_y + 2.0f * g_ui_scale),
                              bars[b].better ? UiTheme::brass_u32(240) : UiTheme::sage_u32(215));
        }

        if(clicked)
        {
            weapon_variant_set(gun_type, var_idx, true);
            if(is_primary_tab && gun_id)
            {
                defformatstring(cmd)("nextprimary %s", gun_id);
                execute(cmd);
                if(weapon_variants_allowed() && player1 && player1->state == CS_ALIVE)
                {
                    player1->setprimary(gun_type);
                    player1->setnextprimary(gun_type);
                    if(player1->weaponsel != player1->weapons[gun_type])
                        player1->weaponswitch(player1->weapons[gun_type]);
                }
            }
            else if(weapon_variants_allowed() && player1 && player1->state == CS_ALIVE)
            {
                int target_switch = gun_type;
                if(gun_type == GUN_PISTOL && player1->akimbo) target_switch = GUN_AKIMBO;
                if(target_switch == GUN_KNIFE || target_switch == GUN_PISTOL ||
                   (target_switch == GUN_AKIMBO && player1->akimbo) ||
                   (target_switch == GUN_GRENADE && player1->mag[GUN_GRENADE] > 0))
                {
                    if(player1->weaponsel != player1->weapons[target_switch])
                        player1->weaponswitch(player1->weapons[target_switch]);
                }
            }
        }
        ImGui::PopID();
    }

    void render_modal_armory()
    {
        struct WeaponRow { const char *id; const char *label; int type; };
        static const WeaponRow primaries[] = {
            {"assault", "ASSAULT RIFLE",  GUN_ASSAULT},
            {"subgun",  "SUBMACHINE GUN", GUN_SUBGUN},
            {"carbine", "CARBINE / SCOUT",GUN_CARBINE},
            {"shotgun", "COMBAT SHOTGUN", GUN_SHOTGUN},
            {"sniper",  "PRECISION RIFLE",GUN_SNIPER},
        };
        static const WeaponRow sidearms[] = {
            {"pistol", "SIDEARM",               GUN_PISTOL},
            {"akimbo", "DUAL SIDEARMS (PICKUP)",GUN_AKIMBO},
        };
        static const WeaponRow tactical[] = {
            {"knife",   "MELEE BLADE",       GUN_KNIFE},
            {"grenade", "EXPLOSIVE ORDNANCE",GUN_GRENADE},
        };

        bool b_reb = weaponrebalance != 0;
        if(UiWidgets::draw_toggle("Rebalanced Base Stats (Offline)", &b_reb))
        {
            weaponrebalance = b_reb ? 1 : 0;
            weapon_variants_reapply_live();
        }
        ImGui::Spacing();
        if(UiWidgets::draw_action_button("All Standard", 132.0f * g_ui_scale, false))
            loopi(NUMGUNS) weapon_variant_set(i, 0, true);
        ImGui::SameLine();
        if(UiWidgets::draw_action_button("All Variants", 132.0f * g_ui_scale, false))
            loopi(NUMGUNS) weapon_variant_set(i, 1, true);
        if(!weapon_variants_allowed())
        {
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(UiTheme::brass_v4(0.90f), "  MP uses server stock stats");
        }
        ImGui::Spacing();

        static const char *kArmoryTabs[] = { "Primary", "Sidearms", "Melee & Tactical" };
        UiWidgets::draw_tab_bar("ArmoryTabs", kArmoryTabs, IM_ARRAYSIZE(kArmoryTabs), &g_armory_tab);

        const WeaponRow *rows = primaries;
        int count = IM_ARRAYSIZE(primaries);
        bool is_prim = true;
        if(g_armory_tab == 1)      { rows = sidearms; count = IM_ARRAYSIZE(sidearms); is_prim = false; }
        else if(g_armory_tab == 2) { rows = tactical; count = IM_ARRAYSIZE(tactical); is_prim = false; }

        const float scroll_h = std::max(240.0f * g_ui_scale, ImGui::GetContentRegionAvail().y - 8.0f * g_ui_scale);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
        ImGui::BeginChild("##ArmoryScroll", ImVec2(0.0f, scroll_h), ImGuiChildFlags_None);
        float avail = ImGui::GetContentRegionAvail().x;
        float col_gap = 10.0f * g_ui_scale;
        bool two_cols = (avail >= 440.0f * g_ui_scale);
        float card_w = two_cols ? std::max(140.0f, (avail - col_gap) * 0.5f) : std::max(140.0f, avail);
        for(int r = 0; r < count; r++)
        {
            ImGui::PushFont(g_font_mono, 11.5f * g_font_base_scale);
            ImGui::TextColored(UiTheme::text_dim_v4(0.85f), "%s", rows[r].label);
            ImGui::PopFont();
            render_armory_card(rows[r].type, 0, rows[r].id, is_prim, card_w);
            if(two_cols) ImGui::SameLine(0.0f, col_gap);
            render_armory_card(rows[r].type, 1, rows[r].id, is_prim, card_w);
            ImGui::Spacing();
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

    // -------------------------------------------------------------------------
    // Play / Create Match Modal (Bot Match, Survival, Classic / Local)
    // -------------------------------------------------------------------------
    void render_modal_play()
    {
        static const char *kPlayTabs[] = { "Bot Match", "Bot Survival", "Classic / Local" };
        UiWidgets::draw_tab_bar("PlayMatchTabs", kPlayTabs, IM_ARRAYSIZE(kPlayTabs), &g_play_tab);

        if(g_play_tab == 0)
        {
            UiWidgets::draw_selector("Bot Mode", &g_qm_mode_idx, kBotModesLabel, IM_ARRAYSIZE(kBotModesLabel));
            const char *const *map_list = g_qm_all_maps ? kAllOfficialMaps : kBotMapsVerified;
            const int map_count = g_qm_all_maps ? IM_ARRAYSIZE(kAllOfficialMaps) : IM_ARRAYSIZE(kBotMapsVerified);
            if(g_qm_map_idx >= map_count) g_qm_map_idx = 0;
            UiWidgets::draw_selector("Map", &g_qm_map_idx, map_list, map_count);
            if(UiWidgets::draw_toggle("Include all 44 official maps", &g_qm_all_maps, "unverified waypoints"))
                g_qm_map_idx = 0;
            UiWidgets::draw_selector("Bot Skill", &g_qm_skill_idx, kBotSkillLabels, IM_ARRAYSIZE(kBotSkillLabels));
            UiWidgets::draw_slider_int("Total Bots", &g_qm_bots, 1, 32, "%d");
            UiWidgets::draw_slider_int("Match Length", &g_qm_length_min, 1, 60, "%d min");

            ImGui::Dummy(ImVec2(0.0f, 12.0f * g_ui_scale));
            if(UiWidgets::draw_action_button("DEPLOY BOT MATCH", 210.0f * g_ui_scale, true))
            {
                defformatstring(cmd)(
                    "menuBotGameLength = %d; tmp_mode = %d; tmp_isbotteammode = %d; tmp_botskill = %s; tmp_numbots = %d; tmp_botmap = %s; startbotmap",
                    g_qm_length_min, kBotModesId[g_qm_mode_idx], kBotModesTeam[g_qm_mode_idx],
                    kBotSkills[g_qm_skill_idx], g_qm_bots, map_list[g_qm_map_idx]);
                g_active_modal = MODAL_NONE;
                closemenu(nullptr);
                execute(cmd);
            }
        }
        else if(g_play_tab == 1)
        {
            ImGui::TextColored(UiTheme::text_dim_v4(0.90f), "Hold the arena against escalating bot waves across all 44 official maps.");
            ImGui::Spacing();
            UiWidgets::draw_selector("Survival Map", &g_surv_map_idx, kAllOfficialMaps, IM_ARRAYSIZE(kAllOfficialMaps));
            UiWidgets::draw_segmented("Difficulty", &g_surv_diff_idx, kSurvDiffLabels, IM_ARRAYSIZE(kSurvDiffLabels));

            ImGui::Dummy(ImVec2(0.0f, 12.0f * g_ui_scale));
            if(UiWidgets::draw_action_button("DEPLOY SURVIVAL", 190.0f * g_ui_scale, true))
            {
                defformatstring(cmd)("load_survival; survival %s %d", kAllOfficialMaps[g_surv_map_idx], g_surv_diff_idx);
                g_active_modal = MODAL_NONE;
                closemenu(nullptr);
                execute(cmd);
            }
            ImGui::SameLine();
            if(UiWidgets::draw_action_button("Customize Survival...", 190.0f * g_ui_scale, false))
            {
                g_active_modal = MODAL_NONE;
                g_last_seen_menu = nullptr;
                execute("load_survival; showmenu [Survival Mode - Customize]");
            }
        }
        else
        {
            UiWidgets::draw_selector("Gamemode", &g_cl_mode_idx, kClassicModesLabel, IM_ARRAYSIZE(kClassicModesLabel));
            const int sel_mode = kClassicModesId[g_cl_mode_idx];
            const bool needs_flags = (sel_mode == 5 || sel_mode == 14 || sel_mode == 15);
            const char *const *cl_maps = needs_flags ? kFlagMaps : kAllOfficialMaps;
            const int cl_count = needs_flags ? IM_ARRAYSIZE(kFlagMaps) : IM_ARRAYSIZE(kAllOfficialMaps);
            if(g_cl_map_idx >= cl_count) g_cl_map_idx = 0;
            UiWidgets::draw_selector("Map", &g_cl_map_idx, cl_maps, cl_count);

            ImGui::Dummy(ImVec2(0.0f, 12.0f * g_ui_scale));
            if(UiWidgets::draw_action_button("LAUNCH MODE / MAP", 195.0f * g_ui_scale, true))
            {
                defformatstring(cmd)("afterdisconnect [ kickallbots; mode %d; map %s ]", sel_mode, cl_maps[g_cl_map_idx]);
                g_active_modal = MODAL_NONE;
                closemenu(nullptr);
                execute(cmd);
            }
            ImGui::SameLine();
            if(UiWidgets::draw_action_button("Custom Maps...", 145.0f * g_ui_scale, false))
            {
                g_active_modal = MODAL_NONE;
                g_last_seen_menu = nullptr;
                showmenu("all_custom_maps", true);
            }
            ImGui::SameLine();
            if(UiWidgets::draw_action_button("Watch Demos...", 145.0f * g_ui_scale, false))
            {
                g_active_modal = MODAL_NONE;
                g_last_seen_menu = nullptr;
                execute("showmenu [Play demo]");
            }
        }
    }

    // -------------------------------------------------------------------------
    // Options Modal (Gameplay, Controls, Video, Audio, Diagnostics)
    // -------------------------------------------------------------------------
    void render_options_gameplay()
    {
        UiWidgets::section_header("MOVEMENT & GUNPLAY");
        if(UiWidgets::draw_action_button("Tactical Balanced", 145.0f * g_ui_scale, false)) gunplay_apply_preset(0);
        ImGui::SameLine();
        if(UiWidgets::draw_action_button("Competitive Crisp", 130.0f * g_ui_scale, false)) gunplay_apply_preset(1);
        ImGui::SameLine();
        if(UiWidgets::draw_action_button("Stock AC", 110.0f * g_ui_scale, false)) gunplay_apply_preset(2);
        ImGui::SameLine();
        if(UiWidgets::draw_action_button("Inspect (F)", 115.0f * g_ui_scale, false)) gunplay_trigger_inspect();
        ImGui::Spacing();

        UiWidgets::draw_toggle_int("Modern Feel Engine", &modernfeel);
        UiWidgets::draw_toggle_int("Instant Sprint-Out (Fire / ADS)", &sprintcancelads);
        static const char *kSprintPoses[] = { "Low-Ready", "Tactical Carry" };
        UiWidgets::draw_segmented("Sprint Pose", &sprintstyle, kSprintPoses, IM_ARRAYSIZE(kSprintPoses));
        UiWidgets::draw_slider_float("Sprint Speed", &sprintspeed, 1.0f, 1.65f, "%.2fx");
        UiWidgets::draw_slider_float("Sprint FOV Boost", &sprintfovboost, 0.0f, 12.0f, "%.1f");
        UiWidgets::draw_slider_float("Weapon Switch Speed", &weaponswitchspeed, 0.35f, 1.25f, "%.2fx");
        UiWidgets::draw_toggle_int("Tactical Ground Physics", &codphysics);
        UiWidgets::draw_toggle_int("Tactical Slide (Sprint + C)", &tacticalslide);
        if(tacticalslide)
            UiWidgets::draw_slider_float("Slide Speed Multiplier", &slidespeed, 1.2f, 2.4f, "%.2fx");
        UiWidgets::draw_toggle_int("Auto-Vault Ledges", &autovault);
        UiWidgets::draw_toggle_int("Hit Flinch", &hitflinch);
        UiWidgets::draw_toggle_int("Health Regeneration", &healthregen);
        UiWidgets::draw_toggle_int("Global Headshots", &modernheadshots);
        UiWidgets::draw_toggle_int("Reload Cancel (Sprint / Fire)", &reloadcancel);

        UiWidgets::section_header("HUD & TELEMETRY STRIP");
        UiWidgets::draw_toggle_int("Match Score & Clock Pill", &modernheader);
        UiWidgets::draw_toggle_int("Killfeed (Top-Right)", &modernkillfeed);
        UiWidgets::draw_toggle_inv("UAV Radar (Top-Left)", &hideradar);
        if(!hideradar)
            UiWidgets::draw_slider_int("Radar Zoom Radius", &radarheight, 25, 400, "%d");
        UiWidgets::draw_toggle_int("Grenade Proximity Indicator", &nadewarning);
        UiWidgets::draw_toggle_inv("Directional Damage Arcs", &hidedamageindicator);
        UiWidgets::draw_toggle_int("Crosshair Target Nameplate", &showtargetname);

        static const char *kStatsModes[] = { "Off", "Compact", "Detailed" };
        int stats_idx = std::clamp(showstats, 0, 2);
        if(UiWidgets::draw_segmented("HUD Perf Strip", &stats_idx, kStatsModes, IM_ARRAYSIZE(kStatsModes)))
            showstats = stats_idx;

        static const char *kPerfModes[] = { "FPS", "FPS + 1% Low", "Full Stages" };
        int perf_idx = std::clamp(showperf, 0, 2);
        if(UiWidgets::draw_segmented("Perf Strip Detail", &perf_idx, kPerfModes, IM_ARRAYSIZE(kPerfModes)))
            showperf = perf_idx;

        UiWidgets::section_header("BOT AI");
        UiWidgets::draw_toggle_int("Tactical Bot AI 2.0", &modernbots, "hearing, cover, variants");
    }

    void render_options_controls()
    {
        UiWidgets::section_header("AIM & CAMERA");
        UiWidgets::draw_slider_float("Mouse Sensitivity", &sensitivity, 0.2f, 20.0f, "%.2f");
        if(UiWidgets::draw_slider_float("Field of View (FOV)", &fov, 75.0f, 120.0f, "%.0f"))
            fovchanged();
        UiWidgets::draw_slider_float("Viewmodel FOV", &viewmodelfov, 55.0f, 100.0f, "%.1f");
        UiWidgets::draw_toggle_int("ADS Toggle (Off = Hold RMB)", &adstoggle);
        UiWidgets::draw_toggle_int("Auto Focal ADS Sensitivity", &autoadssens);
        if(!autoadssens)
            UiWidgets::draw_slider_float("ADS Sensitivity Multiplier", &adssensscale, 0.15f, 1.50f, "%.2fx");
        UiWidgets::draw_toggle_int("Right-Handed Viewmodel", &righthanded);

        UiWidgets::section_header("CAMERA & WEAPON FEEL");
        UiWidgets::draw_slider_float("Camera Viewkick", &camviewkick, 0.0f, 2.0f, "%.2f");
        UiWidgets::draw_slider_float("Camera Head-Bob", &cam_bob, 0.0f, 1.5f, "%.2f");
        UiWidgets::draw_slider_float("Camera Strafe Roll", &camrollscale, 0.0f, 2.0f, "%.2f");
        UiWidgets::draw_slider_float("Viewmodel Sway", &vm_sway, 0.0f, 2.5f, "%.2f");
        UiWidgets::draw_slider_float("Viewmodel Bob", &vm_bob, 0.0f, 2.5f, "%.2f");

        UiWidgets::section_header("CROSSHAIR & HIT FEEDBACK");
        UiWidgets::draw_toggle_int("Dynamic 4-Bar Crosshair", &codcrosshair);
        if(ident *cdot = idents ? idents->access("crosshairdot") : nullptr)
        {
            if(cdot->type == ID_VAR && cdot->storage.i)
                UiWidgets::draw_toggle_int("Crosshair Center Dot", cdot->storage.i);
        }
        UiWidgets::draw_toggle_int("Crosshair Bloom", &crosshairbloom);
        UiWidgets::draw_toggle_int("Fade Crosshair on ADS", &crosshairfadeads);
        UiWidgets::draw_toggle_int("Visual Hitmarker", &hitmarker);
        UiWidgets::draw_toggle_int("Hitmarker Sound", &hitmarkersound);
        static const char *kAdsDotModes[] = { "Off", "Reflex / Braced", "All Weapons" };
        UiWidgets::draw_segmented("ADS Center Dot", &adsdot, kAdsDotModes, IM_ARRAYSIZE(kAdsDotModes));

        UiWidgets::section_header("KEYBINDINGS");
        if(UiWidgets::draw_action_button("Configure Keybindings...", 210.0f * g_ui_scale, false))
        {
            g_active_modal = MODAL_NONE;
            g_last_seen_menu = nullptr;
            showmenu("Keyboard", true);
        }
        ImGui::Spacing();
        ImGui::PushFont(g_font_mono, 11.5f * g_font_base_scale);
        ImGui::TextColored(UiTheme::text_dim_v4(0.80f), "[RMB] ADS   [LShift] Sprint   [C/LCtrl] Slide   [E] Quick Melee   [F] Inspect   [B] Armory");
        ImGui::PopFont();
    }

    void render_options_video()
    {
        UiWidgets::section_header("DISPLAY & FRAME PACING");
        if(UiWidgets::draw_toggle_int("V-Sync", &vsync))
            if(glcontext) SDL_GL_SetSwapInterval(vsync);
        UiWidgets::draw_toggle_int("Water Reflections", &waterreflect);
        UiWidgets::draw_toggle_int("Stencil Shadows", &stencilshadow);
        UiWidgets::draw_slider_int("Max FPS (0 = Uncapped)", &maxfps, 0, 500, "%d");
        UiWidgets::draw_slider_int("Minimized FPS Cap", &minimizedfps, 0, 120, "%d");
        ImGui::Spacing();
        if(UiWidgets::draw_action_button("Display Resolutions...", 195.0f * g_ui_scale, false))
        {
            g_active_modal = MODAL_NONE;
            g_last_seen_menu = nullptr;
            showmenu("Display resolutions", true);
        }

        UiWidgets::section_header("SHADERS & VIEWMODELS");
        UiWidgets::draw_toggle_int("glTF 2.0 Skeletal PBR Viewmodels", &gltfviewmodels);
        if(player1 && player1->weaponsel && valid_weapon(player1->weaponsel->type))
        {
            const int wt = player1->weaponsel->type;
            const bool has_glb = gltf_viewmodel_has(wt);
            ImGui::PushFont(g_font_mono, 11.5f * g_font_base_scale);
            ImGui::TextColored(UiTheme::text_dim_v4(0.82f), "  Active Rig: %s (%s)  |  %d tris, %d joints  |  PBR: %s  |  %s",
                               has_glb ? "glTF 2.0" : "MD3",
                               has_glb ? gltf_viewmodel_active_clip_name() : "md3",
                               has_glb ? gltf_viewmodel_triangle_count(wt) : 0,
                               has_glb ? gltf_viewmodel_joint_count(wt) : 0,
                               (has_glb && gltf_viewmodel_has_pbr_maps(wt)) ? "Albedo+Normal+M/R" : "Standard",
                               weapon_variant_get(wt) > 0 ? weapon_variant_model_dir(player1, wt) : "Standard");
            ImGui::PopFont();
        }
        UiWidgets::draw_toggle_int("Modern GLSL 330 World & Character Shaders", &modernshader,
                                   world_shader_is_active() ? "Active" : (modernshader ? "Unsupported" : "FFP"));
        if(modernshader)
        {
            UiWidgets::draw_slider_float("HDR Dynamic Lights Scale", &world_dlights_hdr, 0.0f, 4.0f, "%.2f");
            UiWidgets::draw_slider_float("Surface Micro-Relief", &world_microrelief, 0.0f, 1.5f, "%.2f");
            UiWidgets::draw_slider_float("Character Rim-Light", &model_rimlight, 0.0f, 1.5f, "%.2f");
        }
        UiWidgets::draw_toggle_int("Volumetric Tracers, Shell Casings & Impact FX", &modernfx);
        UiWidgets::draw_slider_int("Max Particle Pool", &maxparticles, 256, 4096, "%d");

        UiWidgets::section_header("HDR POST-PROCESSING");
        ImGui::PushFont(g_font_mono, 11.5f * g_font_base_scale);
        ImGui::TextColored(UiTheme::text_dim_v4(0.82f), "Pipeline: %s  ·  %s  ·  %dx%d",
                           postfx_is_supported() ? (postfx ? "GLSL 330 Active" : "Bypassed") : "Unsupported",
                           postfx_is_hdr() ? "RGBA16F HDR + D24S8" : "RGBA8",
                           postfx_fbo_width(), postfx_fbo_height());
        ImGui::PopFont();
        UiWidgets::draw_toggle_int("Enable FBO Post-FX", &postfx);

        if(postfx)
        {
            static const char *kPfxPresets[] = { "Desert Tactical", "Competitive Sharp", "Clean Ops", "Neutral + FXAA" };
            int p_idx = std::clamp(postfx_preset, 0, 3);
            if(UiWidgets::draw_segmented("Visual Preset", &p_idx, kPfxPresets, IM_ARRAYSIZE(kPfxPresets)))
            {
                postfx_preset = p_idx;
                postfx_apply_preset(p_idx);
            }

            bool b_hdr = postfx_hdr != 0;
            if(UiWidgets::draw_toggle("HDR RGBA16F", &b_hdr)) setvar("postfx_hdr", b_hdr ? 1 : 0, true);
            UiWidgets::draw_toggle_int("FXAA Anti-Aliasing", &postfx_fxaa);
            UiWidgets::draw_toggle_int("Depth SSAO", &postfx_ssao);
            if(postfx_ssao)
            {
                UiWidgets::draw_slider_float("SSAO Strength", &postfx_ssao_strength, 0.0f, 1.5f, "%.2f");
                UiWidgets::draw_slider_float("SSAO Radius", &postfx_ssao_radius, 0.5f, 8.0f, "%.1f");
            }
            UiWidgets::draw_toggle_int("Dual Kawase Bloom", &postfx_bloom);
            if(postfx_bloom)
            {
                UiWidgets::draw_slider_float("Bloom Threshold", &postfx_bloom_threshold, 0.5f, 3.0f, "%.2f");
                UiWidgets::draw_slider_float("Bloom Intensity", &postfx_bloom_intensity, 0.0f, 1.5f, "%.2f");
            }
            UiWidgets::draw_toggle_int("Atmospheric Fog", &postfx_atmo);
            if(postfx_atmo)
                UiWidgets::draw_slider_float("Atmospheric Haze Density", &postfx_atmo_density, 0.0f, 1.5f, "%.2f");
            UiWidgets::draw_toggle_int("ADS Peripheral DoF", &postfx_ads_dof);
            if(postfx_ads_dof)
                UiWidgets::draw_slider_float("ADS DoF Strength", &postfx_ads_dof_strength, 0.0f, 1.0f, "%.2f");
            UiWidgets::draw_toggle_int("Reactive Combat FX", &postfx_reactive);

            ImGui::Spacing();
            if(UiWidgets::draw_collapsible("Color Grading & FilmTweaks", false))
            {
                UiWidgets::draw_toggle_int("Enable FilmTweaks Grading", &postfx_filmtweaks);
                UiWidgets::draw_slider_float("CAS Sharpen", &postfx_sharpen, 0.0f, 1.5f, "%.2f");
                UiWidgets::draw_slider_float("Contrast", &postfx_contrast, 0.6f, 1.6f, "%.2f");
                UiWidgets::draw_slider_float("Brightness", &postfx_brightness, -0.25f, 0.25f, "%.3f");
                UiWidgets::draw_slider_float("Saturation", &postfx_saturation, 0.0f, 1.8f, "%.2f");
                UiWidgets::draw_slider_float("Filmic Shoulder", &postfx_filmic, 0.0f, 1.0f, "%.2f");
                UiWidgets::draw_slider_float("Tactical Vignette", &postfx_vignette, 0.0f, 0.8f, "%.2f");
                UiWidgets::draw_slider_float("Sprint / Slide Motion", &postfx_motion, 0.0f, 1.0f, "%.2f");
                float dark[3]  = { postfx_dark_r,  postfx_dark_g,  postfx_dark_b };
                float light[3] = { postfx_light_r, postfx_light_g, postfx_light_b };
                if(ImGui::ColorEdit3("Shadow Tint", dark, ImGuiColorEditFlags_NoInputs))
                { postfx_dark_r = dark[0]; postfx_dark_g = dark[1]; postfx_dark_b = dark[2]; }
                ImGui::SameLine();
                if(ImGui::ColorEdit3("Highlight Tint", light, ImGuiColorEditFlags_NoInputs))
                { postfx_light_r = light[0]; postfx_light_g = light[1]; postfx_light_b = light[2]; }
            }
        }
    }

    void render_options_audio()
    {
        UiWidgets::section_header("VOLUME & SPATIAL AUDIO");
        if(UiWidgets::draw_slider_int("Master SFX Volume", &soundvol, 0, 255, "%d"))
            audiomgr.setlistenervol(soundvol);
        if(UiWidgets::draw_slider_int("Music Volume", &musicvol, 0, 255, "%d"))
            audiomgr.setmusicvol(musicvol);
        if(UiWidgets::draw_toggle_int("OpenAL Soft HRTF (3D Binaural)", &hrtf,
                                      audiomgr.hrtfactive() ? audiomgr.hrtfspecifier() : "Inactive"))
            audiomgr.applyhrtf();

        UiWidgets::section_header("TACTICAL ACOUSTICS 2.0");
        ImGui::PushFont(g_font_mono, 11.5f * g_font_base_scale);
        ImGui::TextColored(UiTheme::text_dim_v4(0.82f), "EFX: %s  ·  Indoor: %.0f%%  ·  Occluded: %d  ·  Duck: %.2fx",
                           audiomgr_efx_active() ? "Active (EAXReverb + LowPass)" : "Unavailable",
                           audiomgr_room_indoor() * 100.0f,
                           audiomgr_occluded_count(),
                           audiomgr_ducking_gain());
        ImGui::PopFont();

        if(UiWidgets::draw_toggle_int("Modern Audio Mastering & Cues", &modernaudio))
            audiomgr_update_efx_mix();
        UiWidgets::draw_toggle_int("Surface Footsteps", &audio_surface);
        bool b_hb = heartbeat > 0;
        if(UiWidgets::draw_toggle("Low-HP Heartbeat", &b_hb))
            heartbeat = b_hb ? 38 : 0;

        if(UiWidgets::draw_toggle_int("EFX Tactical Room Reverb", &audio_reverb))
            audiomgr_update_efx_mix();
        if(UiWidgets::draw_toggle_int("Dynamic Indoor/Outdoor Probe", &audio_dynreverb))
            audiomgr_update_efx_mix();
        if(audio_reverb && UiWidgets::draw_slider_float("EFX Reverb Mix", &audio_reverb_mix, 0.0f, 0.75f, "%.2f"))
            audiomgr_update_efx_mix();

        UiWidgets::draw_toggle_int("Acoustic Wall Occlusion (Raycast)", &audio_occlusion);
        UiWidgets::draw_toggle_int("Low-HP & Distance Muffle", &audio_muffle);
        UiWidgets::draw_toggle_int("Explosion Ducking", &audio_ducking);

        UiWidgets::section_header("AUDIO CUE TESTER");
        if(UiWidgets::draw_action_button("Test Hitmarker", 145.0f * g_ui_scale, false))
            audiomgr_play_modern_hit(false, false);
        ImGui::SameLine();
        if(UiWidgets::draw_action_button("Test Headshot", 145.0f * g_ui_scale, false))
            audiomgr_play_modern_hit(true, true);
        ImGui::SameLine();
        if(UiWidgets::draw_action_button("Test Armor Break", 155.0f * g_ui_scale, false))
            audiomgr_play_modern_armor_break();
    }

    void render_options_diagnostics(int drawable_w, int drawable_h)
    {
        UiWidgets::section_header("ENGINE PIPELINE FLAGS");
        bool b_precise = preciseclock != 0;
        if(UiWidgets::draw_toggle("High-Res Clock & Sub-ms Pacer", &b_precise))
            setvar("preciseclock", b_precise ? 1 : 0, true);
        UiWidgets::draw_toggle_int("CPU Crosshair Raycast (No glReadPixels)", &fastreaddepth);
        UiWidgets::draw_toggle_int("Dynamic World VBO", &usevbo);
        UiWidgets::draw_toggle_int("Persistent Ring VBO (GL 4.4+)", &usepersistentvbo,
                                   usevbo ? (strips_using_persistent_vbo() ? "GL 4.4 Ring" : "VBO Orphan") : "Client Array");
        UiWidgets::draw_toggle_int("CPU View/Proj Matrices (No glGetFloatv)", &cpumatrices);

        UiWidgets::section_header("LIVE FRAME TELEMETRY");
        const PerfStats &ps = perf_cached_stats();
        ImGui::PushFont(g_font_mono, 13.0f * g_font_base_scale);
        ImGui::TextColored(UiTheme::brass_v4(), "FPS %.1f   ·   1%% LOW %.1f   ·   AVG %.3f ms   ·   P99 %.3f ms   ·   MAX %.3f ms",
                           ps.avg_fps, ps.low1_fps, ps.avg_ms, ps.p99_ms, ps.max_ms);
        ImGui::PopFont();
        ImGui::Spacing();

        const int count = perf_copy_history_ms(g_frametime_hist, 180);
        if(count > 0)
        {
            float plot_max = 16.7f;
            for(int i = 0; i < count; i++) plot_max = std::max(plot_max, g_frametime_hist[i]);
            UiWidgets::draw_frametime_sparkline("diag_ft", g_frametime_hist, count, 64.0f * g_ui_scale, plot_max * 1.1f);
            ImGui::Spacing();
        }

        auto stage_row = [](const char *label, double ms) {
            char vbuf[24];
            std::snprintf(vbuf, sizeof(vbuf), "%.3f ms", ms);
            UiWidgets::draw_keyvalue_row(label, vbuf, false);
        };
        stage_row("Input",               ps.stage_avg_ms[PERF_STAGE_INPUT]);
        stage_row("World + Physics",     ps.stage_avg_ms[PERF_STAGE_WORLD]);
        stage_row("Audio",               ps.stage_avg_ms[PERF_STAGE_AUDIO]);
        stage_row("Render Total",        ps.stage_avg_ms[PERF_STAGE_RENDER]);
        stage_row("  Setup / Matrices",  ps.stage_avg_ms[PERF_STAGE_R_SETUP]);
        stage_row("  World Geometry",    ps.stage_avg_ms[PERF_STAGE_R_WORLD]);
        stage_row("  Models / Shadows",  ps.stage_avg_ms[PERF_STAGE_R_MODELS]);
        stage_row("  Depth / Aim",       ps.stage_avg_ms[PERF_STAGE_READDEPTH]);
        stage_row("  Water / Particles", ps.stage_avg_ms[PERF_STAGE_R_WATER_FX]);
        stage_row("  GLSL Post-FX",      ps.stage_avg_ms[PERF_STAGE_R_POSTFX]);
        stage_row("  HUD / Text",        ps.stage_avg_ms[PERF_STAGE_R_HUD]);
        stage_row("Swap Buffers",        ps.stage_avg_ms[PERF_STAGE_SWAP]);
        stage_row("Frame Pacer",         ps.stage_avg_ms[PERF_STAGE_PACE]);

        UiWidgets::section_header("SYSTEM & BACKEND INFO");
        ImGui::PushFont(g_font_mono, 12.0f * g_font_base_scale);
        ImGui::TextColored(UiTheme::text_dim_v4(0.88f), "Renderer: %s", (const char *)glGetString(GL_RENDERER));
        ImGui::TextColored(UiTheme::text_dim_v4(0.88f), "OpenGL: %s (GLAD %d.%d)  ·  Drawable: %dx%d  ·  SwapInterval: %d",
                           (const char *)glGetString(GL_VERSION), GLVersion.major, GLVersion.minor,
                           drawable_w, drawable_h, SDL_GL_GetSwapInterval());
        ImGui::TextColored(UiTheme::text_dim_v4(0.88f), "Audio: HRTF %s (%s)  ·  EFX %s  ·  Dlights: %d  ·  PostFX: %s",
                           audiomgr.hrtfactive() ? "Active" : "Off", audiomgr.hrtfspecifier(),
                           audiomgr_efx_active() ? "Active" : "Off",
                           world_shader_active_dlights(),
                           postfx_is_hdr() ? "RGBA16F" : "RGBA8");
        ImGui::PopFont();

        ImGui::Spacing();
        if(UiWidgets::draw_collapsible("Advanced Viewmodel & Sight Alignment (Dev Tuning)", false))
        {
            UiWidgets::draw_slider_float("Global Hip X (Right)",   &vm_hip_x, -0.5f, 0.5f, "%.3f");
            UiWidgets::draw_slider_float("Global Hip Y (Forward)", &vm_hip_y, -0.5f, 0.5f, "%.3f");
            UiWidgets::draw_slider_float("Global Hip Z (Up)",      &vm_hip_z, -0.5f, 0.5f, "%.3f");
            UiWidgets::draw_slider_float("Global ADS X (Right)",   &vm_ads_x, -0.5f, 0.5f, "%.3f");
            UiWidgets::draw_slider_float("Global ADS Y (Forward)", &vm_ads_y, -0.5f, 0.5f, "%.3f");
            UiWidgets::draw_slider_float("Global ADS Z (Up)",      &vm_ads_z, -0.5f, 0.5f, "%.3f");

            if(player1 && player1->weaponsel && valid_weapon(player1->weaponsel->type))
            {
                GunplayWeaponSpec &sp = gunplay_get_spec(player1->weaponsel->type);
                ImGui::Spacing();
                ImGui::PushFont(g_font_mono, 12.0f * g_font_base_scale);
                ImGui::TextColored(UiTheme::brass_v4(), "Active Weapon: %s (ADS=%.2f  Sprint=%.2f)",
                                   sp.label, gunplay_ads_alpha(), gunplay_sprint_alpha());
                ImGui::PopFont();
                UiWidgets::draw_slider_float("Weapon ADS FOV Scale",   &sp.ads_fov_scale,   0.40f, 1.0f,  "%.2f");
                UiWidgets::draw_slider_float("Weapon ADS Speed",       &sp.ads_speed,       5.0f,  25.0f, "%.1f");
                UiWidgets::draw_slider_float("Weapon ADS Spread Mult", &sp.ads_spread_mult, 0.01f, 1.0f,  "%.2f");
                UiWidgets::draw_slider_float("Weapon ADS Offset X",    &sp.ads_offset.x,   -0.8f,  0.5f,  "%.3f");
                UiWidgets::draw_slider_float("Weapon ADS Offset Y",    &sp.ads_offset.y,   -0.6f,  0.6f,  "%.3f");
                UiWidgets::draw_slider_float("Weapon ADS Offset Z",    &sp.ads_offset.z,   -0.4f,  0.6f,  "%.3f");
                UiWidgets::draw_slider_float("Weapon ADS Yaw",         &sp.ads_angles.x,   -25.0f, 25.0f, "%.1f");
                UiWidgets::draw_slider_float("Weapon ADS Pitch",       &sp.ads_angles.y,   -25.0f, 25.0f, "%.1f");
                UiWidgets::draw_slider_float("Weapon ADS Roll",        &sp.ads_angles.z,   -25.0f, 25.0f, "%.1f");
            }
        }

        ImGui::Spacing();
        if(UiWidgets::draw_collapsible("Bot AI Live Telemetry (Dev)", false))
        {
            UiWidgets::draw_toggle_int("3D Bot AI Debug Tags (Session Only)", &botai_debug);
            if(bots.length() == 0)
            {
                ImGui::TextColored(UiTheme::text_dim_v4(0.85f), "No active bots in the current session.");
            }
            else
            {
                loopv(bots)
                {
                    botent *b = bots[i];
                    if(!b || !b->pBot) continue;
                    char rhs[96];
                    std::snprintf(rhs, sizeof(rhs), "%s  ·  %d HP  ·  %s [V%d]",
                                  b->state == CS_ALIVE ? (b->pBot->m_szTacticalState ? b->pBot->m_szTacticalState : "NAV") : "DEAD",
                                  b->health,
                                  weapon_variant_short_label(b, b->gunselect),
                                  b->pBot->m_iBotVariant);
                    UiWidgets::draw_keyvalue_row(b->name, rhs, false);
                }
            }
        }
    }

    void render_modal_options(int drawable_w, int drawable_h)
    {
        static const char *kOptTabs[] = {
            "Gameplay",
            "Controls",
            "Video",
            "Audio",
            "Diagnostics"
        };
        g_options_tab = std::clamp(g_options_tab, 0, int(IM_ARRAYSIZE(kOptTabs)) - 1);
        g_force_options_tab = false;
        UiWidgets::draw_tab_bar("UnifiedOptionsTabs", kOptTabs, IM_ARRAYSIZE(kOptTabs), &g_options_tab);

        const float scroll_h = std::max(240.0f * g_ui_scale, ImGui::GetContentRegionAvail().y - 6.0f * g_ui_scale);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
        ImGui::BeginChild("##OptTabScroll", ImVec2(0.0f, scroll_h), ImGuiChildFlags_None);
        switch(g_options_tab)
        {
            case 0: render_options_gameplay(); break;
            case 1: render_options_controls(); break;
            case 2: render_options_video(); break;
            case 3: render_options_audio(); break;
            case 4: render_options_diagnostics(drawable_w, drawable_h); break;
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

    // -------------------------------------------------------------------------
    // Editorial Left-Rail Menu Shell
    // -------------------------------------------------------------------------
    void draw_menu_backdrop(ImDrawList *dl, float w, float h, bool is_main_shell)
    {
        if(is_main_shell && g_tex_menu_bg && g_tex_menu_bg != notexture && g_tex_menu_bg->id &&
           g_tex_menu_bg->xs > 0 && g_tex_menu_bg->ys > 0)
        {
            const float img_aspect = float(g_tex_menu_bg->xs) / float(g_tex_menu_bg->ys);
            const float scr_aspect = w / std::max(1.0f, h);
            ImVec2 uv0(0.0f, 0.0f), uv1(1.0f, 1.0f);
            if(scr_aspect > img_aspect)
            {
                float crop = 0.5f * (1.0f - img_aspect / scr_aspect);
                uv0.y = crop; uv1.y = 1.0f - crop;
            }
            else if(scr_aspect < img_aspect)
            {
                float crop = 0.5f * (1.0f - scr_aspect / img_aspect);
                uv0.x = crop; uv1.x = 1.0f - crop;
            }
            dl->AddImage((ImTextureID)(intptr_t)g_tex_menu_bg->id, ImVec2(0.0f, 0.0f), ImVec2(w, h), uv0, uv1);
            // Soft left-side atmospheric scrim fading smoothly to clear
            dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(w * 0.55f, h),
                                        UiTheme::canvas_u32(175), UiTheme::canvas_u32(0),
                                        UiTheme::canvas_u32(0),   UiTheme::canvas_u32(185));
        }
        else
        {
            // Pause / fallback atmospheric scrim
            dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(w * 0.52f, h),
                                        UiTheme::canvas_u32(232), UiTheme::canvas_u32(165),
                                        UiTheme::canvas_u32(165), UiTheme::canvas_u32(236));
            dl->AddRectFilled(ImVec2(w * 0.52f, 0.0f), ImVec2(w, h), UiTheme::canvas_u32(165));
        }
    }

    // -------------------------------------------------------------------------
    // Generic Native Submenu Renderer (Server Browser, Demos, Map Editor, etc.)
    // -------------------------------------------------------------------------
    void render_modal_generic(gmenu *m)
    {
        if(!m) return;
        std::string clean_hdr, clean_foot, clean_txt, clean_right, clean_val;

        if(m->header && m->header[0])
        {
            strip_ac_markup(m->header, clean_hdr);
            if(!clean_hdr.empty())
            {
                ImGui::PushFont(g_font_mono, 12.0f * g_font_base_scale);
                ImGui::TextColored(UiTheme::text_dim_v4(0.90f), "%s", clean_hdr.c_str());
                ImGui::PopFont();
                ImGui::Spacing();
            }
        }

        if(m->items.length() > 12)
        {
            ImGui::SetNextItemWidth(260.0f * g_ui_scale);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
            ImGui::PushStyleColor(ImGuiCol_FrameBg, UiTheme::bg_surface(0.90f));
            ImGui::InputTextWithHint("##GenericMenuFilter", "Filter items...", g_generic_filter, sizeof(g_generic_filter));
            ImGui::PopStyleColor();
            ImGui::PopStyleVar();
            ImVec2 fmin = ImGui::GetItemRectMin(), fmax = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddLine(ImVec2(fmin.x, fmax.y), ImVec2(fmax.x, fmax.y),
                                                ImGui::IsItemActive() ? UiTheme::brass_u32(220) : UiTheme::hairline_u32(180), 1.0f);
            if(g_generic_filter[0])
            {
                ImGui::SameLine();
                if(UiWidgets::draw_action_button("Clear", 68.0f * g_ui_scale, false))
                    g_generic_filter[0] = '\0';
            }
            ImGui::Spacing();
        }

        const float foot_h = (m->hasdesc || (m->footer && m->footer[0])) ? (28.0f * g_ui_scale) : 0.0f;
        const float scroll_h = std::max(180.0f * g_ui_scale, ImGui::GetContentRegionAvail().y - foot_h - 8.0f * g_ui_scale);
        std::string active_desc;
        if(m->items.inrange(m->menusel) && m->items[m->menusel]->getdesc())
            strip_ac_markup(m->items[m->menusel]->getdesc(), active_desc);

        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
        ImGui::BeginChild("##GenericMenuScroll", ImVec2(0.0f, scroll_h), ImGuiChildFlags_None);
        bool prev_empty = true;
        int rendered_items = 0;
        loopv(m->items)
        {
            ModernMenuItemInfo info;
            if(!modern_gmenu_inspect_item(m->items[i], info)) continue;

            const char *raw = info.text ? info.text : "";
            const char *nl = std::strchr(raw, '\n');
            if(nl)
            {
                std::string left_raw(raw, nl);
                strip_ac_markup(left_raw.c_str(), clean_txt, true);
                strip_ac_markup(nl + 1, clean_right);
            }
            else
            {
                strip_ac_markup(raw, clean_txt, true);
                clean_right.clear();
            }

            // Replace raw tabs for display/filter check cleanly while remembering tab split
            std::string flat_txt = clean_txt;
            for(char &c : flat_txt) if(c == '\t') c = ' ';

            if(g_generic_filter[0])
            {
                if(!str_icontains(flat_txt.c_str(), g_generic_filter) &&
                   !str_icontains(clean_right.c_str(), g_generic_filter))
                    continue;
            }

            if(flat_txt.empty() && clean_right.empty() && info.type == mitem::TYPE_MANUAL)
            {
                if(!prev_empty)
                {
                    ImDrawList *dl = ImGui::GetWindowDrawList();
                    ImVec2 sp = ImGui::GetCursorScreenPos();
                    UiWidgets::draw_hairline_fade(dl, sp.x, sp.x + ImGui::GetContentRegionAvail().x, sp.y + 4.0f * g_ui_scale, 130);
                    ImGui::Dummy(ImVec2(0.0f, 9.0f * g_ui_scale));
                }
                prev_empty = true;
                continue;
            }
            prev_empty = false;
            rendered_items++;

            ImGui::PushID(i);
            if(info.greyedout) ImGui::BeginDisabled(true);

            switch(info.type)
            {
                case mitem::TYPE_CHECKBOX:
                {
                    bool v = info.checked;
                    if(UiWidgets::draw_toggle(flat_txt.c_str(), &v))
                        modern_gmenu_activate_item(m, i);
                    break;
                }
                case mitem::TYPE_SLIDER:
                {
                    int v = info.slider_val;
                    strip_ac_markup(info.value_str ? info.value_str : "", clean_val);
                    if(UiWidgets::draw_slider_int(flat_txt.c_str(), &v, info.slider_min, std::max(info.slider_min, info.slider_max), "%d"))
                        modern_gmenu_set_slider(m, i, v);
                    if(!clean_val.empty())
                    {
                        ImGui::PushFont(g_font_mono, 11.5f * g_font_base_scale);
                        ImGui::TextColored(UiTheme::brass_v4(0.85f), "  %s", clean_val.c_str());
                        ImGui::PopFont();
                    }
                    break;
                }
                case mitem::TYPE_TEXTINPUT:
                {
                    char buf[260] = {};
                    if(info.value_str) std::snprintf(buf, sizeof(buf), "%s", info.value_str);
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(flat_txt.c_str());
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(260.0f * g_ui_scale);
                    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
                    ImGui::PushStyleColor(ImGuiCol_FrameBg, UiTheme::bg_surface(0.92f));
                    ImGuiInputTextFlags iflags = ImGuiInputTextFlags_EnterReturnsTrue;
                    if(info.hide_input) iflags |= ImGuiInputTextFlags_Password;
                    bool committed = ImGui::InputText("##gtxt", buf, sizeof(buf), iflags);
                    ImGui::PopStyleColor();
                    ImGui::PopStyleVar();
                    ImVec2 imin = ImGui::GetItemRectMin(), imax = ImGui::GetItemRectMax();
                    ImGui::GetWindowDrawList()->AddLine(ImVec2(imin.x, imax.y), ImVec2(imax.x, imax.y),
                                                        ImGui::IsItemActive() ? UiTheme::brass_u32(220) : UiTheme::hairline_u32(180), 1.0f);
                    if(committed || ImGui::IsItemDeactivatedAfterEdit())
                    {
                        modern_gmenu_set_text(m, i, buf);
                        if(committed && i == m->items.length() - 1)
                        {
                            modern_gmenu_activate_item(m, i);
                            ImGui::PopID();
                            goto done_generic_loop;
                        }
                    }
                    break;
                }
                case mitem::TYPE_KEYINPUT:
                {
                    strip_ac_markup(info.value_str ? info.value_str : "?", clean_val);
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(flat_txt.c_str());
                    ImGui::SameLine(std::max(180.0f * g_ui_scale, ImGui::GetContentRegionAvail().x - 190.0f * g_ui_scale));
                    const char *klbl = info.key_capturing ? "[Press Key / ESC]" : clean_val.c_str();
                    if(UiWidgets::draw_action_button(klbl, 184.0f * g_ui_scale, info.key_capturing))
                        modern_gmenu_activate_item(m, i);
                    break;
                }
                default: // TYPE_MANUAL
                {
                    if(!info.has_action)
                    {
                        ImGui::PushFont(g_font_display, 13.5f * g_font_base_scale);
                        ImGui::TextColored(UiTheme::brass_v4(0.90f), "%s", flat_txt.c_str());
                        ImGui::PopFont();
                        if(!clean_right.empty())
                        {
                            ImGui::SameLine();
                            ImGui::TextColored(UiTheme::text_dim_v4(0.85f), "  %s", clean_right.c_str());
                        }
                    }
                    else
                    {
                        const float row_w = ImGui::GetContentRegionAvail().x;
                        const float row_h = 26.0f * g_ui_scale;
                        ImVec2 p0 = ImGui::GetCursorScreenPos();
                        ImVec2 p1(p0.x + row_w, p0.y + row_h);
                        bool clicked = ImGui::InvisibleButton("##gm_row", ImVec2(row_w, row_h));
                        bool hovered = ImGui::IsItemHovered();
                        const float hov_t = anim_state(ImGui::GetItemID(), hovered ? 1.0f : 0.0f, 16.0f);
                        ImDrawList *dl = ImGui::GetWindowDrawList();

                        if(hov_t > 0.01f)
                        {
                            dl->AddRectFilled(p0, p1, UiTheme::elevated_u32(int(hov_t * 175.0f)), 2.0f);
                            dl->AddRectFilled(p0, ImVec2(p0.x + 2.0f * g_ui_scale, p1.y), UiTheme::brass_u32(int(hov_t * 245.0f)));
                        }
                        dl->AddLine(ImVec2(p0.x, p1.y), ImVec2(p1.x, p1.y), UiTheme::hairline_u32(60), 1.0f);

                        ImU32 fg = info.greyedout ? UiTheme::text_dim_u32(130)
                                                  : lerp_col_u32(UiTheme::text_hi_u32(230), UiTheme::brass_u32(255), hov_t);
                        const float fs = 14.5f * g_ui_scale;

                        // Align tab-delimited columns (e.g., server browser rows) cleanly without "|" clutter
                        if(clean_txt.find('\t') != std::string::npos)
                        {
                            float cx = p0.x + 10.0f * g_ui_scale;
                            size_t start = 0;
                            int col_idx = 0;
                            static const float kTabWidths[] = { 46.0f, 54.0f, 56.0f, 56.0f };
                            while(start <= clean_txt.size())
                            {
                                size_t tab = clean_txt.find('\t', start);
                                std::string seg = (tab == std::string::npos)
                                    ? clean_txt.substr(start)
                                    : clean_txt.substr(start, tab - start);
                                while(!seg.empty() && seg.front() == ' ') seg.erase(seg.begin());
                                if(!seg.empty())
                                {
                                    bool is_meta = (tab != std::string::npos);
                                    ImFont *cf = is_meta ? g_font_mono : g_font_ui;
                                    float cfs  = is_meta ? (12.5f * g_ui_scale) : fs;
                                    ImVec2 ssz = cf->CalcTextSizeA(cfs, FLT_MAX, 0.0f, seg.c_str());
                                    dl->AddText(cf, cfs, ImVec2(cx, p0.y + (row_h - ssz.y) * 0.5f),
                                                is_meta && !hovered ? UiTheme::text_dim_u32(225) : fg, seg.c_str());
                                }
                                if(tab == std::string::npos) break;
                                float step = (col_idx < 4 ? kTabWidths[col_idx] : 72.0f) * g_ui_scale;
                                cx += step;
                                col_idx++;
                                start = tab + 1;
                            }
                        }
                        else
                        {
                            ImVec2 tsz = g_font_ui->CalcTextSizeA(fs, FLT_MAX, 0.0f, flat_txt.c_str());
                            dl->AddText(g_font_ui, fs, ImVec2(p0.x + 10.0f * g_ui_scale, p0.y + (row_h - tsz.y) * 0.5f),
                                        fg, flat_txt.c_str());
                        }

                        if(!clean_right.empty())
                        {
                            const float rfs = 12.5f * g_ui_scale;
                            ImVec2 rsz = g_font_mono->CalcTextSizeA(rfs, FLT_MAX, 0.0f, clean_right.c_str());
                            dl->AddText(g_font_mono, rfs,
                                        ImVec2(p1.x - rsz.x - 10.0f * g_ui_scale, p0.y + (row_h - rsz.y) * 0.5f),
                                        UiTheme::text_dim_u32(210), clean_right.c_str());
                        }
                        if(clicked)
                        {
                            modern_gmenu_activate_item(m, i);
                            ImGui::PopID();
                            goto done_generic_loop;
                        }
                    }
                    break;
                }
            }

            if(ImGui::IsItemHovered() && info.desc && info.desc[0])
                strip_ac_markup(info.desc, active_desc);
            if(info.greyedout) ImGui::EndDisabled();
            ImGui::PopID();
        }
    done_generic_loop:
        if(rendered_items == 0)
        {
            ImGui::Spacing();
            ImGui::TextColored(UiTheme::text_dim_v4(0.85f),
                               g_generic_filter[0] ? "No items match the current filter." : "No items available.");
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();

        if(foot_h > 0.0f)
        {
            ImDrawList *dl = ImGui::GetWindowDrawList();
            ImVec2 fp = ImGui::GetCursorScreenPos();
            dl->AddLine(fp, ImVec2(fp.x + ImGui::GetContentRegionAvail().x, fp.y), UiTheme::hairline_u32(150), 1.0f);
            ImGui::Dummy(ImVec2(0.0f, 4.0f * g_ui_scale));
            ImGui::PushFont(g_font_mono, 12.0f * g_font_base_scale);
            if(!active_desc.empty())
                ImGui::TextColored(UiTheme::text_dim_v4(0.90f), "%s", active_desc.c_str());
            else if(m->footer && m->footer[0])
            {
                strip_ac_markup(m->footer, clean_foot);
                if(!clean_foot.empty()) ImGui::TextColored(UiTheme::text_dim_v4(0.90f), "%s", clean_foot.c_str());
            }
            ImGui::PopFont();
        }
    }

    void render_unified_menu(float w, float h, const char *mname)
    {
        ensure_brand_textures();

        if(curmenu != g_last_seen_menu)
        {
            const bool prev_was_main = (g_last_seen_menu && g_last_seen_menu->name && !strcmp(g_last_seen_menu->name, "main"));
            const bool keep_main_bg = prev_was_main || g_main_backdrop_ctx;
            g_last_seen_menu = curmenu;
            if(!strcmp(mname, "Weapons"))
            {
                g_active_modal = MODAL_ARMORY;
                g_modal_standalone = true;
                g_main_backdrop_ctx = keep_main_bg;
            }
            else if(!strcmp(mname, "Settings"))
            {
                g_active_modal = MODAL_OPTIONS;
                g_modal_standalone = true;
                g_main_backdrop_ctx = keep_main_bg;
                if(!g_force_options_tab) g_options_tab = 0;
            }
            else if(!strcmp(mname, "singleplayer"))
            {
                g_active_modal = MODAL_PLAY;
                g_modal_standalone = true;
                g_main_backdrop_ctx = keep_main_bg;
            }
            else if(!is_primary_shell_or_builtin(mname))
            {
                g_active_modal = MODAL_GENERIC;
                g_modal_standalone = true;
                g_main_backdrop_ctx = keep_main_bg;
                if(curmenu != g_last_generic_menu)
                {
                    g_last_generic_menu = curmenu;
                    g_generic_filter[0] = '\0';
                }
            }
            else
            {
                g_modal_standalone = false;
                g_main_backdrop_ctx = !strcmp(mname, "main");
                if(!g_force_options_tab) g_active_modal = MODAL_NONE;
            }
        }

        // Compact floating radio/hotkey panel (e.g. voicecom on V)
        if(curmenu && curmenu->hotkeys)
        {
            std::string clean_title;
            strip_ac_markup(curmenu->title ? curmenu->title : curmenu->name, clean_title);
            const float hk_w = 260.0f * g_ui_scale;
            ImGui::SetNextWindowPos(ImVec2(28.0f * g_ui_scale, h * 0.36f), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(hk_w, 0.0f), ImGuiCond_Always);
            ImGuiWindowFlags hk_flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize;
            ImGui::PushStyleColor(ImGuiCol_WindowBg, UiTheme::bg_canvas(0.86f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.173f, 0.208f, 0.188f, 0.65f));
            if(ImGui::Begin("##UnifiedHotkeyMenu", nullptr, hk_flags))
            {
                ImGui::PushFont(g_font_display, 14.0f * g_font_base_scale);
                ImGui::TextColored(UiTheme::brass_v4(), "%s", clean_title.empty() ? "COMMAND" : clean_title.c_str());
                ImGui::PopFont();
                ImDrawList *dl = ImGui::GetWindowDrawList();
                ImVec2 lp = ImGui::GetCursorScreenPos();
                dl->AddLine(lp, ImVec2(lp.x + ImGui::GetContentRegionAvail().x, lp.y), UiTheme::hairline_u32(160), 1.0f);
                ImGui::Dummy(ImVec2(0.0f, 4.0f * g_ui_scale));
                std::string clean_item;
                loopv(curmenu->items)
                {
                    ModernMenuItemInfo info;
                    if(!modern_gmenu_inspect_item(curmenu->items[i], info)) continue;
                    strip_ac_markup(info.text, clean_item);
                    if(clean_item.empty()) continue;
                    if(info.greyedout) ImGui::TextColored(UiTheme::text_dim_v4(0.55f), "%s", clean_item.c_str());
                    else ImGui::TextUnformatted(clean_item.c_str());
                }
            }
            ImGui::End();
            ImGui::PopStyleColor(2);
            return;
        }

        const bool is_main_shell = !strcmp(mname, "main") || g_main_backdrop_ctx;
        const bool is_admin_menu = !strcmp(mname, "In-game admin");
        const bool in_match = !is_main_shell;

        draw_menu_backdrop(ImGui::GetBackgroundDrawList(), w, h, is_main_shell);

        // ---------------------------------------------------------------------
        // Editorial Left-Rail Navigation
        // ---------------------------------------------------------------------
        const float nav_x = std::min(48.0f * g_ui_scale, w * 0.04f);
        const float nav_w = std::min(296.0f * g_ui_scale, w * 0.30f);
        const float nav_y = 48.0f * g_ui_scale;
        const float nav_h = h - 84.0f * g_ui_scale;

        ImGui::SetNextWindowPos(ImVec2(nav_x, nav_y), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(nav_w, nav_h), ImGuiCond_Always);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));

        ImGuiWindowFlags nav_flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                     ImGuiWindowFlags_NoScrollbar;
        if(ImGui::Begin("##UnifiedLeftNav", nullptr, nav_flags))
        {
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float emblem_sz = 46.0f * g_ui_scale;
            ImVec2 ep0 = ImGui::GetCursorScreenPos();
            float bx = ep0.x;
            if(g_tex_emblem && g_tex_emblem != notexture && g_tex_emblem->id)
            {
                dl->AddImage((ImTextureID)(intptr_t)g_tex_emblem->id, ep0, ImVec2(ep0.x + emblem_sz, ep0.y + emblem_sz));
                bx += emblem_sz + 14.0f * g_ui_scale;
            }
            draw_shadow_text(dl, g_font_display, 21.0f * g_ui_scale, ImVec2(bx, ep0.y + 1.0f * g_ui_scale),
                             UiTheme::text_hi_u32(255), "ASSAULTCUBE");
            draw_shadow_text(dl, g_font_mono, 11.5f * g_ui_scale, ImVec2(bx, ep0.y + 24.0f * g_ui_scale),
                             UiTheme::brass_u32(240), "SECOND ASSAULT");

            const char *rawmap = getclientmap();
            char status_line[96];
            if(in_match)
                std::snprintf(status_line, sizeof(status_line), "%s  //  %s", modestr(gamemode, false), (rawmap && rawmap[0]) ? rawmap : "ac_avenue");
            else
                std::snprintf(status_line, sizeof(status_line), "GLSL 330  //  %s  //  %s",
                              postfx_is_hdr() ? "HDR16F" : "LDR",
                              audiomgr.hrtfactive() ? "HRTF" : "EFX");
            draw_shadow_text(dl, g_font_mono, 10.5f * g_ui_scale, ImVec2(bx, ep0.y + 39.0f * g_ui_scale),
                             UiTheme::text_dim_u32(200), status_line);

            ImGui::Dummy(ImVec2(nav_w - 16.0f * g_ui_scale, emblem_sz + 20.0f * g_ui_scale));
            UiWidgets::draw_hairline_fade(dl, ep0.x, ep0.x + nav_w - 16.0f * g_ui_scale,
                                          ep0.y + emblem_sz + 14.0f * g_ui_scale, 175);
            ImGui::Spacing();

            if(in_match)
            {
                if(UiWidgets::draw_nav_button("nav_resume", "RESUME MATCH", "ESC", false, true))
                {
                    g_active_modal = MODAL_NONE;
                    closemenu(nullptr);
                }
                ImGui::Spacing();
            }

            if(UiWidgets::draw_nav_button("nav_play", "DEPLOY / MATCH", "", g_active_modal == MODAL_PLAY, !in_match))
            {
                g_modal_standalone = false;
                g_active_modal = (g_active_modal == MODAL_PLAY) ? MODAL_NONE : MODAL_PLAY;
            }
            if(UiWidgets::draw_nav_button("nav_servers", "FIND SERVERS", "", g_active_modal == MODAL_GENERIC && !strcmp(mname, "multiplayer")))
            {
                g_active_modal = MODAL_NONE;
                g_last_seen_menu = nullptr;
                showmenu("multiplayer", true);
            }
            if(UiWidgets::draw_nav_button("nav_armory", "ARMORY", "B", g_active_modal == MODAL_ARMORY))
            {
                g_modal_standalone = false;
                g_active_modal = (g_active_modal == MODAL_ARMORY) ? MODAL_NONE : MODAL_ARMORY;
            }
            if(UiWidgets::draw_nav_button("nav_options", "OPTIONS", "", g_active_modal == MODAL_OPTIONS))
            {
                g_modal_standalone = false;
                g_active_modal = (g_active_modal == MODAL_OPTIONS) ? MODAL_NONE : MODAL_OPTIONS;
            }

            ImGui::Spacing();
            ImVec2 sp1 = ImGui::GetCursorScreenPos();
            UiWidgets::draw_hairline_fade(dl, sp1.x, sp1.x + nav_w * 0.72f, sp1.y, 130);
            ImGui::Dummy(ImVec2(0.0f, 8.0f * g_ui_scale));

            if(in_match)
            {
                if(UiWidgets::draw_nav_button("nav_team", "SWITCH TEAM", "", false))
                {
                    g_active_modal = MODAL_NONE;
                    closemenu(nullptr);
                    execute("changeteam");
                }
                if(UiWidgets::draw_nav_button("nav_spec", "SPECTATE", "", false))
                {
                    g_active_modal = MODAL_NONE;
                    closemenu(nullptr);
                    execute("spectate");
                }
                if(is_admin_menu)
                {
                    if(UiWidgets::draw_nav_button("nav_adm_mode", "ADMIN: MODE / MAP", "", false))
                    {
                        g_active_modal = MODAL_NONE;
                        closemenu(nullptr);
                        showmenu("Gamemode", true);
                    }
                    if(UiWidgets::draw_nav_button("nav_adm_kick", "ADMIN: KICK / BAN", "", false))
                    {
                        g_active_modal = MODAL_NONE;
                        closemenu(nullptr);
                        showmenu("kick/ban", true);
                    }
                }
                if(multiplayer(NULL))
                {
                    if(UiWidgets::draw_nav_button("nav_disc", "DISCONNECT", "", false))
                    {
                        g_active_modal = MODAL_NONE;
                        closemenu(nullptr);
                        execute("disconnect");
                    }
                }
                ImGui::Spacing();
            }

            if(UiWidgets::draw_nav_button("nav_editor", "MAP EDITOR", "", g_active_modal == MODAL_GENERIC && !strcmp(mname, "editing")))
            {
                g_active_modal = MODAL_NONE;
                g_last_seen_menu = nullptr;
                execute("allow_quick_edit 1; if (! $editing) [ edittoggle ]; showmenu editing");
            }
            if(UiWidgets::draw_nav_button("nav_demos", "WATCH DEMOS", "", g_active_modal == MODAL_GENERIC && !strcmp(mname, "Play demo")))
            {
                g_active_modal = MODAL_NONE;
                g_last_seen_menu = nullptr;
                execute("showmenu [Play demo]");
            }
            if(UiWidgets::draw_nav_button("nav_diag", "TELEMETRY", "P / F10", false))
            {
                g_active_modal = MODAL_NONE;
                closemenu(nullptr);
                execute("toggledevui");
            }

            ImGui::Spacing();
            ImVec2 sp2 = ImGui::GetCursorScreenPos();
            UiWidgets::draw_hairline_fade(dl, sp2.x, sp2.x + nav_w * 0.72f, sp2.y, 130);
            ImGui::Dummy(ImVec2(0.0f, 8.0f * g_ui_scale));

            if(UiWidgets::draw_nav_button("nav_quit", "QUIT", "", false))
                execute("quit");

            // Minimalist bottom status line
            const float footer_y = nav_h - 32.0f * g_ui_scale;
            if(ImGui::GetCursorPosY() < footer_y) ImGui::SetCursorPosY(footer_y);
            ImGui::PushFont(g_font_mono, 10.0f * g_font_base_scale);
            ImGui::TextColored(UiTheme::text_dim_v4(0.68f), "[B] ARMORY  [F] INSPECT  [P] TELEMETRY");
            ImGui::PopFont();
        }
        ImGui::End();
        ImGui::PopStyleColor(2);

        // ---------------------------------------------------------------------
        // Active Right-Side Content Panel (Translucent Glass + 1px Hairline)
        // ---------------------------------------------------------------------
        if(g_active_modal != MODAL_NONE)
        {
            const float mod_x = nav_x + nav_w + 28.0f * g_ui_scale;
            const float mod_w = std::max(320.0f, std::min(w - mod_x - 36.0f * g_ui_scale, 860.0f * g_ui_scale));
            const float mod_h = std::min(h - 84.0f * g_ui_scale, 660.0f * g_ui_scale);
            const float mod_y = (h - mod_h) * 0.5f;

            ImGui::SetNextWindowPos(ImVec2(mod_x, mod_y), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(mod_w, mod_h), ImGuiCond_Always);

            ImGuiWindowFlags mod_flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                         ImGuiWindowFlags_NoScrollbar;
            ImGui::PushStyleColor(ImGuiCol_WindowBg, UiTheme::bg_canvas(0.88f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.173f, 0.208f, 0.188f, 0.65f));
            if(ImGui::Begin("##UnifiedModalPanel", nullptr, mod_flags))
            {
                std::string generic_title;
                if(g_active_modal == MODAL_GENERIC && curmenu)
                {
                    strip_ac_markup(curmenu->title ? curmenu->title : curmenu->name, generic_title);
                    if(generic_title.empty()) generic_title = "SUBMENU";
                }
                const char *title = (g_active_modal == MODAL_PLAY)    ? "DEPLOY  //  MATCH SETUP" :
                                    (g_active_modal == MODAL_ARMORY)  ? "ARMORY  //  LOADOUT" :
                                    (g_active_modal == MODAL_OPTIONS) ? "OPTIONS  //  SETTINGS" :
                                                                        generic_title.c_str();

                ImDrawList *dl = ImGui::GetWindowDrawList();
                ImVec2 hp = ImGui::GetCursorScreenPos();
                const float avail_w = ImGui::GetContentRegionAvail().x;
                dl->AddText(g_font_display, 19.0f * g_ui_scale, hp, UiTheme::text_hi_u32(250), title);

                const float close_w = 96.0f * g_ui_scale;
                const float back_w  = 78.0f * g_ui_scale;
                const bool show_back = (g_active_modal == MODAL_GENERIC && modern_gmenu_has_back());

                if(show_back)
                {
                    ImGui::SetCursorScreenPos(ImVec2(hp.x + avail_w - close_w - back_w - 8.0f * g_ui_scale, hp.y - 2.0f));
                    if(UiWidgets::draw_action_button("< Back", back_w, false))
                        modern_gmenu_go_back();
                }
                ImGui::SetCursorScreenPos(ImVec2(hp.x + avail_w - close_w, hp.y - 2.0f));
                if(UiWidgets::draw_action_button("Close", close_w, false))
                {
                    bool standalone = g_modal_standalone;
                    g_active_modal = MODAL_NONE;
                    g_modal_standalone = false;
                    if(standalone) closemenu(nullptr);
                }

                ImGui::SetCursorScreenPos(ImVec2(hp.x, hp.y + 34.0f * g_ui_scale));
                UiWidgets::draw_hairline_fade(dl, hp.x, hp.x + avail_w, hp.y + 34.0f * g_ui_scale, 185);
                ImGui::Dummy(ImVec2(avail_w, 12.0f * g_ui_scale));

                switch(g_active_modal)
                {
                    case MODAL_PLAY:    render_modal_play(); break;
                    case MODAL_ARMORY:  render_modal_armory(); break;
                    case MODAL_OPTIONS: render_modal_options(int(w), int(h)); break;
                    case MODAL_GENERIC: render_modal_generic(curmenu); break;
                    default: break;
                }
            }
            ImGui::End();
            ImGui::PopStyleColor(2);
        }
    }

    ImFont *load_first_font(ImGuiIO &io, const char *const *paths, int count, float size_px, const ImFontConfig *cfg)
    {
        for(int i = 0; i < count; i++)
        {
            FILE *fp = std::fopen(paths[i], "rb");
            if(fp)
            {
                std::fclose(fp);
                ImFont *f = io.Fonts->AddFontFromFileTTF(paths[i], size_px, cfg);
                if(f) return f;
            }
        }
        return nullptr;
    }
}

// -----------------------------------------------------------------------------
// Public ModernUI API
// -----------------------------------------------------------------------------
void modern_ui_apply_theme()
{
    ImGuiStyle &s = ImGui::GetStyle();
    s.WindowRounding    = 2.0f;
    s.ChildRounding     = 2.0f;
    s.FrameRounding     = 2.0f;
    s.GrabRounding      = 2.0f;
    s.PopupRounding     = 2.0f;
    s.TabRounding       = 2.0f;
    s.ScrollbarRounding = 2.0f;
    s.ScrollbarSize     = 6.0f * g_ui_scale;
    s.WindowBorderSize  = 1.0f;
    s.ChildBorderSize   = 0.0f;
    s.FrameBorderSize   = 0.0f;
    s.PopupBorderSize   = 1.0f;
    s.WindowPadding     = ImVec2(20.0f * g_ui_scale, 18.0f * g_ui_scale);
    s.FramePadding      = ImVec2(10.0f * g_ui_scale, 6.0f * g_ui_scale);
    s.ItemSpacing       = ImVec2(10.0f * g_ui_scale, 7.0f * g_ui_scale);
    s.FontScaleMain     = g_ui_scale / std::max(0.1f, g_font_base_scale);

    ImVec4 *c = s.Colors;
    c[ImGuiCol_Text]                 = UiTheme::text_hi_v4();
    c[ImGuiCol_TextDisabled]         = UiTheme::text_dim_v4(0.82f);
    c[ImGuiCol_WindowBg]             = UiTheme::bg_canvas(0.92f);
    c[ImGuiCol_ChildBg]              = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_PopupBg]              = UiTheme::bg_canvas(0.97f);
    c[ImGuiCol_Border]               = ImVec4(0.173f, 0.208f, 0.188f, 0.60f); // #2C3530
    c[ImGuiCol_BorderShadow]         = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_TitleBg]              = UiTheme::bg_canvas(0.96f);
    c[ImGuiCol_TitleBgActive]        = UiTheme::bg_surface(0.98f);
    c[ImGuiCol_TitleBgCollapsed]     = UiTheme::bg_canvas(0.85f);
    c[ImGuiCol_FrameBg]              = UiTheme::bg_surface(0.90f);
    c[ImGuiCol_FrameBgHovered]       = UiTheme::bg_elevated(0.95f);
    c[ImGuiCol_FrameBgActive]        = UiTheme::bg_hover(1.00f);
    c[ImGuiCol_Button]               = UiTheme::bg_surface(0.92f);
    c[ImGuiCol_ButtonHovered]        = UiTheme::bg_elevated(0.98f);
    c[ImGuiCol_ButtonActive]         = UiTheme::brass_v4(0.90f);
    c[ImGuiCol_SliderGrab]           = UiTheme::brass_v4(0.92f);
    c[ImGuiCol_SliderGrabActive]     = UiTheme::brass_v4(1.00f);
    c[ImGuiCol_CheckMark]            = UiTheme::brass_v4(1.00f);
    c[ImGuiCol_Tab]                  = UiTheme::bg_surface(0.85f);
    c[ImGuiCol_TabHovered]           = UiTheme::bg_elevated(0.95f);
    c[ImGuiCol_TabSelected]          = ImVec4(0.180f, 0.145f, 0.080f, 0.92f);
    c[ImGuiCol_TabSelectedOverline]  = UiTheme::brass_v4(1.00f);
    c[ImGuiCol_Header]               = UiTheme::bg_elevated(0.88f);
    c[ImGuiCol_HeaderHovered]        = UiTheme::bg_hover(0.92f);
    c[ImGuiCol_HeaderActive]         = UiTheme::brass_v4(0.75f);
    c[ImGuiCol_Separator]            = ImVec4(0.173f, 0.208f, 0.188f, 0.65f);
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_ScrollbarGrab]        = ImVec4(0.220f, 0.267f, 0.243f, 0.65f);
    c[ImGuiCol_ScrollbarGrabHovered] = UiTheme::brass_v4(0.72f);
    c[ImGuiCol_ScrollbarGrabActive]  = UiTheme::brass_v4(0.95f);
    c[ImGuiCol_TableHeaderBg]        = UiTheme::bg_surface(0.95f);
    c[ImGuiCol_TableRowBg]           = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_TableRowBgAlt]        = ImVec4(1.0f, 1.0f, 1.0f, 0.02f);
}

void modern_ui_open_options(int tab_index)
{
    g_options_tab = std::clamp(tab_index, 0, 4);
    g_force_options_tab = true;
    g_active_modal = MODAL_OPTIONS;
    g_modal_standalone = true;
    showmenu("Settings", true);
}

void modern_ui_init_fonts(int screen_h)
{
    ImGuiIO &io = ImGui::GetIO();
    io.Fonts->Clear();

    g_ui_scale        = std::clamp(float(screen_h) / 1080.0f, 0.75f, 2.0f);
    g_font_base_scale = g_ui_scale;
    g_theme_scale     = g_ui_scale;

    const float sz_ui   = std::round(15.5f * g_ui_scale);
    const float sz_disp = std::round(16.5f * g_ui_scale);
    const float sz_hud  = std::round(34.0f * g_ui_scale);
    const float sz_mono = std::round(13.5f * g_ui_scale);
    const float sz_sm   = std::round(12.5f * g_ui_scale);

#ifdef WIN32
    static const char *kBodyFonts[] = {
        "C:\\Windows\\Fonts\\segoeui.ttf",
        "C:\\Windows\\Fonts\\bahnschrift.ttf",
        "C:\\Windows\\Fonts\\arial.ttf"
    };
    static const char *kDisplayFonts[] = {
        "C:\\Windows\\Fonts\\seguisb.ttf",
        "C:\\Windows\\Fonts\\segoeuib.ttf",
        "C:\\Windows\\Fonts\\framd.ttf",
        "C:\\Windows\\Fonts\\bahnschrift.ttf"
    };
    static const char *kMonoFonts[] = {
        "C:\\Windows\\Fonts\\CascadiaMono.ttf",
        "C:\\Windows\\Fonts\\consolab.ttf",
        "C:\\Windows\\Fonts\\consola.ttf",
        "C:\\Windows\\Fonts\\lucon.ttf"
    };
    static const char *kHudFonts[] = {
        "C:\\Windows\\Fonts\\CascadiaMono.ttf",
        "C:\\Windows\\Fonts\\segoeuib.ttf",
        "C:\\Windows\\Fonts\\seguisb.ttf",
        "C:\\Windows\\Fonts\\bahnschrift.ttf"
    };

    ImFontConfig cfg_body;
    cfg_body.OversampleH = 2;
    cfg_body.OversampleV = 1;

    ImFontConfig cfg_disp = cfg_body;
    cfg_disp.GlyphExtraAdvanceX = 0.35f;

    ImFontConfig cfg_mono = cfg_body;
    cfg_mono.OversampleH = 2;

    g_font_ui      = load_first_font(io, kBodyFonts,    IM_ARRAYSIZE(kBodyFonts),    sz_ui,   &cfg_body);
    g_font_display = load_first_font(io, kDisplayFonts, IM_ARRAYSIZE(kDisplayFonts), sz_disp, &cfg_disp);
    g_font_mono    = load_first_font(io, kMonoFonts,    IM_ARRAYSIZE(kMonoFonts),    sz_mono, &cfg_mono);
    g_font_hud     = load_first_font(io, kHudFonts,     IM_ARRAYSIZE(kHudFonts),     sz_hud,  &cfg_mono);
    g_font_small   = load_first_font(io, kBodyFonts,    IM_ARRAYSIZE(kBodyFonts),    sz_sm,   &cfg_body);
#endif

    if(!g_font_ui)      g_font_ui      = io.Fonts->AddFontDefault();
    if(!g_font_display) g_font_display = g_font_ui;
    if(!g_font_mono)    g_font_mono    = g_font_ui;
    if(!g_font_hud)     g_font_hud     = g_font_display;
    if(!g_font_small)   g_font_small   = g_font_ui;

    io.FontDefault = g_font_ui;
    clientlogf("ModernUI font hierarchy initialized (scale=%.2f)", g_ui_scale);
    modern_ui_apply_theme();
}

void modern_ui_shutdown()
{
    g_font_ui      = nullptr;
    g_font_display = nullptr;
    g_font_hud     = nullptr;
    g_font_mono    = nullptr;
    g_font_small   = nullptr;
    g_tex_menu_bg  = nullptr;
    g_tex_emblem   = nullptr;
    g_tex_attempted = false;
    g_active_modal = MODAL_NONE;
    g_last_seen_menu = nullptr;
    g_killfeed.clear();
    g_score_popups.clear();
    g_damage_arcs.clear();
    g_streak_active = false;
    g_rapid_kills = 0;
    g_life_streak = 0;
    g_hs_streak = 0;
}

bool modern_ui_is_enabled()   { return modernui != 0; }
bool modern_ui_hud_active()   { return modernui != 0; }

bool modern_ui_handles_curmenu()
{
    return modernui != 0 && curmenu != nullptr;
}

bool modern_ui_menu_interactive()
{
    return modern_ui_handles_curmenu() && curmenu != scoremenu && !(curmenu && curmenu->hotkeys);
}

bool modern_ui_needs_imgui_frame()
{
    if(modern_ui_handles_curmenu()) return true;
    if(modern_ui_hud_active() && blankouthud <= 0) return true;
    if(botai_debug != 0 && bots.length() > 0) return true;
    return false;
}

void modern_ui_push_kill(const playerent *actor, const playerent *victim, int gun, bool headshot_or_gib)
{
    if(!modernui || !modernkillfeed || !victim) return;
    KillFeedEntry e;
    e.suicide = (!actor || actor == victim);
    if(actor) strip_ac_markup(actor->name, e.actor);
    strip_ac_markup(victim->name, e.victim);
    e.actor_team = actor ? actor->team : TEAM_SPECT;
    e.victim_team = victim->team;
    e.actor_is_self = (actor == player1);
    e.victim_is_self = (victim == player1);
    e.weapon = weapon_variant_short_label(actor, gun);
    const bool allow_hs = (gun != GUN_GRENADE) && (gun != GUN_SHOTGUN || weapon_variant_is_slug(actor, GUN_SHOTGUN));
    e.headshot = headshot_or_gib && allow_hs;
    e.timestamp_ms = totalmillis;

    g_killfeed.push_back(std::move(e));
    while(g_killfeed.size() > kMaxKillFeed) g_killfeed.pop_front();

    if(victim == player1)
    {
        g_life_streak = 0;
        g_hs_streak = 0;
        g_rapid_kills = 0;
    }

    if(actor == player1 && victim != player1 && !isteam(actor->team, victim->team))
    {
        const bool is_hs = headshot_or_gib && allow_hs;
        ScorePopup sp;
        sp.headshot = is_hs;
        sp.points = sp.headshot ? "+150" : "+100";
        sp.subtitle = sp.headshot ? "HEADSHOT" : "";
        sp.timestamp_ms = totalmillis;
        g_score_popups.push_back(std::move(sp));
        while(g_score_popups.size() > 3) g_score_popups.pop_front();

        g_life_streak++;
        g_hs_streak = is_hs ? (g_hs_streak + 1) : 0;
        if(totalmillis - g_last_kill_ms <= 4500) g_rapid_kills++;
        else g_rapid_kills = 1;
        g_last_kill_ms = totalmillis;

        if(g_rapid_kills >= 2)
        {
            static const char *kMultiTitles[] = { "", "", "DOUBLE KILL", "TRIPLE KILL", "QUAD FEED", "UNSTOPPABLE" };
            int idx = std::min(g_rapid_kills, 5);
            g_streak_banner.title = kMultiTitles[idx];
            char sbuf[48];
            std::snprintf(sbuf, sizeof(sbuf), "%dX RAPID ELIMINATION", g_rapid_kills);
            g_streak_banner.subtitle = sbuf;
            g_streak_banner.accent_col = (g_rapid_kills >= 4) ? UiTheme::cla_u32(255) : UiTheme::brass_u32(255);
            g_streak_banner.timestamp_ms = totalmillis;
            g_streak_active = true;
        }
        else if(g_hs_streak >= 3)
        {
            g_streak_banner.title = "HEADSHOT STREAK";
            char sbuf[48];
            std::snprintf(sbuf, sizeof(sbuf), "%dX CONSECUTIVE", g_hs_streak);
            g_streak_banner.subtitle = sbuf;
            g_streak_banner.accent_col = UiTheme::brass_u32(255);
            g_streak_banner.timestamp_ms = totalmillis;
            g_streak_active = true;
        }
        else if(g_life_streak == 5 || g_life_streak == 10 || g_life_streak == 15)
        {
            g_streak_banner.title = (g_life_streak >= 15) ? "GODLIKE" : ((g_life_streak >= 10) ? "DOMINATING" : "KILLING SPREE");
            char sbuf[48];
            std::snprintf(sbuf, sizeof(sbuf), "%d KILL STREAK", g_life_streak);
            g_streak_banner.subtitle = sbuf;
            g_streak_banner.accent_col = UiTheme::armor_u32(255);
            g_streak_banner.timestamp_ms = totalmillis;
            g_streak_active = true;
        }
    }
}

void modern_ui_push_damage(const vec &attacker_pos, int damage, bool had_armour)
{
    if(!modernui || damage <= 0) return;
    DamageArcEntry e;
    e.attacker_pos = attacker_pos;
    e.timestamp_ms = totalmillis;
    e.intensity = std::clamp(float(damage) / 45.0f, 0.35f, 1.35f);
    e.armour_hit = had_armour;
    g_damage_arcs.push_back(e);
    while(int(g_damage_arcs.size()) > kMaxDamageArcs) g_damage_arcs.pop_front();
}

void modern_ui_render(int drawable_w, int drawable_h)
{
    if(!g_font_ui) return;
    ImGuiIO &io = ImGui::GetIO();
    const float w = (io.DisplaySize.x > 0.0f) ? io.DisplaySize.x : float(std::max(1, drawable_w));
    const float h = (io.DisplaySize.y > 0.0f) ? io.DisplaySize.y : float(std::max(1, drawable_h));
    g_ui_scale = std::clamp(h / 1080.0f, 0.75f, 2.0f);
    if(std::fabs(g_ui_scale - g_theme_scale) > 0.02f)
    {
        g_theme_scale = g_ui_scale;
        modern_ui_apply_theme();
    }
    else
    {
        ImGui::GetStyle().FontScaleMain = g_ui_scale / std::max(0.1f, g_font_base_scale);
    }

    if(modern_ui_hud_active() && blankouthud <= 0 && !intermission && !conopen && !modern_ui_menu_interactive())
    {
        ImDrawList *dl = ImGui::GetBackgroundDrawList();
        render_match_header(dl, w, h);
        render_killfeed(dl, w, h);
        render_damage_arcs(dl, w, h);
        render_grenade_warnings(dl, w, h);
        render_streak_banner(dl, w, h);
        render_score_popups(dl, w, h);
        render_tactical_cards_and_prompts(dl, w, h);
        render_spectator_banner(dl, w, h);
    }

    if(botai_debug != 0 && !intermission && !conopen && !modern_ui_menu_interactive())
    {
        render_bot_ai_debug(ImGui::GetBackgroundDrawList(), w, h);
    }

    if(modern_ui_handles_curmenu())
    {
        const char *mname = curmenu_name();
        if(curmenu == scoremenu) render_modern_scoreboard(w, h);
        else render_unified_menu(w, h, mname);
    }
}

// Shared UI primitives exposed to devui.cpp
ImFont *modern_ui_font_body()    { return g_font_ui; }
ImFont *modern_ui_font_display() { return g_font_display; }
ImFont *modern_ui_font_mono()    { return g_font_mono; }
ImFont *modern_ui_font_small()   { return g_font_small; }
float   modern_ui_get_scale()       { return g_ui_scale; }
float   modern_ui_font_base_scale() { return g_font_base_scale; }

bool modern_ui_draw_action_button(const char *label, float width, bool primary)
{
    return UiWidgets::draw_action_button(label, width, primary);
}

void modern_ui_draw_section_header(const char *label)
{
    UiWidgets::section_header(label);
}

void modern_ui_draw_frametime_sparkline(const char *id, const float *values, int count, float height, float max_ref_ms)
{
    UiWidgets::draw_frametime_sparkline(id, values, count, height, max_ref_ms);
}

void modern_ui_draw_keyvalue_row(const char *label, const char *value, bool highlight)
{
    UiWidgets::draw_keyvalue_row(label, value, highlight);
}
