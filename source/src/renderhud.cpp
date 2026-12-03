// renderhud.cpp: HUD rendering

#include "cube.h"
#include "perf.h"
#include "gunplay.h"
#include "weapon_variants.h"
#include "postfx.h"
#include "modern_ui.h"

void drawicon(Texture *tex, float x, float y, float s, int col, int row, float ts)
{
    if(tex && tex->xs == tex->ys) quad(tex->id, x, y, s, ts*col, ts*row, ts);
}

inline void turn_on_transparency(int alpha = 255)
{
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4ub(255, 255, 255, alpha);
}

void drawequipicon(float x, float y, int col, int row)
{
    static Texture *tex = NULL;
    if(!tex) tex = textureload("packages/misc/items.png", 3);
    if(tex)
    {
        turn_on_transparency();
        drawicon(tex, x, y, 120, col, row, 1/4.0f);
        glDisable(GL_BLEND);
    }
}

VARP(radarentsize, 4, 12, 64);

void drawradaricon(float x, float y, float s, int col, int row)
{
    static Texture *tex = NULL;
    if(!tex) tex = textureload("packages/misc/radaricons.png", 3);
    if(tex)
    {
        glEnable(GL_BLEND);
        drawicon(tex, x, y, s, col, row, 1/4.0f);
        glDisable(GL_BLEND);
    }
}

void drawctficon(float x, float y, float s, int col, int row, float ts, int alpha)
{
    static Texture *ctftex = NULL, *htftex = NULL, *ktftex = NULL;
    if(!ctftex) ctftex = textureload("packages/misc/ctficons.png", 3);
    if(!htftex) htftex = textureload("packages/misc/htficons.png", 3);
    if(!ktftex) ktftex = textureload("packages/misc/ktficons.png", 3);
    glColor4ub(255, 255, 255, alpha);
    if(m_htf)
    {
        if(htftex) drawicon(htftex, x, y, s, col, row, ts);
    }
    else if(m_ktf)
    {
        if(ktftex) drawicon(ktftex, x, y, s, col, row, ts);
    }
    else
    {
        if(ctftex) drawicon(ctftex, x, y, s, col, row, ts);
    }
}

VARP(votealpha, 0, 255, 255);
void drawvoteicon(float x, float y, int col, int row, bool noblend)
{
    static Texture *tex = NULL;
    if(!tex) tex = textureload("packages/misc/voteicons.png", 3);
    if(tex)
    {
        if(noblend) glDisable(GL_BLEND);
        else turn_on_transparency(votealpha); // if(transparency && !noblend)
        drawicon(tex, x, y, 240, col, row, 1/2.0f);
        if(noblend) glEnable(GL_BLEND);
    }
}

VARP(codcrosshair, 0, 1, 1);
VARP(crosshairdot, 0, 1, 1);
VARP(nadewarning, 0, 1, 1);
VARP(crosshairsize, 0, 15, 50);
VARP(showstats, 0, 1, 2);
VARP(crosshairfx, 0, 1, 3);
VARP(crosshairteamsign, 0, 1, 1);
VARP(hideradar, 0, 0, 1);
VARP(hidecompass, 0, 0, 1);
VARP(hideteam, 0, 0, 1);
VARP(hideteamscorehud, 0, 0, 1);
VARP(flagscorehudtransparency, 0, 2, 2);
VARP(hideeditinfopanel, 0, 0, 1);
VARP(hidevote, 0, 0, 2);
VARP(hidehudmsgs, 0, 0, 1);
VARP(hidehudequipment, 0, 0, 1);
VARP(hideconsole, 0, 0, 1);
VARP(hidespecthud, 0, 0, 1);
VAR(showmap, 0, 0, 1);
VARP(editinfopanelmillis, 5, 80, 2000);

void drawscope(bool preload)
{
    static Texture *scopetex = NULL;
    if(!scopetex) scopetex = textureload("packages/misc/scope.png", 3);
    if(preload) return;

    if(scopetex && scopetex != notexture)
    {
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glBindTexture(GL_TEXTURE_2D, scopetex->id);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

        // Legacy 512x512 scope.png had a +2px horizontal center offset; 1024x1024 is centered at (0.5, 0.5)
        const float scopecenterfix = (scopetex->xs <= 512) ? 2.0f : 0.0f;
        const float sz = min(VIRTW, VIRTH) * (gunplay_is_enabled() ? 1.12f : 1.0f);
        const float cx = VIRTW * 0.5f + scopecenterfix;
        const float cy = VIRTH * 0.5f;
        const float x1 = cx - sz * 0.5f;
        const float x2 = cx + sz * 0.5f;
        const float y1 = cy - sz * 0.5f;
        const float y2 = cy + sz * 0.5f;
        const float border = (512 - 64*2) / 512.0f; // 0.75 -> aperture radius 0.375
        const int segs = 64;

        // Smooth 64-segment circular glass aperture (reticle + optical vignette)
        glBegin(GL_TRIANGLE_FAN);
        glTexCoord2f(0.5f, 0.5f);
        glVertex2f(cx, cy);
        loopi(segs + 1)
        {
            const float a = float(i) * (PI2 / float(segs));
            const float u = 0.5f * (1.0f + border * cosf(a));
            const float v = 0.5f * (1.0f + border * sinf(a));
            glTexCoord2f(u, v);
            glVertex2f(x1 + u * sz, y1 + v * sz);
        }
        glEnd();

        glDisable(GL_BLEND);

        // Smooth 64-segment outer opaque mask mapping circle -> square [0..1]^2 without spikes
        glBegin(GL_TRIANGLE_STRIP);
        loopi(segs + 1)
        {
            const float a = float(i) * (PI2 / float(segs));
            const float ca = cosf(a), sa = sinf(a);
            const float u_in = 0.5f * (1.0f + border * ca);
            const float v_in = 0.5f * (1.0f + border * sa);
            glTexCoord2f(u_in, v_in);
            glVertex2f(x1 + u_in * sz, y1 + v_in * sz);

            const float m = max(fabsf(ca), fabsf(sa));
            const float u_out = 0.5f + 0.5f * (ca / m);
            const float v_out = 0.5f + 0.5f * (sa / m);
            glTexCoord2f(u_out, v_out);
            glVertex2f(x1 + u_out * sz, y1 + v_out * sz);
        }
        glEnd();

        // Fill unused widescreen sidebars cleanly with outer border texels
        if(x1 > 0 || x2 < VIRTW || y1 > 0 || y2 < VIRTH)
        {
            glBegin(GL_TRIANGLE_STRIP);
            glTexCoord2f(0, 0); glVertex2f(0,  0);
            glTexCoord2f(0, 0); glVertex2f(x1, y1);
            glTexCoord2f(0, 1); glVertex2f(0,  VIRTH);
            glTexCoord2f(0, 1); glVertex2f(x1, y2);

            glTexCoord2f(1, 1); glVertex2f(VIRTW, VIRTH);
            glTexCoord2f(1, 1); glVertex2f(x2, y2);
            glTexCoord2f(1, 0); glVertex2f(VIRTW, 0);
            glTexCoord2f(1, 0); glVertex2f(x2, y1);

            glTexCoord2f(0, 0); glVertex2f(0,  0);
            glTexCoord2f(0, 0); glVertex2f(x1, y1);
            glEnd();
        }

        glEnable(GL_BLEND);
        return;
    }

    // Minimalist procedural fallback if scope.png is unavailable
    const float cx = VIRTW * 0.5f;
    const float cy = VIRTH * 0.5f;
    const float R = VIRTH * 0.42f;
    const float R_outer = max(float(VIRTW), float(VIRTH)) * 1.25f;
    const int segs = 64;

    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glColor4f(0.012f, 0.016f, 0.020f, 0.99f);
    glBegin(GL_TRIANGLE_STRIP);
    loopi(segs + 1)
    {
        float a = (float(i) / float(segs)) * PI2;
        float ca = cosf(a), sa = sinf(a);
        glVertex2f(cx + ca * R,       cy + sa * R);
        glVertex2f(cx + ca * R_outer, cy + sa * R_outer);
    }
    glEnd();

    glBegin(GL_TRIANGLE_STRIP);
    const float R_vig = R * 0.84f;
    loopi(segs + 1)
    {
        float a = (float(i) / float(segs)) * PI2;
        float ca = cosf(a), sa = sinf(a);
        glColor4f(0.012f, 0.016f, 0.020f, 0.0f);
        glVertex2f(cx + ca * R_vig, cy + sa * R_vig);
        glColor4f(0.012f, 0.016f, 0.020f, 0.72f);
        glVertex2f(cx + ca * R, cy + sa * R);
    }
    glEnd();

    const float hw = 1.1f;
    glColor4f(0.03f, 0.04f, 0.04f, 0.90f);
    glBegin(GL_QUADS);
    glVertex2f(cx - R, cy - hw); glVertex2f(cx + R, cy - hw);
    glVertex2f(cx + R, cy + hw); glVertex2f(cx - R, cy + hw);
    glVertex2f(cx - hw, cy - R); glVertex2f(cx + hw, cy - R);
    glVertex2f(cx + hw, cy + R); glVertex2f(cx - hw, cy + R);
    for(int t = 1; t <= 4; t++)
    {
        float d = R * 0.11f * float(t);
        float tick = (t == 2) ? 6.5f : 4.5f;
        glVertex2f(cx - d - hw, cy - tick); glVertex2f(cx - d + hw, cy - tick);
        glVertex2f(cx - d + hw, cy + tick); glVertex2f(cx - d - hw, cy + tick);
        glVertex2f(cx + d - hw, cy - tick); glVertex2f(cx + d + hw, cy - tick);
        glVertex2f(cx + d + hw, cy + tick); glVertex2f(cx + d - hw, cy + tick);
        glVertex2f(cx - tick, cy - d - hw); glVertex2f(cx + tick, cy - d - hw);
        glVertex2f(cx + tick, cy - d + hw); glVertex2f(cx - tick, cy - d + hw);
        glVertex2f(cx - tick, cy + d - hw); glVertex2f(cx + tick, cy + d - hw);
        glVertex2f(cx + tick, cy + d + hw); glVertex2f(cx - tick, cy + d + hw);
    }
    glEnd();

    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glEnable(GL_TEXTURE_2D);
}

const char *crosshairnames[CROSSHAIR_NUM + 1];  // filled in main.cpp
Texture *crosshairs[CROSSHAIR_NUM] = { NULL }; // weapon specific crosshairs

Texture *loadcrosshairtexture(const char *c)
{
    defformatstring(p)("packages/crosshairs/%s", behindpath(c));
    Texture *crosshair = textureload(p, 3);
    if(crosshair==notexture) crosshair = textureload("packages/crosshairs/default.png", 3);
    return crosshair;
}

void loadcrosshair(const char *type, const char *filename)
{
    int index = CROSSHAIR_DEFAULT;
    if(!*filename)
    {   // special form: loadcrosshair filename   // short for "loadcrosshair default filename"
        if(strcasecmp(type, "reset")) filename = type;
        else
        { // "loadcrosshair reset" does exactly that
            filename = "default.png";
            crosshairs[CROSSHAIR_TEAMMATE] = loadcrosshairtexture("teammate.png");
            crosshairs[CROSSHAIR_SCOPE] = loadcrosshairtexture("red_dot.png");
        }
    }
    else if(strchr(type, '.'))
    {   // old syntax "loadcrosshair filename type", remove this in 2020
        const char *oldcrosshairnames[CROSSHAIR_NUM + 1] = { "default", "teammate", "scope", "knife", "pistol", "carbine", "shotgun", "smg", "sniper", "ar", "grenades", "akimbo", "" };
        index = getlistindex(filename, oldcrosshairnames, false, 0);
        if(index > 2) index -= 3;
        else index += NUMGUNS;
        filename = type;
    }
    else
    {   // new syntax with proper gun names
        index = getlistindex(type, crosshairnames, false, CROSSHAIR_DEFAULT);
    }
    if(index == CROSSHAIR_DEFAULT)
    {
        loopi(CROSSHAIR_NUM) if(i != CROSSHAIR_TEAMMATE && i != CROSSHAIR_SCOPE) crosshairs[i] = loadcrosshairtexture(filename);
    }
    else
    {
        crosshairs[index] = loadcrosshairtexture(filename);
    }
}

COMMAND(loadcrosshair, "ss");

void drawcrosshair(playerent *p, int n, color *c, float size)
{
    if (cleanedit && editmode) return;
    if(codcrosshair && p == player1 && gunplay_is_enabled() && n != CROSSHAIR_SCOPE && n != CROSSHAIR_EDIT)
    {
        float ch_alpha = (n == CROSSHAIR_TEAMMATE) ? 0.90f : gunplay_crosshair_alpha();
        if(ch_alpha <= 0.01f) return;

        // Smooth easing on ADS fade so hipfire transition never snaps
        ch_alpha = ch_alpha * ch_alpha * (3.0f - 2.0f * ch_alpha);

        float ch_bloom = gunplay_crosshair_bloom(p->weaponsel ? p->weaponsel->shots : 0);
        if(p->crouching) ch_bloom *= 0.74f;

        const float px_unit = float(VIRTH) / float(max(1, screenh));
        const float ch_scale = clamp((crosshairsize > 0 ? float(crosshairsize) : 15.0f) / 15.0f, 0.65f, 1.65f);
        float base_gap = 13.0f, bar_len = 12.5f;
        const float bar_thick = max(0.85f, 1.25f * ch_scale);
        int wt = p->weaponsel ? p->weaponsel->type : GUN_ASSAULT;
        if(wt == GUN_SHOTGUN && !weapon_variant_is_slug(p, GUN_SHOTGUN)) { base_gap = 24.0f; bar_len = 12.0f; }
        else if(wt == GUN_SUBGUN || wt == GUN_AKIMBO)                    { base_gap = 16.0f; bar_len = 11.0f; }
        else if(wt == GUN_CARBINE)                                       { base_gap = 11.0f; bar_len = 13.0f; }
        else if(wt == GUN_SNIPER)                                        { base_gap = 26.0f; bar_len = 14.0f; }
        else if(wt == GUN_KNIFE || wt == GUN_GRENADE)                    { base_gap = 8.0f;  bar_len = 5.5f;  }

        bar_len *= ch_scale;
        const float gap = base_gap * ch_bloom * ch_scale;
        float r = 0.925f, g = 0.937f, b = 0.914f; // #ECEFE9 crisp tactical off-white
        playerent *tp = playerincrosshair();
        if(n == CROSSHAIR_TEAMMATE || (tp && tp->state == CS_ALIVE && m_teammode && isteam(tp->team, p->team)))
        {
            r = 0.384f; g = 0.784f; b = 0.482f; // #62C87B
        }
        else if(tp && tp->state == CS_ALIVE && (!m_teammode || !isteam(tp->team, p->team)))
        {
            r = 0.878f; g = 0.353f; b = 0.306f; // #E05A4E
        }
        else if(c)
        {
            r = c->r; g = c->g; b = c->b;
        }

        const float cx = VIRTW * 0.5f;
        const float cy = VIRTH * 0.5f;
        const float ol = px_unit * 0.85f;
        const float aa = px_unit * 1.45f;

        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        // Soft outer AA halo + 1px dark backing outline + crisp 4-bar tactical reticle
        auto draw_bars = [&](float pad, float rr, float gg, float bb, float aa_alpha)
        {
            glColor4f(rr, gg, bb, aa_alpha);
            glBegin(GL_QUADS);
            // Top
            glVertex2f(cx - bar_thick - pad, cy - gap - bar_len - pad);
            glVertex2f(cx + bar_thick + pad, cy - gap - bar_len - pad);
            glVertex2f(cx + bar_thick + pad, cy - gap + pad);
            glVertex2f(cx - bar_thick - pad, cy - gap + pad);
            // Bottom
            glVertex2f(cx - bar_thick - pad, cy + gap - pad);
            glVertex2f(cx + bar_thick + pad, cy + gap - pad);
            glVertex2f(cx + bar_thick + pad, cy + gap + bar_len + pad);
            glVertex2f(cx - bar_thick - pad, cy + gap + bar_len + pad);
            // Left
            glVertex2f(cx - gap - bar_len - pad, cy - bar_thick - pad);
            glVertex2f(cx - gap + pad,           cy - bar_thick - pad);
            glVertex2f(cx - gap + pad,           cy + bar_thick + pad);
            glVertex2f(cx - gap - bar_len - pad, cy + bar_thick + pad);
            // Right
            glVertex2f(cx + gap - pad,           cy - bar_thick - pad);
            glVertex2f(cx + gap + bar_len + pad, cy - bar_thick - pad);
            glVertex2f(cx + gap + bar_len + pad, cy + bar_thick + pad);
            glVertex2f(cx + gap - pad,           cy + bar_thick + pad);
            glEnd();
        };

        draw_bars(aa,   0.025f, 0.032f, 0.028f, ch_alpha * 0.24f);
        draw_bars(ol,   0.032f, 0.040f, 0.036f, ch_alpha * 0.78f);
        draw_bars(0.0f, r,      g,      b,      ch_alpha * 0.96f);

        // Subtle center dot option (fades smoothly as ADS precision dot engages)
        if(crosshairdot)
        {
            const float ads_dot_blend = clamp(gunplay_ads_dot_alpha() * 1.25f, 0.0f, 1.0f);
            const float dot_a = ch_alpha * (1.0f - ads_dot_blend);
            if(dot_a > 0.02f)
            {
                const float dr = max(1.0f, 1.30f * ch_scale);
                const float dr_ol = dr + ol;
                glBegin(GL_QUADS);
                glColor4f(0.032f, 0.040f, 0.036f, dot_a * 0.76f);
                glVertex2f(cx - dr_ol, cy - dr_ol); glVertex2f(cx + dr_ol, cy - dr_ol);
                glVertex2f(cx + dr_ol, cy + dr_ol); glVertex2f(cx - dr_ol, cy + dr_ol);
                glColor4f(r, g, b, dot_a * 0.94f);
                glVertex2f(cx - dr, cy - dr); glVertex2f(cx + dr, cy - dr);
                glVertex2f(cx + dr, cy + dr); glVertex2f(cx - dr, cy + dr);
                glEnd();
            }
        }

        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        glEnable(GL_TEXTURE_2D);
        return;
    }

    Texture *crosshair = crosshairs[n];
    if(!crosshair)
    {
        crosshair = crosshairs[CROSSHAIR_DEFAULT];
        if(!crosshair) crosshair = crosshairs[CROSSHAIR_DEFAULT] = loadcrosshairtexture("default.png");
    }

    if(crosshair->bpp==32) glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    else glBlendFunc(GL_ONE, GL_ONE);
    glBindTexture(GL_TEXTURE_2D, crosshair->id);

    float ch_alpha = 1.0f;
    float ch_bloom = 1.0f;
    if(p == player1 && gunplay_is_enabled() && n != CROSSHAIR_SCOPE && n != CROSSHAIR_TEAMMATE && n != CROSSHAIR_EDIT)
    {
        ch_alpha = gunplay_crosshair_alpha();
        if(ch_alpha <= 0.01f) return;
        ch_bloom = gunplay_crosshair_bloom(p->weaponsel->shots);
    }

    float cr = 1.0f, cg = 1.0f, cb = 1.0f;
    if(c) { cr = c->r; cg = c->g; cb = c->b; }
    else if(crosshairfx==1 || crosshairfx==2 || n==CROSSHAIR_TEAMMATE)
    {
        if(n==CROSSHAIR_TEAMMATE) { cr = 1.0f; cg = 0.0f; cb = 0.0f; }
        else if(!m_osok)
        {
            if(p->health<=25) { cr = 1.0f; cg = 0.0f; cb = 0.0f; }
            else if(p->health<=50) { cr = 1.0f; cg = 0.5f; cb = 0.0f; }
        }
    }
    if(crosshair->bpp==32) glColor4f(cr, cg, cb, ch_alpha);
    else glColor3f(cr * ch_alpha, cg * ch_alpha, cb * ch_alpha);

    float s = size>0 ? size : (float)crosshairsize;
    float chsize = s * ((p == player1 && !gunplay_is_enabled() && p->weaponsel->type==GUN_ASSAULT && p->weaponsel->shots > 3) && (crosshairfx==1 || crosshairfx==3) ? 1.4f : 1.0f) * ch_bloom * (n==CROSSHAIR_TEAMMATE ? 2.0f : 1.0f);
    glBegin(GL_TRIANGLE_STRIP);
    glTexCoord2f(0, 0); glVertex2f(VIRTW/2 - chsize, VIRTH/2 - chsize);
    glTexCoord2f(1, 0); glVertex2f(VIRTW/2 + chsize, VIRTH/2 - chsize);
    glTexCoord2f(0, 1); glVertex2f(VIRTW/2 - chsize, VIRTH/2 + chsize);
    glTexCoord2f(1, 1); glVertex2f(VIRTW/2 + chsize, VIRTH/2 + chsize);
    glEnd();
}

static void draw_hitmarker()
{
    float alpha = 0.0f, scale = 1.0f;
    bool headshot = false, kill = false;
    if(!gunplay_get_hitmarker(alpha, scale, headshot, kill)) return;

    const float px_unit = float(VIRTH) / float(max(1, screenh));
    const float fade = alpha * alpha * (3.0f - 2.0f * alpha);
    const float cx = VIRTW * 0.5f;
    const float cy = VIRTH * 0.5f;
    const float inner = 8.5f * scale;
    const float outer = (kill ? 24.5f : (headshot ? 22.5f : 20.5f)) * scale;
    const float half_w = kill ? 1.45f : (headshot ? 1.30f : 1.15f);
    const float ol = px_unit * 0.85f;
    const float aa = px_unit * 1.45f;

    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    auto draw_arms = [&](float d_in_base, float d_out_base, float hw, float pad, float r, float g, float b, float a)
    {
        const float d_in = d_in_base - pad * 0.7071f;
        const float d_out = d_out_base + pad * 0.7071f;
        const float off = hw + pad;
        static const float dirs[4][2] = {
            { -0.70710678f, -0.70710678f },
            {  0.70710678f, -0.70710678f },
            { -0.70710678f,  0.70710678f },
            {  0.70710678f,  0.70710678f }
        };
        glColor4f(r, g, b, a);
        glBegin(GL_QUADS);
        loopi(4)
        {
            float dx = dirs[i][0], dy = dirs[i][1];
            float px = -dy * off, py = dx * off;
            float x0 = cx + dx * d_in,  y0 = cy + dy * d_in;
            float x1 = cx + dx * d_out, y1 = cy + dy * d_out;
            glVertex2f(x0 - px, y0 - py);
            glVertex2f(x1 - px, y1 - py);
            glVertex2f(x1 + px, y1 + py);
            glVertex2f(x0 + px, y0 + py);
        }
        glEnd();
    };

    float cr = 0.925f, cg = 0.937f, cb = 0.914f; // #ECEFE9 body hit
    if(kill)          { cr = 0.920f; cg = 0.310f; cb = 0.275f; } // Crisp crimson-coral kill
    else if(headshot) { cr = 0.886f; cg = 0.659f; cb = 0.212f; } // #E2A836 muted brass headshot

    // Soft AA fringe + 1px dark backing outline + crisp minimalist X
    draw_arms(inner, outer, half_w, aa,   0.025f, 0.032f, 0.028f, fade * 0.24f);
    draw_arms(inner, outer, half_w, ol,   0.032f, 0.040f, 0.036f, fade * 0.72f);
    draw_arms(inner, outer, half_w, 0.0f, cr,     cg,     cb,     fade * 0.96f);

    // Distinct subtle outer accent ticks for headshot / kill confirmation
    if(kill || headshot)
    {
        const float ext_in  = outer + 3.2f * scale;
        const float ext_out = ext_in + (kill ? 5.2f : 3.4f) * scale;
        const float ext_hw  = half_w * 0.72f;
        draw_arms(ext_in, ext_out, ext_hw, ol,   0.032f, 0.040f, 0.036f, fade * 0.64f);
        draw_arms(ext_in, ext_out, ext_hw, 0.0f, cr,     cg,     cb,     fade * 0.92f);
    }

    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glEnable(GL_TEXTURE_2D);
}

static void draw_ads_dot()
{
    float alpha = gunplay_ads_dot_alpha();
    if(alpha <= 0.01f) return;

    const float px_unit = float(VIRTH) / float(max(1, screenh));
    const float cx = VIRTW * 0.5f;
    const float cy = VIRTH * 0.5f;
    const float r_inner = 1.75f;
    const float r_outer = r_inner + px_unit * 0.95f;

    const float outer_quad[8] = {
        cx - r_outer, cy - r_outer,
        cx + r_outer, cy - r_outer,
        cx - r_outer, cy + r_outer,
        cx + r_outer, cy + r_outer
    };
    const float inner_quad[8] = {
        cx - r_inner, cy - r_inner,
        cx + r_inner, cy - r_inner,
        cx - r_inner, cy + r_inner,
        cx + r_inner, cy + r_inner
    };

    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnableClientState(GL_VERTEX_ARRAY);

    glColor4f(0.032f, 0.040f, 0.036f, alpha * 0.78f);
    glVertexPointer(2, GL_FLOAT, 0, outer_quad);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    glColor4f(0.925f, 0.937f, 0.914f, alpha * 0.96f);
    glVertexPointer(2, GL_FLOAT, 0, inner_quad);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    glDisableClientState(GL_VERTEX_ARRAY);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glEnable(GL_TEXTURE_2D);
}

static void hud_fill_rect(float x, float y, float w, float h, float r, float g, float b, float a)
{
    const float v[8] = { x, y, x + w, y, x, y + h, x + w, y + h };
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(r, g, b, a);
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, v);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisableClientState(GL_VERTEX_ARRAY);
}

extern int postfx_reactive;

static void draw_low_health_vignette(playerent *p)
{
    if(postfx_is_active() && postfx_reactive) return;
    if(p->state != CS_ALIVE) return;
    float alpha = gunplay_low_health_alpha(p->health, lastmillis);
    if(alpha <= 0.005f) return;

    const float W = float(VIRTW), H = float(VIRTH);
    const float bw = W * 0.16f, bh = H * 0.16f;
    // 4 edge gradient strips fading inward to alpha=0
    const float pos[32] = {
        // top
        0, 0,  W, 0,  bw, bh,  W - bw, bh,
        // bottom
        bw, H - bh,  W - bw, H - bh,  0, H,  W, H,
        // left
        0, 0,  bw, bh,  0, H,  bw, H - bh,
        // right
        W - bw, bh,  W, 0,  W - bw, H - bh,  W, H
    };
    const float col[64] = {
        0.65f, 0.03f, 0.03f, alpha,  0.65f, 0.03f, 0.03f, alpha,  0.45f, 0.02f, 0.02f, 0.0f,  0.45f, 0.02f, 0.02f, 0.0f,
        0.45f, 0.02f, 0.02f, 0.0f,   0.45f, 0.02f, 0.02f, 0.0f,   0.65f, 0.03f, 0.03f, alpha, 0.65f, 0.03f, 0.03f, alpha,
        0.65f, 0.03f, 0.03f, alpha,  0.45f, 0.02f, 0.02f, 0.0f,   0.65f, 0.03f, 0.03f, alpha, 0.45f, 0.02f, 0.02f, 0.0f,
        0.45f, 0.02f, 0.02f, 0.0f,   0.65f, 0.03f, 0.03f, alpha,  0.45f, 0.02f, 0.02f, 0.0f,  0.65f, 0.03f, 0.03f, alpha
    };

    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, pos);
    glColorPointer(4, GL_FLOAT, 0, col);
    loopi(4) glDrawArrays(GL_TRIANGLE_STRIP, i * 4, 4);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glEnable(GL_TEXTURE_2D);
}

static void hud_stroke_rect(float x, float y, float w, float h, float r, float g, float b, float a)
{
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glLineWidth(1.0f);
    glColor4f(r, g, b, a);
    glBegin(GL_LINE_LOOP);
    glVertex2f(x, y); glVertex2f(x + w, y); glVertex2f(x + w, y + h); glVertex2f(x, y + h);
    glEnd();
    glEnable(GL_TEXTURE_2D);
}

static void draw_modern_hud(playerent *p)
{
    if(modern_ui_hud_active()) return;
    glLoadIdentity();
    glOrtho(0, VIRTW, VIRTH, 0, -1, 1);

    const float pad = 40.0f;
    const float card_h = 108.0f;
    const float card_y = float(VIRTH) - pad - card_h;

    // Bottom-Left: Health + Armour + Mobility status (aligned to UiTheme palette)
    const float lw = 396.0f;
    hud_fill_rect(pad, card_y, lw, card_h, 0.063f, 0.082f, 0.075f, 0.84f);
    hud_stroke_rect(pad, card_y, lw, card_h, 0.275f, 0.329f, 0.294f, 0.72f);
    float hp_frac = clamp(p->health / 100.0f, 0.0f, 1.0f);
    float hr = (p->health < 35) ? 0.902f : (p->health < 65 ? 0.902f : 0.384f);
    float hg = (p->health < 35) ? 0.325f : (p->health < 65 ? 0.702f : 0.784f);
    float hb = (p->health < 35) ? 0.282f : (p->health < 65 ? 0.227f : 0.482f);
    hud_fill_rect(pad, card_y, 4.0f, card_h, hr, hg, hb, 0.95f);
    hud_fill_rect(pad + 20.0f, card_y + card_h - 22.0f, lw - 40.0f, 8.0f, 1.0f, 1.0f, 1.0f, 0.12f);
    hud_fill_rect(pad + 20.0f, card_y + card_h - 22.0f, (lw - 40.0f) * hp_frac, 8.0f, hr, hg, hb, 0.95f);
    if(p->armour > 0)
    {
        float arm_frac = clamp(p->armour / 100.0f, 0.0f, 1.0f);
        hud_fill_rect(pad + 20.0f, card_y + card_h - 34.0f, (lw - 40.0f) * arm_frac, 5.0f, 0.345f, 0.682f, 0.910f, 0.92f);
    }

    // Bottom-Right: Weapon + Ammo + Reload bar
    const float rw = 430.0f;
    const float rx = float(VIRTW) - pad - rw;
    hud_fill_rect(rx, card_y, rw, card_h, 0.063f, 0.082f, 0.075f, 0.84f);
    hud_stroke_rect(rx, card_y, rw, card_h, 0.275f, 0.329f, 0.294f, 0.72f);
    hud_fill_rect(rx + rw - 4.0f, card_y, 4.0f, card_h, 0.886f, 0.659f, 0.212f, 0.92f);

    int reltime = p->weaponsel ? weapon_variant_reload(p, p->weaponsel->type) : 0;
    bool is_rel = (p->weaponsel && p->weaponsel->reloading && reltime > 0 &&
                   (lastmillis - p->weaponsel->reloading) < reltime);
    if(is_rel)
    {
        float rprog = clamp(float(lastmillis - p->weaponsel->reloading) / float(reltime), 0.0f, 1.0f);
        hud_fill_rect(rx, card_y, rw * rprog, 4.0f, 0.886f, 0.659f, 0.212f, 0.95f);
    }

    // Crisp text pass in VIRTW/2 logical coords
    glEnable(GL_TEXTURE_2D);
    glLoadIdentity();
    glOrtho(0, VIRTW/2, VIRTH/2, 0, -1, 1);

    const char *stance = "";
    if(gunplay_is_sliding()) stance = "\f1SLIDE";
    else if(gunplay_is_sprinting()) stance = "\f0SPRINT";
    else if(gunplay_ads_alpha() > 0.35f) stance = "\f2ADS";
    else if(gunplay_is_regenerating()) stance = "\f0+REGEN";

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glScalef(0.82f, 0.82f, 1.0f);
    float inv_big = 1.0f / 0.82f;
    draw_textf("%s%d", (pad*0.5f + 12.0f) * inv_big, (card_y*0.5f + 5.0f) * inv_big, p->health <= 30 ? "\f3" : "\f5", p->health);
    if(p->weaponsel && valid_weapon(p->weaponsel->type))
    {
        weapon *w = p->weaponsel;
        int show_mag = w->mag, show_ammo = w->ammo;
        const char *wname = weapon_variant_title(p, w->type);
        int eff_mag = max(1, weapon_variant_magsize(p, w->type));
        if(w->type == GUN_KNIFE)
        {
            draw_textf("\f5KNIFE", (rx*0.5f + 12.0f) * inv_big, (card_y*0.5f + 5.0f) * inv_big);
        }
        else if(w->type == GUN_GRENADE)
        {
            draw_textf("\f2%d", (rx*0.5f + 12.0f) * inv_big, (card_y*0.5f + 5.0f) * inv_big, show_mag);
        }
        else
        {
            const char *mc = (show_mag == 0) ? "\f3" : (show_mag <= max(1, eff_mag / 4) ? "\f2" : "\f5");
            draw_textf("%s%d \f4/ %d", (rx*0.5f + 12.0f) * inv_big, (card_y*0.5f + 5.0f) * inv_big, mc, show_mag, show_ammo);
        }
        glLoadIdentity();
        glScalef(0.44f, 0.44f, 1.0f);
        float inv_sm = 1.0f / 0.44f;
        draw_textf("%s%s", (rx*0.5f + 12.0f) * inv_sm, (card_y*0.5f + 33.0f) * inv_sm, is_rel ? "\f2RELOADING  " : "\f4", is_rel ? "" : wname);
        if(p->mag[GUN_GRENADE] > 0)
            draw_textf("\f2FRAG x%d", ((rx + rw)*0.5f - 78.0f) * inv_sm, (card_y*0.5f + 33.0f) * inv_sm, p->mag[GUN_GRENADE]);
    }

    glLoadIdentity();
    glScalef(0.44f, 0.44f, 1.0f);
    float inv_sm = 1.0f / 0.44f;
    if(p->armour > 0)
        draw_textf("\f1ARM %d", (pad*0.5f + 92.0f) * inv_sm, (card_y*0.5f + 12.0f) * inv_sm, p->armour);
    if(*stance)
        draw_text(stance, (pad*0.5f + 154.0f) * inv_sm, (card_y*0.5f + 12.0f) * inv_sm);

    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
}

static void draw_grenade_warning(playerent *p)
{
    if(modern_ui_hud_active()) return;
    if(!nadewarning || p != player1 || p->state != CS_ALIVE || editmode || showmap || !gunplay_is_enabled()) return;
    extern vector<bounceent *> bounceents;

    struct NadeCand { float dist; vec pos; };
    NadeCand cands[2];
    int ncand = 0;
    loopv(bounceents)
    {
        bounceent *b = bounceents[i];
        if(!b || b->bouncetype != BT_NADE || !b->applyphysics()) continue;
        float dist = b->o.dist(p->o);
        if(dist > 15.0f) continue;
        if(ncand < 2) cands[ncand++] = { dist, b->o };
        else if(dist < cands[1].dist) cands[1] = { dist, b->o };
        if(ncand == 2 && cands[1].dist < cands[0].dist) swap(cands[0], cands[1]);
    }
    if(!ncand) return;

    const float cx = VIRTW * 0.5f;
    const float cy = VIRTH * 0.5f;
    const float orbit_r = 210.0f;
    const float pulse = 0.65f + 0.35f * sinf(float(lastmillis) * 0.018f);

    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    loopi(ncand)
    {
        vec d = p->o;
        d.sub(cands[i].pos);
        float dir_rad = (720.0f - p->yaw - d.anglexy()) * RAD;
        float sx = sinf(dir_rad), cy_dir = -cosf(dir_rad);
        float bx = cx + sx * orbit_r;
        float by = cy + cy_dir * orbit_r;

        const bool critical = (cands[i].dist <= 9.5f);
        float rr = critical ? 0.98f : 0.96f;
        float gg = critical ? 0.24f : 0.74f;
        float bb = critical ? 0.18f : 0.20f;
        float aa = (critical ? (0.78f + 0.22f * pulse) : 0.85f) * clamp(1.15f - cands[i].dist / 16.0f, 0.35f, 1.0f);

        // Dark translucent circular badge (#101513 + #46544B 1px ring)
        const int segs = 24;
        const float br = 24.0f;
        glColor4f(0.063f, 0.082f, 0.075f, aa * 0.86f);
        glBegin(GL_TRIANGLE_FAN);
        glVertex2f(bx, by);
        loopk(segs + 1)
        {
            float a = (float(k) / float(segs)) * PI2;
            glVertex2f(bx + cosf(a) * br, by + sinf(a) * br);
        }
        glEnd();
        glLineWidth(1.0f);
        glColor4f(0.275f, 0.329f, 0.294f, aa * 0.78f);
        glBegin(GL_LINE_LOOP);
        loopk(segs)
        {
            float a = (float(k) / float(segs)) * PI2;
            glVertex2f(bx + cosf(a) * br, by + sinf(a) * br);
        }
        glEnd();

        // Compact frag icon inside badge (spoon top + oval body)
        glColor4f(rr, gg, bb, aa);
        glBegin(GL_QUADS);
        glVertex2f(bx - 6.0f, by - 9.0f); glVertex2f(bx + 6.0f, by - 9.0f);
        glVertex2f(bx + 6.0f, by - 4.0f); glVertex2f(bx - 6.0f, by - 4.0f);
        glVertex2f(bx - 8.5f, by - 2.0f); glVertex2f(bx + 8.5f, by - 2.0f);
        glVertex2f(bx + 7.5f, by + 11.0f); glVertex2f(bx - 7.5f, by + 11.0f);
        glEnd();

        // Directional chevron pointing toward grenade
        float tip_x = bx + sx * (br + 16.0f), tip_y = by + cy_dir * (br + 16.0f);
        float px = -cy_dir, py = sx;
        float base_x = bx + sx * (br + 4.0f), base_y = by + cy_dir * (br + 4.0f);
        glBegin(GL_TRIANGLES);
        glVertex2f(tip_x, tip_y);
        glVertex2f(base_x + px * 11.0f, base_y + py * 11.0f);
        glVertex2f(base_x - px * 11.0f, base_y - py * 11.0f);
        glEnd();
    }

    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glEnable(GL_TEXTURE_2D);
}

VARP(hidedamageindicator, 0, 0, 1);
VARP(damageindicatorsize, 0, 200, 10000);
VARP(damageindicatordist, 0, 500, 10000);
VARP(damageindicatortime, 1, 1000, 10000);
VARP(damageindicatoralpha, 1, 50, 100);
int damagedirections[8] = {0};
vec damagedirpos[8] = { vec(0, 0, 0), vec(0, 0, 0), vec(0, 0, 0), vec(0, 0, 0), vec(0, 0, 0), vec(0, 0, 0), vec(0, 0, 0), vec(0, 0, 0) };
void *damageindicatorplayer = NULL;

void updatedmgindicator(playerent *p, vec &attack)
{
    if(p == player1 || p == camera1) postfx_notify_damage(attack);
    if(hidedamageindicator || !damageindicatorsize) return;
    vec base_d = p->o;
    base_d.sub(attack);
    const int slot = (int(742.5f - p->yaw - base_d.anglexy()) / 45) & 0x7;
    damagedirections[slot] = lastmillis + damageindicatortime;
    damagedirpos[slot] = attack;
    damageindicatorplayer = p;
}

void drawdmgindicator(playerent *p)
{
    if(modern_ui_hud_active()) return;
    if(!damageindicatorsize) return;
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_TEXTURE_2D);

    if(modern_ui_hud_active() || gunplay_is_modern_hud())
    {
        const int segs = 36;
        const float cx = VIRTW * 0.5f;
        const float cy = VIRTH * 0.5f;
        const float base_r = max(210.0f, (float)damageindicatordist * 0.72f);
        const float max_thickness = clamp((float)damageindicatorsize * 0.22f, 22.0f, 56.0f);
        const float half_span_rad = 24.0f * RAD;
        const float base_alpha = clamp(damageindicatoralpha / 100.0f, 0.1f, 1.0f);

        loopi(8)
        {
            if(!damagedirections[i] || damagedirections[i] < lastmillis) continue;
            const float remain = clamp((damagedirections[i] - lastmillis) / (float)max(1, damageindicatortime), 0.0f, 1.0f);
            vec base_d = p->o;
            base_d.sub(damagedirpos[i]);
            float dir_deg = 720.0f - p->yaw - base_d.anglexy();
            float dir_rad = dir_deg * RAD;

            const float pulse_r = base_r + (1.0f - remain) * 26.0f;
            float verts[(segs + 1) * 4];
            float cols[(segs + 1) * 8];
            loopk(segs + 1)
            {
                const float u = (float)k / (float)segs; // 0..1 across arc
                const float taper = sinf(u * PI);     // smooth feather at ends
                const float angle = dir_rad + (u - 0.5f) * 2.0f * half_span_rad;
                const float sx = sinf(angle);
                const float cy_dir = -cosf(angle);

                const float r_in = pulse_r - max_thickness * 0.35f * taper;
                const float r_out = pulse_r + max_thickness * 0.65f * taper;
                const float a_edge = base_alpha * remain * taper * 0.92f;

                verts[k * 4 + 0] = cx + sx * r_in;
                verts[k * 4 + 1] = cy + cy_dir * r_in;
                verts[k * 4 + 2] = cx + sx * r_out;
                verts[k * 4 + 3] = cy + cy_dir * r_out;

                // Bright crimson core fading smoothly into deep blood red
                cols[k * 8 + 0] = 0.95f;
                cols[k * 8 + 1] = 0.14f;
                cols[k * 8 + 2] = 0.12f;
                cols[k * 8 + 3] = a_edge * 0.85f;
                cols[k * 8 + 4] = 0.82f;
                cols[k * 8 + 5] = 0.05f;
                cols[k * 8 + 6] = 0.06f;
                cols[k * 8 + 7] = a_edge * 0.25f;
            }

            glEnableClientState(GL_VERTEX_ARRAY);
            glEnableClientState(GL_COLOR_ARRAY);
            glVertexPointer(2, GL_FLOAT, 0, verts);
            glColorPointer(4, GL_FLOAT, 0, cols);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, (segs + 1) * 2);
            glDisableClientState(GL_COLOR_ARRAY);
            glDisableClientState(GL_VERTEX_ARRAY);
        }
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        glEnable(GL_TEXTURE_2D);
        return;
    }

    float size = (float)damageindicatorsize;
    loopi(8)
    {
        if(!damagedirections[i] || damagedirections[i] < lastmillis) continue;
        float t = damageindicatorsize/(float)(damagedirections[i]-lastmillis);
        glPushMatrix();
        glColor4f(0.5f, 0.0f, 0.0f, damageindicatoralpha/100.0f);
        glTranslatef(VIRTW/2, VIRTH/2, 0);
        glRotatef(i*45, 0, 0, 1);
        glTranslatef(0, (float)-damageindicatordist, 0);
        glScalef(max(0.0f, 1.0f-t), max(0.0f, 1.0f-t), 0);

        glBegin(GL_TRIANGLES);
        glVertex3f(size/2.0f, size/2.0f, 0.0f);
        glVertex3f(-size/2.0f, size/2.0f, 0.0f);
        glVertex3f(0.0f, 0.0f, 0.0f);
        glEnd();
        glPopMatrix();
    }
    glEnable(GL_TEXTURE_2D);
}

VARP(hidektfindicator, 0, 0, 1);
VARP(ktfindicatoralpha, 1, 70, 100);

void drawktfindicator(playerent *p)
{
    if(hidektfindicator || !m_ktf) return;
    vec flagpos(-1.0f, -1.0f, 0.0f);
    loopi(2)
    {
        flaginfo &f = flaginfos[i];
        if(f.state == CTFF_INBASE) flagpos = f.pos;
        else if(f.state == CTFF_STOLEN && f.actor && f.actor != p) flagpos = f.actor->o;
    }
    if(flagpos.x > 0 && flagpos.y > 0)
    {
        flagpos.sub(p->o);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_TEXTURE_2D);
        glPushMatrix();
        glColor4f(0.7f, 0.7f, 0.0f, ktfindicatoralpha / 100.0f);
        glTranslatef(VIRTW/2, VIRTH/2, 0);
        glRotatef(180.0f - p->yaw - flagpos.anglexy(), 0, 0, 1);
        glTranslatef(0, -200.0f, 0); // dist
        glBegin(GL_TRIANGLE_STRIP);
        glVertex3f(20.0f, 50.0f, 0.0f);
        glVertex3f(0.0f, 0.0f, 0.0f);
        glVertex3f(0.0f, 40.0f, 0.0f);
        glVertex3f(-20.0f, 50.0f, 0.0f);
        glEnd();
        glPopMatrix();
        glEnable(GL_TEXTURE_2D);
    }
}

extern int oldfashionedgunstats;

int getprevweaponsel(playerent *p) // get previous weapon or, if we don't know it, get the primary
{
    return p->prevweaponsel->type == GUN_ASSAULT && p->primweap->type != GUN_ASSAULT ? p->primweap->type : p->prevweaponsel->type;
}

void drawequipicons(playerent *p)
{
    glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1.0f, 1.0f, 1.0f, 0.2f+(sinf(lastmillis/100.0f)+1.0f)/2.0f);

    // health & armor
    if(p->armour) drawequipicon(HUDPOS_ARMOUR*2, 1650, (p->armour-1)/25, 2);
    drawequipicon(HUDPOS_HEALTH*2, 1650, 2, 3);
    if(p->mag[GUN_GRENADE]) drawequipicon(oldfashionedgunstats ? (HUDPOS_GRENADE + (((float)screenw / (float)screenh > 1.5f) ? 75 : 25)) * 2 : HUDPOS_GRENADE*2, 1650, 3, 1);

    // weapons
    if(p->weaponsel && valid_weapon(p->weaponsel->type))
    {
        int c = p->weaponsel->type != GUN_GRENADE ? p->weaponsel->type : getprevweaponsel(p), r = 0;
        if(c==GUN_AKIMBO) c = GUN_PISTOL; // same icon for akimb & pistol
        if(c>3) { c -= 4; r = 1; }
        drawequipicon(HUDPOS_WEAPON*2, 1650, c, r);
    }
    glEnable(GL_BLEND);
}

void drawradarent(float x, float y, float yaw, int col, int row, float iconsize, bool pulse, const char *label = NULL, ...) PRINTFARGS(8, 9);

void drawradarent(float x, float y, float yaw, int col, int row, float iconsize, bool pulse, const char *label, ...)
{
    glPushMatrix();
    if(pulse) glColor4f(1.0f, 1.0f, 1.0f, 0.2f+(sinf(lastmillis/30.0f)+1.0f)/2.0f);
    else glColor4f(1, 1, 1, 1);
    glTranslatef(x, y, 0);
    glRotatef(yaw, 0, 0, 1);
    drawradaricon(-iconsize/2.0f, -iconsize/2.0f, iconsize, col, row);
    glPopMatrix();
    if(label && showmap)
    {
        glPushMatrix();
        glEnable(GL_BLEND);
        glTranslatef(iconsize/2, iconsize/2, 0);
        glScalef(1/2.0f, 1/2.0f, 1/2.0f);
        defvformatstring(lbl, label, label);
        draw_text(lbl, (int)(x*2), (int)(y*2));
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_BLEND);
        glPopMatrix();
    }
}

struct hudline : cline
{
    int type;

    hudline() : type(HUDMSG_INFO) {}
};

struct hudmessages : consolebuffer<hudline>
{
    hudmessages() : consolebuffer<hudline>(20) {}

    void addline(const char *sf)
    {
        if(conlines.length() && conlines[0].type&HUDMSG_OVERWRITE)
        {
            conlines[0].millis = totalmillis;
            conlines[0].type = HUDMSG_INFO;
            copystring(conlines[0].line, sf);
        }
        else consolebuffer<hudline>::addline(sf, totalmillis);
    }
    void editline(int type, const char *sf)
    {
        if(conlines.length() && ((conlines[0].type&HUDMSG_TYPE)==(type&HUDMSG_TYPE) || conlines[0].type&HUDMSG_OVERWRITE))
        {
            conlines[0].millis = totalmillis;
            conlines[0].type = type;
            copystring(conlines[0].line, sf);
        }
        else consolebuffer<hudline>::addline(sf, totalmillis).type = type;
    }
    void render()
    {
        if(!conlines.length()) return;
        glPushMatrix();
        glLoadIdentity();
        glOrtho(0, VIRTW*0.9f, VIRTH*0.9f, 0, -1, 1);
        int dispmillis = arenaintermission ? 6000 : 3000;
        loopi(min(conlines.length(), 3)) if(totalmillis-conlines[i].millis<dispmillis)
        {
            cline &c = conlines[i];
            float age = clamp((totalmillis - c.millis) / float(dispmillis), 0.0f, 1.0f);
            int alpha = age > 0.78f ? int(255.0f * (1.0f - (age - 0.78f) / 0.22f)) : 255;
            int tw = text_width(c.line);
            int y_pos = int(((VIRTH*0.9f)*0.76f) + (FONTH + 8)*i + powf(age, 4.0f) * VIRTH * 0.9f * 0.14f);
            draw_text(c.line, int(tw > VIRTW*0.9f ? 0 : (VIRTW*0.9f-tw)/2), y_pos, 238, 242, 236, clamp(alpha, 0, 255));
        }
        glPopMatrix();
    }
};

hudmessages hudmsgs;

void hudoutf(const char *s, ...)
{
    defvformatstring(sf, s, s);
    hudmsgs.addline(sf);
    conoutf("%s", sf);
}

void hudonlyf(const char *s, ...)
{
    defvformatstring(sf, s, s);
    hudmsgs.addline(sf);
}

void hudeditf(int type, const char *s, ...)
{
    defvformatstring(sf, s, s);
    hudmsgs.editline(type, sf);
}

bool insideradar(const vec &centerpos, float radius, const vec &o)
{
    if(showmap) return !o.reject(centerpos, radius);
    return o.distxy(centerpos)<=radius;
}

bool isattacking(playerent *p) { return lastmillis-p->lastaction < 500; }

vec getradarpos()
{
    if(modern_ui_hud_active())
    {
        // Console/chat renders on the left below the top-left circular UAV radar; cap width cleanly short of top-center pill
        return vec(VIRTW * 0.42f, 40.0f, 0.0f);
    }
    float radarviewsize = VIRTH/6;
    float overlaysize = radarviewsize*4.0f/3.25f;
    return vec(VIRTW-10-VIRTH/28-overlaysize, 10+VIRTH/52, 0);
}

VARP(showmapbackdrop, 0, 0, 2);
VARP(showmapbackdroptransparency, 0, 75, 100);
VARP(radarheight, 5, 150, 500);

void drawradar_showmap(playerent *p, int w, int h)
{
    float minimapviewsize = 3*min(VIRTW,VIRTH)/4; //minimap default size
    float halfviewsize = minimapviewsize/2.0f;
    float iconsize = radarentsize/0.2f;
    glColor3f(1.0f, 1.0f, 1.0f);
    glPushMatrix();
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    bool spect3rd = p->spectatemode > SM_FOLLOW1ST && p->spectatemode <= SM_FOLLOW3RD_TRANSPARENT;
    playerent *d = spect3rd ? players[p->followplayercn] : p;
    int p_baseteam = p->team == TEAM_SPECT && spect3rd ? team_base(players[p->followplayercn]->team) : team_base(p->team);
    extern GLuint minimaptex;
    vec centerpos(VIRTW/2 , VIRTH/2, 0.0f);
    if(showmapbackdrop)
    {
        glDisable(GL_TEXTURE_2D);
        if(showmapbackdrop==2) glBlendFunc(GL_ONE_MINUS_DST_ALPHA, GL_ONE_MINUS_SRC_COLOR);
        loopi(2)
        {
            int cg = i?(showmapbackdrop==2?((int)(255*(100-showmapbackdroptransparency)/100.0f)):0):(showmapbackdrop==2?((int)(255*(100-showmapbackdroptransparency)/100.0f)):64);
            int co = i?0:4;
            glColor3ub(cg, cg, cg);
            glBegin(GL_QUADS);
            glVertex2f( centerpos.x - halfviewsize - co, centerpos.y + halfviewsize + co);
            glVertex2f( centerpos.x + halfviewsize + co, centerpos.y + halfviewsize + co);
            glVertex2f( centerpos.x + halfviewsize + co, centerpos.y - halfviewsize - co);
            glVertex2f( centerpos.x - halfviewsize - co, centerpos.y - halfviewsize - co);
            glEnd();
        }
        glColor3ub(255,255,255);
        glEnable(GL_TEXTURE_2D);
    }
    glTranslatef(centerpos.x - halfviewsize, centerpos.y - halfviewsize , 0);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR);
    quad(minimaptex, 0, 0, minimapviewsize, 0.0f, 0.0f, 1.0f);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);

    float gdim = max(clmapdims.xspan, clmapdims.yspan); //no border
    float offd = fabs((clmapdims.yspan - clmapdims.xspan) / 2.0f);
    if(!gdim) { gdim = ssize/2.0f; offd = 0; }
    float coordtrans = minimapviewsize / gdim;
    float offx = gdim == clmapdims.yspan ? offd : 0;
    float offy = gdim == clmapdims.xspan ? offd : 0;

    vec mdd = vec(clmapdims.x1 - offx, clmapdims.y1 - offy, 0);
    vec ppv = vec(p->o).sub(mdd).mul(coordtrans);

    if(!(p->isspectating() && spect3rd)) drawradarent(ppv.x, ppv.y, p->yaw, (p->state==CS_ALIVE || p->state==CS_EDITING) ? (isattacking(p) ? 2 : 0) : 1, 2, iconsize, isattacking(p), "%s", colorname(p)); // local player
    loopv(players) // other players
    {
        playerent *pl = players[i];
        if(!pl || pl == p || !team_isactive(pl->team)) continue;
        if(OUTBORD(pl->o.x, pl->o.y)) continue;
        int pl_baseteam = team_base(pl->team);
        if(p->team < TEAM_SPECT && ((m_teammode && !isteam(p_baseteam, pl_baseteam)) || (!m_teammode && !(spect3rd && d == pl)))) continue;
        if(p->team == TEAM_SPECT && !(spect3rd && (isteam(p_baseteam, pl_baseteam) || d == pl))) continue;
        vec rtmp = vec(pl->o).sub(mdd).mul(coordtrans);
        drawradarent(rtmp.x, rtmp.y, pl->yaw, pl->state==CS_ALIVE ? (isattacking(pl) ? 2 : 0) : 1, spect3rd && d == pl ? 2 : pl_baseteam, iconsize, isattacking(pl), "%s", colorname(pl));
    }
    if(m_flags_)
    {
        glColor4f(1.0f, 1.0f, 1.0f, (sinf(lastmillis / 100.0f) + 1.0f) / 2.0f);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        loopi(2) // flag items
        {
            flaginfo &f = flaginfos[i];
            entity *e = f.flagent;
            bool hasflagent = e && e->x != -1 && e->y != -1; // no base for flagentitydummies (HTF on maps without bases)
            if(hasflagent)
            {
                vec pos = vec(e->x, e->y, 0).sub(mdd).mul(coordtrans);
                drawradarent(pos.x, pos.y, 0, m_ktf ? 2 : f.team, 3, iconsize, false); // draw bases
            }
            if((f.state == CTFF_INBASE && hasflagent) || f.state == CTFF_DROPPED)
            {
                vec fltxoff = vec(8, -8, 0);
                vec cpos = vec(f.pos.x, f.pos.y, f.pos.z).sub(mdd).mul(coordtrans).add(fltxoff);
                float flgoff=fabs((radarentsize*2.1f)-8);
                drawradarent(cpos.x+flgoff, cpos.y-flgoff, 0, 3, m_ktf ? 2 : f.team, iconsize, false); // draw on entity pos or whereever dropped
            }
            if(f.state == CTFF_STOLEN)
            {
                if(m_teammode && !m_ktf && player1->team == TEAM_SPECT && (p->spectatemode == SM_DEATHCAM || p->spectatemode > SM_FOLLOW3RD_TRANSPARENT)) continue;
                float d2c = 1.6f * radarentsize/16.0f;
                vec apos(d2c, -d2c, 0);
                if(f.actor)
                {
                    apos.add(f.actor->o);
                    bool tm = i != p_baseteam;
                    if(m_htf) tm = !tm;
                    else if(m_ktf) tm = true;
                    if(tm)
                    {
                        apos.sub(mdd).mul(coordtrans);
                        drawradarent(apos.x, apos.y, 0, 3, m_ktf ? 2 : f.team, iconsize, true); // draw near flag thief
                    }
                }
            }
        }
    }
    glEnable(GL_BLEND);
    glPopMatrix();
}

void drawradar_vicinity(playerent *p, int w, int h)
{
    bool spect3rd = p->spectatemode > SM_FOLLOW1ST && p->spectatemode <= SM_FOLLOW3RD_TRANSPARENT;
    playerent *d = spect3rd ? players[p->followplayercn] : p;
    int p_baseteam = p->team == TEAM_SPECT && spect3rd ? team_base(players[p->followplayercn]->team) : team_base(p->team);
    extern GLuint minimaptex;
    int gdim = max(clmapdims.xspan, clmapdims.yspan);
    const bool cod_uav = modern_ui_hud_active();
    float radarviewsize = cod_uav ? (min(VIRTW, VIRTH) / 5.5f) : (min(VIRTW, VIRTH) / 5);
    float halfviewsize = radarviewsize/2.0f;
    float iconsize = cod_uav ? (radarentsize / 0.46f) : (radarentsize / 0.4f);
    float scaleh = radarheight/(2.0f*gdim);
    float scaled = radarviewsize/float(radarheight);
    float offd = fabs((clmapdims.yspan - clmapdims.xspan) / 2.0f);
    if(gdim < 1) { gdim = ssize/2; offd = 0; }
    float offx = gdim == clmapdims.yspan ? offd : 0;
    float offy = gdim == clmapdims.xspan ? offd : 0;
    vec rtr = vec(clmapdims.x1 - offx, clmapdims.y1 - offy, 0);
    vec rsd = vec(clmapdims.xm, clmapdims.ym, 0);
    float d2s = radarheight * radarheight / 4.0f;
    glColor3f(1.0f, 1.0f, 1.0f);
    glPushMatrix();
    const float uav_pad = 40.0f;
    vec centerpos = cod_uav ? vec(uav_pad + halfviewsize, uav_pad + halfviewsize, 0.0f)
                            : vec(VIRTW - halfviewsize - 72.0f, halfviewsize + 64.0f, 0.0f);

    if(cod_uav)
    {
        // Minimalist circular translucent UAV disc (#0B0E0D)
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(0.043f, 0.055f, 0.051f, 0.78f);
        const int disc_segs = 64;
        glBegin(GL_TRIANGLE_FAN);
        glVertex2f(centerpos.x, centerpos.y);
        loopk(disc_segs + 1)
        {
            float a = float(k) * (PI2 / float(disc_segs));
            glVertex2f(centerpos.x + cosf(a) * halfviewsize, centerpos.y + sinf(a) * halfviewsize);
        }
        glEnd();
        glEnable(GL_TEXTURE_2D);
        glColor4f(1.0f, 1.0f, 1.0f, 0.76f);
    }

    glTranslatef(centerpos.x, centerpos.y, 0);
    glRotatef(-camera1->yaw, 0, 0, 1);
    glTranslatef(-halfviewsize, -halfviewsize, 0);
    vec d4rc = vec(d->o).sub(rsd).normalize().mul(0);
    vec usecenter = vec(d->o).sub(rtr).sub(d4rc);
    if(!cod_uav) glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if(cod_uav)
    {
        circle(minimaptex, halfviewsize, halfviewsize, halfviewsize, usecenter.x/(float)gdim, usecenter.y/(float)gdim, scaleh, 63);
    }
    else
    {
        circle(minimaptex, halfviewsize, halfviewsize, halfviewsize, usecenter.x/(float)gdim, usecenter.y/(float)gdim, scaleh, 31); //Draw mimimaptext as radar background
    }
    glTranslatef(halfviewsize, halfviewsize, 0);

    if(cod_uav)
    {
        // Minimalist concentric range ring + subtle crosshair + directional FOV wedge
        glPushMatrix();
        glRotatef(camera1->yaw, 0, 0, 1);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        glLineWidth(1.0f);
        glColor4f(0.545f, 0.596f, 0.565f, 0.14f);
        glBegin(GL_LINES);
        glVertex2f(-halfviewsize * 0.92f, 0.0f); glVertex2f(halfviewsize * 0.92f, 0.0f);
        glVertex2f(0.0f, -halfviewsize * 0.92f); glVertex2f(0.0f, halfviewsize * 0.92f);
        glEnd();

        glColor4f(0.545f, 0.596f, 0.565f, 0.12f);
        glBegin(GL_LINE_LOOP);
        loopk(48)
        {
            float a = float(k) * (PI2 / 48.0f);
            glVertex2f(cosf(a) * halfviewsize * 0.52f, sinf(a) * halfviewsize * 0.52f);
        }
        glEnd();

        const float cone_r = halfviewsize * 0.80f;
        const float half_fov_rad = 36.0f * RAD;
        glBegin(GL_TRIANGLE_FAN);
        glColor4f(0.925f, 0.937f, 0.914f, 0.15f);
        glVertex2f(0.0f, 0.0f);
        glColor4f(0.431f, 0.580f, 0.478f, 0.0f);
        loopi(13)
        {
            float a = -half_fov_rad + (float(i) / 12.0f) * (2.0f * half_fov_rad);
            glVertex2f(sinf(a) * cone_r, -cosf(a) * cone_r);
        }
        glEnd();

        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        glEnable(GL_TEXTURE_2D);
        glPopMatrix();
    }

    if(!(p->isspectating() && spect3rd)) drawradarent(0, 0, p->yaw, (p->state==CS_ALIVE || p->state==CS_EDITING) ? (isattacking(p) ? 2 : 0) : 1, 2, iconsize, isattacking(p), "%s", colorname(p)); // local player
    loopv(players) // other players
    {
        playerent *pl = players[i];
        if(!pl || pl == p || !team_isactive(pl->team)) continue;
        if(OUTBORD(pl->o.x, pl->o.y)) continue;
        int pl_baseteam = team_base(pl->team);
        bool is_enemy = (p->team < TEAM_SPECT) && ((m_teammode && !isteam(p_baseteam, pl_baseteam)) || (!m_teammode && !(spect3rd && d == pl)));
        // Tactical radar UAV: show pulsing red gunfire ping + edge bearing blip (offline/bots or spec)
        bool uav_gunfire_ping = cod_uav && is_enemy && !m_mp(gamemode) && pl->state == CS_ALIVE && (lastmillis - pl->lastaction < 1200);
        if(is_enemy && !uav_gunfire_ping) continue;
        if(p->team == TEAM_SPECT && !(spect3rd && (isteam(p_baseteam, pl_baseteam) || d == pl))) continue;
        vec rtmp = vec(pl->o).sub(d->o);
        float sqr_d = rtmp.sqrxy();
        bool isok = sqr_d < d2s;
        if(uav_gunfire_ping && (isok || sqr_d < d2s * 5.76f))
        {
            rtmp.mul(scaled);
            const float ping_age = clamp(float(lastmillis - pl->lastaction) / 1200.0f, 0.0f, 1.0f);
            const float fade = 1.0f - ping_age;
            glDisable(GL_TEXTURE_2D);
            glEnable(GL_BLEND);
            if(isok)
            {
                const float ds = 7.2f;
                glColor4f(0.820f, 0.357f, 0.322f, 0.45f + 0.55f * fade); // #D15B52
                glBegin(GL_QUADS);
                glVertex2f(rtmp.x, rtmp.y - ds); glVertex2f(rtmp.x + ds, rtmp.y);
                glVertex2f(rtmp.x, rtmp.y + ds); glVertex2f(rtmp.x - ds, rtmp.y);
                glEnd();

                const float ring_r = 8.0f + ping_age * 20.0f;
                glColor4f(0.820f, 0.357f, 0.322f, fade * 0.78f);
                glBegin(GL_LINE_LOOP);
                loopk(20)
                {
                    float a = float(k) * (PI2 / 20.0f);
                    glVertex2f(rtmp.x + cosf(a) * ring_r, rtmp.y + sinf(a) * ring_r);
                }
                glEnd();
            }
            else
            {
                // Directional border gunfire blip clamped cleanly to circular UAV disc perimeter
                float len = sqrtf(rtmp.x * rtmp.x + rtmp.y * rtmp.y);
                float lim = halfviewsize - 8.5f;
                float bx = rtmp.x, by = rtmp.y;
                if(len > 0.001f)
                {
                    bx *= lim / len;
                    by *= lim / len;
                }
                const float es = 6.0f;
                glColor4f(0.820f, 0.357f, 0.322f, fade * 0.90f);
                glBegin(GL_QUADS);
                glVertex2f(bx, by - es); glVertex2f(bx + es, by);
                glVertex2f(bx, by + es); glVertex2f(bx - es, by);
                glEnd();
            }
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            glEnable(GL_TEXTURE_2D);
        }
        else if(isok && !uav_gunfire_ping)
        {
            drawradarent(rtmp.mul(scaled).x, rtmp.y, pl->yaw, pl->state==CS_ALIVE ? (isattacking(pl) ? 2 : 0) : 1, spect3rd && d == pl ? 2 : pl_baseteam, iconsize, isattacking(pl), "%s", colorname(pl));
        }
    }
    if(m_flags_)
    {
        glColor4f(1.0f, 1.0f, 1.0f, (sinf(lastmillis / 100.0f) + 1.0f) / 2.0f);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        float d2c = 1.6f * radarentsize/16.0f;
        loopi(2) // flag items
        {
            flaginfo &f = flaginfos[i];
            entity *e = f.flagent;
            bool hasflagent = e && e->x != -1 && e->y != -1; // no base for flagentitydummies (HTF on maps without bases)
            if(hasflagent)
            {
                vec pos = vec(e->x, e->y, 0).sub(d->o);
                if(pos.sqrxy() < d2s)
                {
                    pos.mul(scaled);
                    drawradarent(pos.x, pos.y, 0, m_ktf ? 2 : f.team, 3, iconsize, false); // draw bases [circle doesn't need rotating]
                }
            }
            if((f.state == CTFF_INBASE && hasflagent) || f.state == CTFF_DROPPED)
            {
                vec cpos = vec(f.pos.x, f.pos.y, f.pos.z).sub(d->o);
                if(cpos.sqrxy() < d2s)
                {
                    cpos.mul(scaled);
                    float flgoff=radarentsize/0.68f;
                    float ryaw=(camera1->yaw-45)*RAD;
                    float offx=flgoff*cosf(-ryaw);
                    float offy=flgoff*sinf(-ryaw);
                    drawradarent(cpos.x+offx, cpos.y-offy, camera1->yaw, 3, m_ktf ? 2 : f.team, iconsize, false); // draw flag on entity pos or whereever dropped
                }
            }
            if(f.state == CTFF_STOLEN)
            {
                if(m_teammode && !m_ktf && player1->team == TEAM_SPECT && (p->spectatemode == SM_DEATHCAM || p->spectatemode > SM_FOLLOW3RD_TRANSPARENT)) continue;
                vec apos(d2c, -d2c, 0);
                if(f.actor)
                {
                    apos.add(f.actor->o);
                    bool tm = i != p_baseteam;
                    if(m_htf) tm = !tm;
                    else if(m_ktf) tm = true;
                    if(tm)
                    {
                        apos.sub(d->o);
                        if(apos.sqrxy() < d2s)
                        {
                            apos.mul(scaled);
                            drawradarent(apos.x, apos.y, camera1->yaw, 3, m_ktf ? 2 : f.team, iconsize, true); // draw near flag thief
                        }
                    }
                }
            }
        }
    }
    glEnable(GL_BLEND);
    glPopMatrix();
    if(cod_uav)
    {
        // Minimalist circular 1px hairline border (#2C3530) + subtle cardinal tick notches
        glDisable(GL_TEXTURE_2D);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glLineWidth(1.0f);
        glColor4f(0.173f, 0.208f, 0.188f, 0.92f);
        const int ring_segs = 64;
        glBegin(GL_LINE_LOOP);
        loopk(ring_segs)
        {
            float a = float(k) * (PI2 / float(ring_segs));
            glVertex2f(centerpos.x + cosf(a) * halfviewsize, centerpos.y + sinf(a) * halfviewsize);
        }
        glEnd();

        // Subtle inward cardinal ticks (E/S/W sage-grey, N muted brass accent)
        const float r_out = halfviewsize;
        const float r_in  = halfviewsize - 7.0f;
        glBegin(GL_LINES);
        glColor4f(0.847f, 0.635f, 0.227f, 0.80f); // N (#D8A23A)
        glVertex2f(centerpos.x, centerpos.y - r_out); glVertex2f(centerpos.x, centerpos.y - r_in);
        glColor4f(0.545f, 0.596f, 0.565f, 0.45f); // E/S/W
        glVertex2f(centerpos.x + r_out, centerpos.y); glVertex2f(centerpos.x + r_in, centerpos.y);
        glVertex2f(centerpos.x, centerpos.y + r_out); glVertex2f(centerpos.x, centerpos.y + r_in);
        glVertex2f(centerpos.x - r_out, centerpos.y); glVertex2f(centerpos.x - r_in, centerpos.y);
        glEnd();

        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        glEnable(GL_TEXTURE_2D);
        return;
    }
    // eye candy:
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor3f(1, 1, 1);
    static Texture *bordertex = NULL;
    if(!bordertex) bordertex = textureload("packages/misc/compass-base.png", 3);
    quad(bordertex->id, centerpos.x-halfviewsize-16, centerpos.y-halfviewsize-16, radarviewsize+32, 0, 0, 1, 1);
    if(!hidecompass)
    {
        static Texture *compasstex = NULL;
        if(!compasstex) compasstex = textureload("packages/misc/compass-rose.png", 3);
        glPushMatrix();
        glTranslatef(centerpos.x, centerpos.y, 0);
        glRotatef(-camera1->yaw, 0, 0, 1);
        quad(compasstex->id, -halfviewsize-8, -halfviewsize-8, radarviewsize+16, 0, 0, 1, 1);
        glPopMatrix();
    }
}

void drawradar(playerent *p, int w, int h)
{
    if(showmap) drawradar_showmap(p,w,h);
    else drawradar_vicinity(p,w,h);
}

void drawteamicons(int w, int h, bool spect)
{
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor3f(1, 1, 1);
    static Texture *icons = NULL;
    if(!icons) icons = textureload("packages/misc/teamicons.png", 3);
    if(player1->team < TEAM_SPECT || spect) quad(icons->id, VIRTW-VIRTH/12-10, 10, VIRTH/12, team_base(spect ? players[player1->followplayercn]->team : player1->team) ? 0.5f : 0, 0, 0.49f, 1.0f);
}

int damageblendmillis = 0;
void *damageblendplayer = NULL;

VARFP(damagescreen, 0, 1, 1, { if(!damagescreen) damageblendmillis = 0; });
VARP(damagescreenfactor, 1, 7, 100);
VARP(damagescreenalpha, 1, 45, 100);
VARP(damagescreenfade, 0, 125, 1000);

void damageblend(int n, void *p)
{
    if(!damagescreen) return;
    if(lastmillis > damageblendmillis || damageblendplayer != p) damageblendmillis = lastmillis;
    damageblendmillis = min(damageblendmillis + n * damagescreenfactor, lastmillis + 3999);
    damageblendplayer = p;
}

inline char rangecolor(int val, const char *colors, int thres1, int thres2, int thres3)
{
    if(val < thres1) return colors[0];
    else if(val < thres2) return colors[1];
    else if(val < thres3) return colors[2];
    return colors[3];
}

string enginestateinfo = "";
COMMANDF(getEngineState, "", () { result(enginestateinfo); });

VARP(gametimedisplay,0,1,2);
VARP(dbgpos,0,0,1);
VARP(showtargetname,0,1,1);
VARP(showspeed, 0, 0, 1);
VAR(blankouthud, 0, 0, 10000); //for "clean" screenshot
VARP(overviewflags, 0, 1, 2); // SM_OVERVIEW flag rendering: 0:regular, 1:model-askew 2:radarents
string gtime;
int dimeditinfopanel = 255;


const char *ghoststrings[] =
{
  "none", "deathcam", "chase 1st", "chase 3rd [O]", "chase 3rd [A]", "fly", "overview", ""
};

void gl_drawhud(int w, int h, int curfps, int nquads, int curvert, bool underwater, int elapsed)
{
    if(blankouthud > 0) { blankouthud -= elapsed; return; }
    else blankouthud = 0;
    playerent *p = camera1->type<ENT_CAMERA ? (playerent *)camera1 : player1;
    bool spectating = player1->isspectating();
    bool is_spect = (player1->spectatemode >= SM_FOLLOW1ST && player1->spectatemode <= SM_FOLLOW3RD_TRANSPARENT &&
        players.inrange(player1->followplayercn) && players[player1->followplayercn]);

    glDisable(GL_DEPTH_TEST);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, VIRTW, VIRTH, 0, -1, 1);
    glEnable(GL_BLEND);

    if(underwater)
    {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4ub(hdr.watercolor[0], hdr.watercolor[1], hdr.watercolor[2], 102);

        glBegin(GL_TRIANGLE_STRIP);
        glVertex2f(0, 0);
        glVertex2f(VIRTW, 0);
        glVertex2f(0, VIRTH);
        glVertex2f(VIRTW, VIRTH);
        glEnd();
    }

    if(!(postfx_is_active() && postfx_reactive) && lastmillis < damageblendmillis && damageblendplayer == p)
    {
        static Texture *damagetex = NULL;
        if(!damagetex) damagetex = textureload("packages/misc/damage.png", 3);

        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, damagetex->id);
        float fade = damagescreenalpha/100.0f;
        if(damageblendmillis - lastmillis < damagescreenfade)
            fade *= float(damageblendmillis - lastmillis)/damagescreenfade;
        glColor4f(fade, fade, fade, fade);

        glBegin(GL_TRIANGLE_STRIP);
        glTexCoord2f(0, 0); glVertex2f(0, 0);
        glTexCoord2f(1, 0); glVertex2f(VIRTW, 0);
        glTexCoord2f(0, 1); glVertex2f(0, VIRTH);
        glTexCoord2f(1, 1); glVertex2f(VIRTW, VIRTH);
        glEnd();
    }

    draw_low_health_vignette(p);

    glEnable(GL_TEXTURE_2D);

    playerent *targetplayer = playerincrosshair();
    bool menu = menuvisible();
    bool command = getcurcommand(NULL) ? true : false;
    bool reloading = p->weaponsel && p->weaponsel->reloading && lastmillis < p->weaponsel->reloading + weapon_variant_reload(p, p->weaponsel->type);
    if((p->state==CS_ALIVE || p->state==CS_EDITING) && !modern_ui_menu_interactive())
    {
        bool drawteamwarning = crosshairteamsign && targetplayer && isteam(targetplayer->team, p->team) && targetplayer->state==CS_ALIVE;
        if(!reloading && p->weaponsel) p->weaponsel->renderaimhelp(drawteamwarning);
        if(p == player1)
        {
            if(!reloading) draw_ads_dot();
            draw_hitmarker();
        }
        if(!editmode && !showmap) drawktfindicator(p);
    }

    // glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); // without below condition it was always set in drawdmgindicator()
    if(damageindicatorplayer == p || (is_spect && getclient(player1->followplayercn) == damageindicatorplayer)) drawdmgindicator(p);
    draw_grenade_warning(p);

    if(p->state==CS_ALIVE && !hidehudequipment && !modern_ui_hud_active() && !gunplay_is_modern_hud()) drawequipicons(p);

    if(!editmode && !modern_ui_menu_interactive())
    {
        if((!hideradar || showmap) && player1->spectatemode <= SM_FLY) drawradar(p, w, h); // EDITMINIMAP: radar/showmap in editmode will be out-of-date
        glMatrixMode(GL_MODELVIEW);
        if(!hideteam && m_teammode && !modern_ui_hud_active()) drawteamicons(w, h, is_spect);
        glMatrixMode(GL_PROJECTION);
    }

    char *infostr = editinfo();
    int commandh = HUDPOS_Y_BOTTOMLEFT + FONTH;
    if(command) commandh -= rendercommand(-1, HUDPOS_Y_BOTTOMLEFT, int(float(VIRTW) * 0.56f) - FONTH); // dryrun to get height
    else if(infostr)
    {
        glPushMatrix();
        glLoadIdentity();
        glOrtho(0, VIRTW * 2, VIRTH * 2, 0, -1, 1);
        glScalef(1.0, 1.0, 1.0); //set scale
        draw_text(infostr, 48, VIRTH * 2 - 3 * FONTH);
        glPopMatrix();
    }
    else if(targetplayer && showtargetname && !modern_ui_hud_active())
    {
        defformatstring(tpinfo)("%s [cn:%d]", colorname(targetplayer), targetplayer->clientnum);
        draw_text(tpinfo, HUDPOS_X_BOTTOMLEFT, HUDPOS_Y_BOTTOMLEFT);
    }
    glLoadIdentity();
    glOrtho(0, VIRTW*2, VIRTH*2, 0, -1, 1);
    extern void r_accuracy(int h);
    extern void *scoremenu;
    extern gmenu *curmenu;
    if(!is_spect && !editmode && !watchingdemo && !command && curmenu == scoremenu) r_accuracy(commandh);
    if(!hideconsole && !modern_ui_menu_interactive())
    {
        extern int conopen;
        const bool shift_below_uav = modern_ui_hud_active() && !conopen && !hideradar && !editmode && !showmap && player1->spectatemode <= SM_FLY;
        if(shift_below_uav)
        {
            const float uav_diam = min(VIRTW, VIRTH) / 5.5f;
            const float offset_2x = (40.0f + uav_diam + 14.0f) * 2.0f;
            glMatrixMode(GL_MODELVIEW);
            glPushMatrix();
            glTranslatef(0.0f, offset_2x, 0.0f);
            renderconsole();
            glPopMatrix();
            glMatrixMode(GL_PROJECTION);
        }
        else
        {
            renderconsole();
        }
    }
    formatstring(enginestateinfo)("%d %d %d %d %d", curfps, lod_factor(), nquads, curvert, xtraverts);

    string ltime, text;
    const char *ltimeformat = getalias("wallclockformat");
    bool wallclock = ltimeformat && *ltimeformat;
    //wallclockformat beginning with "U" shows UTC/GMT time
    if(wallclock) filtertext(ltime, timestring(*ltimeformat != 'U', ltimeformat + int(*ltimeformat == 'U')), FTXT_TOLOWER);

    if(showstats)
    {
        if(showstats==2 && !dbgpos && !modern_ui_hud_active())
        {
            int left = (VIRTW-225-10)*2, top = (VIRTH*7/8)*2, ttll = VIRTW*2 - 3*FONTH/2, lf = lod_factor();
            blendbox(left - 24, top - 24, VIRTW*2 - 72, VIRTH*2 - 48, true, -1);

            draw_text("fps", left - (text_width("fps") + FONTH/2), top);
            draw_text("lod", left - (text_width("lod") + FONTH/2), top + 80);
            draw_text("wqd", left - (text_width("wqd") + FONTH/2), top + 160);
            draw_text("wvt", left - (text_width("wvt") + FONTH/2), top + 240);
            draw_text("evt", left - (text_width("evt") + FONTH/2), top + 320);

            formatstring(text)("\f%c%d", rangecolor(curfps, "xwvu", 30, 100, 150), curfps);             draw_text(text, ttll - text_width(text), top);
            formatstring(text)("\f%c%d", rangecolor(lf, "uvwx", 199, 299, 399), lf);                    draw_text(text, ttll - text_width(text), top + 80);
            formatstring(text)("\f%c%d", rangecolor(nquads, "uvwx", 3999, 5999, 7999), nquads);         draw_text(text, ttll - text_width(text), top + 160);
            formatstring(text)("\f%c%d", rangecolor(curvert, "uvwx", 3999, 5999, 7999), curvert);       draw_text(text, ttll - text_width(text), top + 240);
            formatstring(text)("\f%c%d", rangecolor(xtraverts, "uvwx", 3999, 5999, 7999), xtraverts);   draw_text(text, ttll - text_width(text), top + 320);

            if(wallclock) draw_text(ltime, ttll - text_width(ltime), top - 90);
            if(unsavededits) draw_text("U", ttll - text_width("U"), top - 90 - (wallclock ? 2*FONTH/2 : 0));
        }
        else
        {
            if(dbgpos)
            {
                pushfont("mono");
                formatstring(text)("%05.2f YAW", camera1->yaw);     draw_text(text, VIRTW*2 - ( text_width(text) + FONTH ), VIRTH*2 - 17*FONTH/2);
                formatstring(text)("%05.2f PIT", camera1->pitch);   draw_text(text, VIRTW*2 - ( text_width(text) + FONTH ), VIRTH*2 - 15*FONTH/2);
                formatstring(text)("%05.2f X  ", camera1->o.x);     draw_text(text, VIRTW*2 - ( text_width(text) + FONTH ), VIRTH*2 - 13*FONTH/2);
                formatstring(text)("%05.2f Y  ", camera1->o.y);     draw_text(text, VIRTW*2 - ( text_width(text) + FONTH ), VIRTH*2 - 11*FONTH/2);
                formatstring(text)("%05.2f Z  ", camera1->o.z);     draw_text(text, VIRTW*2 - ( text_width(text) + FONTH ), VIRTH*2 - 9*FONTH/2);
                popfont();
            }
            if(modern_ui_hud_active() || gunplay_is_modern_hud())
            {
                if(!modern_ui_hud_active())
                {
                    // Sit cleanly above the bottom-left Health card so top-left mini-console never overlaps
                    const int hud_x = FONTH * 2;
                    int hud_y = VIRTH*2 - 640;
                    int row = 0;
                    defformatstring(c_val)("fps %d", curfps);
                    draw_text(c_val, hud_x, hud_y + row * FONTH);
                    row++;
                    if(showperf)
                    {
                        const PerfStats &ps = perf_cached_stats();
                        if(ps.sample_count > 0)
                        {
                            defformatstring(p_val)("%.2fms | 1%% %.0f | p99 %.2fms", ps.avg_ms, ps.low1_fps, ps.p99_ms);
                            draw_text(p_val, hud_x, hud_y + row * FONTH);
                            row++;
                            if(showperf >= 2)
                            {
                                defformatstring(s_val)("upd %.2f rnd %.2f dep %.2f swp %.2f",
                                    ps.stage_avg_ms[PERF_STAGE_WORLD],
                                    ps.stage_avg_ms[PERF_STAGE_RENDER],
                                    ps.stage_avg_ms[PERF_STAGE_READDEPTH],
                                    ps.stage_avg_ms[PERF_STAGE_SWAP]);
                                draw_text(s_val, hud_x, hud_y + row * FONTH);
                                row++;
                            }
                        }
                    }
                    if(wallclock) { draw_text(ltime, hud_x, hud_y + row * FONTH); row++; }
                    if(unsavededits) draw_text("U", hud_x, hud_y + row * FONTH);
                }
                else
                {
                    if(wallclock) draw_text(ltime, FONTH * 2, VIRTH*2 - 640);
                    if(unsavededits) draw_text("U", FONTH * 2, VIRTH*2 - (wallclock ? 600 : 640));
                }
            }
            else
            {
                defformatstring(c_val)("fps %d", curfps);         draw_text(c_val, VIRTW*2 - ( text_width(c_val) + FONTH ), VIRTH*2 - 3*FONTH/2);

                if(showperf)
                {
                    const PerfStats &ps = perf_cached_stats();
                    if(ps.sample_count > 0)
                    {
                        defformatstring(p_val)("%.2fms | 1%% %.0f | p99 %.2fms", ps.avg_ms, ps.low1_fps, ps.p99_ms);
                        draw_text(p_val, VIRTW*2 - ( text_width(p_val) + FONTH ), VIRTH*2 - 5*FONTH/2);
                        if(showperf >= 2)
                        {
                            defformatstring(s_val)("upd %.2f rnd %.2f dep %.2f swp %.2f",
                                ps.stage_avg_ms[PERF_STAGE_WORLD],
                                ps.stage_avg_ms[PERF_STAGE_RENDER],
                                ps.stage_avg_ms[PERF_STAGE_READDEPTH],
                                ps.stage_avg_ms[PERF_STAGE_SWAP]);
                            draw_text(s_val, VIRTW*2 - ( text_width(s_val) + FONTH ), VIRTH*2 - 7*FONTH/2);
                        }
                    }
                }

                if(wallclock) draw_text(ltime, VIRTW*2 - text_width(ltime) - FONTH, VIRTH*2 - (showperf >= 2 ? 9 : (showperf ? 7 : 5))*FONTH/2);
                if(unsavededits) draw_text("U", VIRTW*2 - text_width("U") - FONTH, VIRTH*2 - ((wallclock ? 2 : 0) + (showperf >= 2 ? 9 : (showperf ? 7 : 5)))*FONTH/2);
            }
        }
    }
    else if(wallclock)
    {
        if(modern_ui_hud_active()) draw_text(ltime, FONTH * 2, VIRTH*2 - 640);
        else draw_text(ltime, VIRTW*2 - text_width(ltime) - FONTH, VIRTH*2 - 3*FONTH/2);
    }

    if(editmode && !hideeditinfopanel)
    {
        static int lasteditip = 0;
        static char *editip = NULL;
        if(!lasteditip || totalmillis - lasteditip > editinfopanelmillis)
        { // update edit info panel
            lasteditip = totalmillis;
            const char *editipfunc = getalias("updateeditinfopanel");
            DELSTRING(editip);
            editip = executeret(editipfunc);
        }
        if(editip && dimeditinfopanel)
        {
            int w, h;
            text_bounds(editip, w, h, -1);
            draw_text(editip, VIRTW*2 - w - FONTH, VIRTH*13/8 - h, 255, 255, 255, dimeditinfopanel);
        }
        dimeditinfopanel += elapsed;
        if(dimeditinfopanel > 255) dimeditinfopanel = 255;
    }

    if(!intermission && lastgametimeupdate!=0)
    {
        int cssec = (gametimecurrent+(lastmillis-lastgametimeupdate))/1000;
        int gtsec = cssec%60;
        int gtmin = cssec/60;
        if(gametimedisplay == 1)
        {
            int gtmax = gametimemaximum/60000;
            gtmin = gtmax - gtmin;
            if(gtsec!=0)
            {
                gtmin -= 1;
                gtsec = 60 - gtsec;
            }
        }
        formatstring(gtime)("%02d:%02d", gtmin, gtsec);
        if(gametimedisplay && !modern_ui_hud_active()) draw_text(gtime, (VIRTW-225-10)*2 - (text_width(gtime)/2 + FONTH/2), 20);
    }

    if(hidevote < 2 && multiplayer(NULL))
    {
        extern votedisplayinfo *curvote;

        if(curvote && curvote->millis >= totalmillis && !(hidevote == 1 && curvote->localplayervoted && curvote->result == VOTE_NEUTRAL))
        {
            const int left = 2 * HUDPOS_X_BOTTOMLEFT, top = VIRTH;
            defformatstring(str)("%s called a vote:", curvote->owner ? colorname(curvote->owner) : "");
            draw_text(str, left, top + 240, 255, 255, 255, votealpha);
            draw_text(curvote->desc, left, top + 320, 255, 255, 255, votealpha);
            draw_text("----", left, top + 400, 255, 255, 255, votealpha);
            formatstring(str)("%d yes vs. %d no", curvote->stats[VOTE_YES], curvote->stats[VOTE_NO]);
            draw_text(str, left, top + 480, 255, 255, 255, votealpha);

            switch(curvote->result)
            {
                case VOTE_NEUTRAL:
                    drawvoteicon(left, top, 0, 0, false);
                    if(!curvote->localplayervoted)
                        draw_text("\f3press F1/F2 to vote yes or no", left, top+560, 255, 255, 255, votealpha);
                    break;
                default:
                    drawvoteicon(left, top, (curvote->result-1)&1, 1, false);
                    formatstring(str)("\f3vote %s", curvote->result == VOTE_YES ? "PASSED" : "FAILED");
                    draw_text(str, left, top + 560, 255, 255, 255, votealpha);
                    break;
            }
        }
    }
    //else draw_textf("%c%d here F1/F2 will be praised during a vote", 20*2, VIRTH+560, '\f', 0); // see position (left/top) setting in block above

    if(menu) rendermenu();
    else if(command)
	{
		int offsetx = 40 + ((editmode && (showeditingsettings >= 2 || keepshowingeditingsettingstill)) ? ((showeditingsettings == 2 && keepshowingeditingsettingstill == 0) ? 2*VIRTW/32 : VIRTW/4) : 0);
		renderdoc(offsetx, VIRTH, max(commandh*2 - VIRTH, 0));
	}

    if(!hidespecthud && !menu && p->state==CS_DEAD && p->spectatemode<=SM_DEATHCAM)
    {
        glLoadIdentity();
        glOrtho(0, VIRTW*3/2, VIRTH*3/2, 0, -1, 1);
        const int left = (VIRTW)*3/2, top = (VIRTH*3/2)*3/4;
        draw_textf("SPACE to change view", left - (text_width("SCROLL to change player") + FONTH/2), top);
        if(multiplayer(NULL) || watchingdemo) draw_textf("SCROLL to change player", left - (text_width("SCROLL to change player") + FONTH/2), top+80);
    }

    if(editmode)
    {
        extern void renderhudtexturepreviews();
        extern void rendereditingsettings();
        renderhudtexturepreviews();
        rendereditingsettings();
    }

    if(ispaused)
    {
        glLoadIdentity();
        const char* matchpaused = "MATCH PAUSED";
        const double matchpausedfontfactor = 3 / 2.0f;
        glOrtho(0, VIRTW * matchpausedfontfactor, VIRTH * matchpausedfontfactor, 0, -1, 1);
        const int left = (VIRTW * matchpausedfontfactor) / 2 - text_width(matchpaused) / 2;
        const int top = (VIRTH * matchpausedfontfactor) * 5 / 6;
        draw_text(matchpaused, left, top);
    }

    /* * /
    glLoadIdentity();
    glOrtho(0, VIRTW*3/2, VIRTH*3/2, 0, -1, 1);
    const int tbMSGleft = (VIRTW*3/2)*5/6;
    const int tbMSGtop = (VIRTH*3/2)*7/8;
    draw_textf("!TEST BUILD!", tbMSGleft, tbMSGtop);
    / * */

    if(showspeed && !menu)
    {
        glLoadIdentity();
        glPushMatrix();
        glOrtho(0, VIRTW, VIRTH, 0, -1, 1);
        glScalef(0.8, 0.8, 1);
        draw_textf("Speed: %.2f", VIRTW/2, VIRTH, p->vel.magnitudexy());
        glPopMatrix();
    }

    if(!hidespecthud && spectating && player1->spectatemode!=SM_DEATHCAM && !modern_ui_hud_active())
    {
        glLoadIdentity();
        glOrtho(0, VIRTW*2, VIRTH*2, 0, -1, 1);
        int virtposx = (VIRTW*2)/40;
        int virtposy = (VIRTH*2)/10;
        const char *specttext = "GHOST";
        if(player1->team == TEAM_SPECT) specttext = "GHOST";
        else if(player1->team == TEAM_CLA_SPECT) specttext = "[CLA]";
        else if(player1->team == TEAM_RVSF_SPECT) specttext = "[RVSF]";
        draw_text(specttext, virtposx, virtposy*7);

        extern bool smoverviewflyforbidden();
        int lastvalid = smoverviewflyforbidden() ? SM_FLY : SM_OVERVIEW;
        int smprev = player1->spectatemode > SM_FOLLOW1ST ? (player1->spectatemode - 1) : lastvalid;
        int smnext = player1->spectatemode < lastvalid ? (player1->spectatemode + 1) : SM_FOLLOW1ST;
        int gtoffx = 250; // static offset /hoping/ to be longer than the longest(!font?) specttext
        draw_textf("\fZ%s", virtposx + gtoffx, virtposy*7 - FONTH, ghoststrings[smprev]);
        draw_textf("\fY%s", virtposx + gtoffx, virtposy*7, ghoststrings[player1->spectatemode]);
        draw_textf("\fZ%s", virtposx + gtoffx, virtposy*7 + FONTH, ghoststrings[smnext]);

        if(is_spect)
        {
            defformatstring(name)("Player %s [cn:%d]", colorname(players[player1->followplayercn]), player1->followplayercn);
            draw_text(name, virtposx, virtposy*8);
        }
    }

    if(p->state == CS_ALIVE || (p->state == CS_DEAD && p->spectatemode == SM_DEATHCAM))
    {
        glLoadIdentity();
        glOrtho(0, VIRTW/2, VIRTH/2, 0, -1, 1);

        if(p->state == CS_ALIVE && !hidehudequipment && !modern_ui_hud_active())
        {
            if(modern_ui_hud_active() || gunplay_is_modern_hud())
            {
                draw_modern_hud(p);
            }
            else
            {
                pushfont("huddigits");
                draw_textf("%d", HUDPOS_HEALTH + HUDPOS_NUMBERSPACING, 823, p->health);
                if(p->armour) draw_textf("%d", HUDPOS_ARMOUR + HUDPOS_NUMBERSPACING, 823, p->armour);
                if(p->weaponsel && valid_weapon(p->weaponsel->type))
                {
                    glMatrixMode(GL_MODELVIEW);
                    if (p->weaponsel->type!=GUN_GRENADE) p->weaponsel->renderstats();
                    else if (p->prevweaponsel->type==GUN_AKIMBO || p->prevweaponsel->type==GUN_PISTOL) p->weapons[p->akimbo ? GUN_AKIMBO : GUN_PISTOL]->renderstats();
                    else p->weapons[getprevweaponsel(p)]->renderstats();
                    if(p->mag[GUN_GRENADE]) p->weapons[GUN_GRENADE]->renderstats();
                    glMatrixMode(GL_PROJECTION);
                }
                popfont();
            }
        }

        if((m_flags_ || m_teammode) && !hideteamscorehud)
        {
            glLoadIdentity();
            glOrtho(0, VIRTW, VIRTH, 0, -1, 1);
            glColor4f(1.0f, 1.0f, 1.0f, 0.2f);
            turn_on_transparency(255);
            int scores[4], offs = m_flags_ ? 0 : 2;
            calcteamscores(scores);
            const char *cc = scores[offs] > 99 || scores[offs + 1] > 99 ? "31" : "55";

            const float base_x = gunplay_is_modern_hud() ? (VIRTW * 0.5f - 120.0f) : (VIRTW / 4.0f * 3.0f);
            const float icon_y = gunplay_is_modern_hud() ? 42.0f : 1650.0f;
            const float text_y = gunplay_is_modern_hud() ? 50.0f : 1590.0f;

            if(!modern_ui_hud_active() && (!offs || scores[2] || scores[3])) loopi(2) // flag state or frag-counter
            {
                bool inbase = flaginfos[i].state == CTFF_INBASE || offs;
                drawctficon(i*120+base_x, icon_y, 120, i + (inbase || flagscorehudtransparency == 2 ? 0 : 2), offs / 2, 1/4.0f, inbase || !flagscorehudtransparency ? 255 : 100);
                if(m_teammode)
                {
                    defformatstring(count)("\f%c%d", cc[i], scores[i + offs]);
                    int countwidth = text_width(count);
                    draw_text(count, i * 120 + base_x + (countwidth > 114 ? (i ? 3 : (120 - countwidth - 3)) : (60 - countwidth / 2)), text_y);
                }
            }
            if(!offs)
            {
                // big flag-stolen icon
                int ft = 0;
                if((flaginfos[0].state==CTFF_STOLEN && flaginfos[0].actor == p && flaginfos[0].ack) ||
                   (flaginfos[1].state==CTFF_STOLEN && flaginfos[1].actor == p && flaginfos[1].ack && ++ft))
                {
                    drawctficon(VIRTW-225-10, VIRTH*5/8, 225, ft, 1, 1/2.0f, (sinf(lastmillis/100.0f)+1.0f) *128);
                }
            }
        }
    }

    if(!hidehudmsgs) hudmsgs.render();

    glLoadIdentity();
    glOrtho(0, VIRTW, VIRTH, 0, -1, 1);
    if(m_flags_ && player1->spectatemode==SM_OVERVIEW && overviewflags==2)
    {
        float iconsize = radarentsize/0.2f;
        vec coordtrans = vec(VIRTW/(1.0f*clmapdims.xspan+4), VIRTH/(1.0f*clmapdims.yspan+4), 1); // compare orthd for SM_OVERVIEW in setperspective()
        vec coordcenter = vec(clmapdims.x1+clmapdims.xspan/2,clmapdims.y1+clmapdims.yspan/2,0);
        bool axisxoff = clmapdims.xspan < clmapdims.yspan; // the axis of the not-gdim coordspan needs fixing
        float axisscale = (1000.0f / (axisxoff ? (clmapdims.yspan/(1.0f*clmapdims.xspan)) : (clmapdims.xspan/(1.0f*clmapdims.yspan))))/1000.0f; // not used if !axisdiff
        if(axisxoff)
        {
            coordtrans.x *= axisscale;
        }else{
            coordtrans.y *= axisscale;
        }
        glColor4f(1.0f, 1.0f, 1.0f, (sinf(lastmillis / 100.0f) + 1.0f) / 2.0f);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        loopi(2) // flag items
        {
            flaginfo &f = flaginfos[i];
            entity *e = f.flagent;
            bool hasflagent = e && e->x != -1 && e->y != -1; // no base for flagentitydummies (HTF on maps without bases)
            if(hasflagent)
            {
                vec pos = vec((e->x-coordcenter.x)*coordtrans.x, (e->y-coordcenter.y)*coordtrans.y, 0);
                drawradarent(pos.x+VIRTW/2, pos.y+VIRTH/2, 0, m_ktf ? 2 : f.team, 3, iconsize, false); // draw bases
            }
            if((f.state == CTFF_INBASE && hasflagent) || f.state == CTFF_DROPPED)
            {
                vec cpos = vec((f.pos.x-coordcenter.x)*coordtrans.x, (f.pos.y-coordcenter.y)*coordtrans.y, f.pos.z);
                float flgoff=fabs(radarentsize*2.1f);
                drawradarent(cpos.x+flgoff+VIRTW/2, cpos.y-flgoff+VIRTH/2, 0, 3, m_ktf ? 2 : f.team, iconsize, false); // draw on entity pos or whereever dropped
            }
            if(f.state == CTFF_STOLEN)
            {
                float d2c = 1.6f * radarentsize/16.0f;
                vec apos(d2c, -d2c, 0);
                if(f.actor)
                {
                    apos.add(f.actor->o).sub(coordcenter);
                    bool tm = i != team_base(player1->team);
                    if(m_htf) tm = !tm;
                    else if(m_ktf) tm = true;
                    if(tm)
                    {
                        apos.x *= coordtrans.x;
                        apos.y *= coordtrans.y;
                        drawradarent(apos.x+VIRTW/2, apos.y+VIRTH/2, 0, 3, m_ktf ? 2 : f.team, iconsize, true); // draw near flag thief
                    }
                }
            }
        }
    }
    if(command)
    {
        const int cmd_y_shift = (modern_ui_hud_active() && showstats > 0) ? -44 : 0;
        const float box_x = float(HUDPOS_X_BOTTOMLEFT) - 10.0f;
        const float box_y = float(commandh + cmd_y_shift) - 8.0f;
        const float box_w = float(VIRTW) * 0.56f;
        const float box_h = float((HUDPOS_Y_BOTTOMLEFT + FONTH) - commandh) + 16.0f;
        hud_fill_rect(box_x, box_y, box_w, box_h, 0.063f, 0.082f, 0.075f, 0.86f);
        hud_stroke_rect(box_x, box_y, box_w, box_h, 0.275f, 0.329f, 0.294f, 0.80f);
        hud_fill_rect(box_x, box_y, 3.0f, box_h, 0.886f, 0.659f, 0.212f, 0.95f);
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        rendercommand(HUDPOS_X_BOTTOMLEFT, HUDPOS_Y_BOTTOMLEFT + cmd_y_shift, int(box_w) - FONTH);
    }

    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);

    glMatrixMode(GL_MODELVIEW);
}


Texture *startscreen = NULL;

void loadingscreen(const char *fmt, ...)
{
    if(!startscreen) startscreen = textureload("packages/misc/startscreen.png", 3);

    glEnable(GL_TEXTURE_2D);
    glDisable(GL_DEPTH_TEST);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, VIRTW, VIRTH, 0, -1, 1);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glClearColor(0, 0, 0, 1);
    glColor3f(1, 1, 1);

    loopi(fmt ? 1 : 2)
    {
        glClear(GL_COLOR_BUFFER_BIT);
        quad(startscreen->id, (VIRTW-VIRTH)/2, 0, VIRTH, 0, 0, 1);
        if(fmt)
        {
            glEnable(GL_BLEND);
            defvformatstring(str, fmt, fmt);
            int w = text_width(str);
            draw_text(str, w>=VIRTW ? 0 : (VIRTW-w)/2, VIRTH*3/4);
            glDisable(GL_BLEND);
        }
        SDL_GL_SwapWindow(screen);
    }

    glDisable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);
}

static void bar(float bar, int o, float r, float g, float b)
{
    int side = 2*FONTH;
    float x1 = side, x2 = bar*(VIRTW*1.2f-2*side)+side;
    float y1 = o*FONTH;
    glColor3f(0.3f, 0.3f, 0.3f);
    glBegin(GL_TRIANGLE_STRIP);
    loopk(10)
    {
       float c = 1.2f*cosf(PI/2 + k/9.0f*PI), s = 1 + 1.2f*sinf(PI/2 + k/9.0f*PI);
       glVertex2f(x2 - c*FONTH, y1 + s*FONTH);
       glVertex2f(x1 + c*FONTH, y1 + s*FONTH);
    }
    glEnd();

    glColor3f(r, g, b);
    glBegin(GL_TRIANGLE_STRIP);
    loopk(10)
    {
       float c = cosf(PI/2 + k/9.0f*PI), s = 1 + sinf(PI/2 + k/9.0f*PI);
       glVertex2f(x2 - c*FONTH, y1 + s*FONTH);
       glVertex2f(x1 + c*FONTH, y1 + s*FONTH);
    }
    glEnd();
}

void show_out_of_renderloop_progress(float bar1, const char *text1, float bar2, const char *text2)   // also used during loading
{
    c2skeepalive();

    glDisable(GL_DEPTH_TEST);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, VIRTW*1.2f, VIRTH*1.2f, 0, -1, 1);

    glLineWidth(3);

    if(text1)
    {
        bar(1, 1, 0.1f, 0.1f, 0.1f);
        if(bar1>0) bar(bar1, 1, 0.2f, 0.2f, 0.2f);
    }

    if(bar2>0)
    {
        bar(1, 3, 0.1f, 0.1f, 0.1f);
        bar(bar2, 3, 0.2f, 0.2f, 0.2f);
    }

    glLineWidth(1);

    glEnable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);

    if(text1) draw_text(text1, 2*FONTH, 1*FONTH + FONTH/2);
    if(bar2>0) draw_text(text2, 2*FONTH, 3*FONTH + FONTH/2);

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);

    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();

    glEnable(GL_DEPTH_TEST);
    SDL_GL_SwapWindow(screen);
}
