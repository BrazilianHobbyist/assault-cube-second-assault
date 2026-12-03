#pragma once

struct PostFXParams
{
    float ads_alpha;
    float sprint_alpha;
    float slide_alpha;
    float low_hp_alpha;
    float damage_pulse;
    float time_seconds;
    bool  underwater;
    float near_plane;
    float far_plane;
    float fog_dist;
    float fog_r;
    float fog_g;
    float fog_b;
};

void postfx_shutdown();

// Binds offscreen scene FBO sized (w, h). Returns true if offscreen FBO is active for this frame.
bool postfx_begin_scene(int w, int h);

// Resolves the offscreen scene FBO to backbuffer 0 with SSAO, Dual Kawase HDR Bloom, FXAA, CAS sharpen, ACES & reactive FX.
void postfx_end_scene_and_compose(int w, int h, const PostFXParams &params);

bool postfx_is_supported();
bool postfx_is_active();
bool postfx_is_hdr();
bool postfx_has_depth();
int  postfx_fbo_width();
int  postfx_fbo_height();

// 0 = Desert Tactical, 1 = Competitive Sharp, 2 = Clean Ops, 3 = Neutral + FXAA
void postfx_apply_preset(int preset_id);

// Notify PostFX of directional damage world position for subtle screen-edge directional flash
void postfx_notify_damage(const vec &attacker_pos, int duration_ms = 380);
