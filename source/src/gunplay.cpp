#include "cube.h"
#include "gunplay.h"
#include "weapon_variants.h"
#include "gltf_viewmodel.h"

// Core tactical gunplay & movement tuning cvars (persisted in saved.cfg)
VARP(modernfeel, 0, 1, 1);                 // Master toggle for modern tactical gunplay & movement
VARP(adstoggle, 0, 0, 1);                  // 0 = Hold (default), 1 = Toggle
VARP(autoadssens, 0, 1, 1);                // Focal-length matched ADS sensitivity scaling
FVARP(adssensscale, 0.1f, 0.72f, 2.0f);    // Manual ADS sensitivity scale when autoadssens=0
FVARP(viewmodelfov, 55.0f, 78.0f, 100.0f); // Competitive viewmodel FOV
FVARP(vm_hip_x, -2.0f, 0.02f, 2.0f);       // Global hipfire viewmodel right offset
FVARP(vm_hip_y, -2.0f, 0.08f, 2.0f);       // Global hipfire viewmodel forward offset
FVARP(vm_hip_z, -2.0f, -0.06f, 2.0f);      // Global hipfire viewmodel up offset (lower = competitive)
FVARP(vm_ads_x, -2.0f, 0.0f, 2.0f);        // Global ADS fine-tune right offset
FVARP(vm_ads_y, -2.0f, 0.0f, 2.0f);        // Global ADS fine-tune forward offset
FVARP(vm_ads_z, -2.0f, 0.0f, 2.0f);        // Global ADS fine-tune up offset
FVARP(vm_sway, 0.0f, 1.0f, 3.0f);          // Look sway & inertia intensity
FVARP(vm_bob, 0.0f, 1.0f, 3.0f);           // Walk/sprint weapon cadence intensity
FVARP(sprintspeed, 1.0f, 1.38f, 1.8f);     // Sprint movement speed multiplier
FVARP(sprintfovboost, 0.0f, 4.5f, 15.0f);  // Extra FOV degrees while sprinting
VARP(sprintstyle, 0, 1, 1);                // 1 = Tactical High-Ready, 0 = Across-Chest
VARP(sprintcancelads, 0, 1, 1);            // Instant sprint cancel when firing/ADSing
FVARP(weaponswitchspeed, 0.35f, 0.65f, 1.5f); // Weapon switch time multiplier (<1 = faster swap)
FVARP(camviewkick, 0.0f, 1.0f, 2.5f);      // Camera viewkick + spring return strength
FVARP(camrollscale, 0.0f, 1.0f, 2.0f);     // Subtle camera roll tilt on strafe/sprint/recoil
VARP(hitmarker, 0, 1, 1);                  // Visual X-hitmarker
VARP(hitmarkersound, 0, 1, 1);             // Crisp headshot/kill feedback differentiation
VARP(crosshairbloom, 0, 1, 1);             // Dynamic crosshair expansion + ADS fade
VARP(crosshairfadeads, 0, 1, 1);           // Fade hipfire crosshair during ADS
VARP(adsdot, 0, 1, 2);                     // Precision ADS dot: 0=off, 1=auto for braced weapons, 2=all ADS

// Tactical Gameplay & HUD cvars
VARP(modernhud, 0, 1, 1);                  // Minimalist tactical HUD + low-health vignette
VARP(codphysics, 0, 1, 1);                 // Snappier ground friction & no Quake double-jump
VARP(tacticalslide, 0, 1, 1);              // Sprint + Crouch triggers tactical slide
FVARP(slidespeed, 1.2f, 1.72f, 2.4f);      // Initial slide speed multiplier
VARP(healthregen, 0, 1, 1);                // Automatic health regeneration (SP/bots)
FVARP(regendelay, 1.0f, 3.8f, 10.0f);      // Seconds after pain before regen starts
FVARP(regenrate, 5.0f, 28.0f, 100.0f);     // HP per second during regeneration
VARP(modernheadshots, 0, 1, 1);            // Headshot damage multiplier across all ballistic weapons
VARP(reloadcancel, 0, 1, 1);               // Reload cancel via fire/ADS/sprint
VARP(autovault, 0, 1, 1);                  // Auto-mantle over low cover/ledges when jumping/pushing forward
VARP(hitflinch, 0, 1, 1);                  // Directional camera & weapon flinch when taking damage
FVARP(cam_bob, 0.0f, 0.65f, 2.0f);         // Subtle physical camera bob & landing weight

// Per-weapon specs across all 9 AC weapons:
// Pistol, Subgun, and Sniper have closed meshes / 2D scope -> full center ADS (true_irons = true).
// Carbine, Shotgun, Assault are one-sided MD3 shells with open rear/left sleeves -> braced shoulder aim.
static GunplayWeaponSpec g_specs[NUMGUNS] =
{
    // 0: GUN_KNIFE — centered tactical guard stance on RMB
    {
        "Knife", false,
        0.93f, 72.0f, 18.0f, 1.0f, 1.0f, 22.0f,
        vec(0.02f, 0.10f, -0.04f),
        vec(-0.16f, 0.12f, 0.06f),
        vec(8.0f, 2.0f, 0.0f),
        0.08f, 3.0f, 0.0f, 0.0f
    },
    // 1: GUN_PISTOL — full centered iron-sight ADS (closed mesh)
    {
        "Pistol", true,
        0.80f, 66.0f, 19.0f, 0.25f, 0.68f, 22.0f,
        vec(0.02f, 0.10f, -0.05f),
        vec(-0.427f, 0.08f, 0.30f),
        vec(0.0f, 0.0f, 0.0f),
        0.24f, 7.0f, 1.35f, 0.35f
    },
    // 2: GUN_CARBINE — braced shoulder-aim (tightened for patched solid MD3)
    {
        "TMP-M&A CB", false,
        0.72f, 68.0f, 15.0f, 0.18f, 0.70f, 16.0f,
        vec(0.02f, 0.10f, -0.05f),
        vec(-0.27f, 0.20f, 0.15f),
        vec(1.8f, 0.3f, 0.0f),
        0.34f, 8.5f, 2.10f, 0.45f
    },
    // 3: GUN_SHOTGUN — braced shoulder-aim (tightened for patched solid MD3)
    {
        "V-19 CS", false,
        0.78f, 68.0f, 14.5f, 0.62f, 0.78f, 15.0f,
        vec(0.02f, 0.10f, -0.05f),
        vec(-0.25f, 0.24f, 0.14f),
        vec(1.8f, 0.3f, 0.0f),
        0.46f, 11.5f, 3.20f, 0.65f
    },
    // 4: GUN_SUBGUN — pulled slightly back in hipfire so unmodeled right grip stays out of frame
    {
        "A-ARD/10 SMG", true,
        0.76f, 62.0f, 17.5f, 0.24f, 0.64f, 20.0f,
        vec(0.06f, -0.14f, -0.09f),
        vec(-0.399f, 0.04f, 0.24f),
        vec(0.0f, 0.0f, 0.0f),
        0.20f, 4.8f, 1.05f, 0.42f
    },
    // 5: GUN_SNIPER — crisp quickscope center pull into 2D scope
    {
        "AD-81 SR", true,
        0.55f, 68.0f, 13.5f, 0.02f, 0.65f, 15.0f,
        vec(0.02f, 0.10f, -0.05f),
        vec(-0.445f, 0.20f, 0.18f),
        vec(0.0f, 0.0f, 0.0f),
        0.48f, 12.0f, 3.60f, 0.55f
    },
    // 6: GUN_ASSAULT — braced shoulder-aim (tightened for patched solid MD3)
    {
        "MTP-57 AR", false,
        0.72f, 68.0f, 16.0f, 0.18f, 0.66f, 17.5f,
        vec(0.02f, 0.10f, -0.05f),
        vec(-0.28f, 0.22f, 0.15f),
        vec(1.8f, 0.3f, 0.0f),
        0.26f, 5.8f, 1.30f, 0.40f
    },
    // 7: GUN_GRENADE — focused throw stance
    {
        "Grenades", false,
        0.88f, 68.0f, 16.0f, 1.0f, 1.0f, 20.0f,
        vec(0.02f, 0.10f, -0.04f),
        vec(-0.16f, 0.10f, 0.10f),
        vec(0.0f, 2.0f, 0.0f),
        0.06f, 2.0f, 0.0f, 0.0f
    },
    // 8: GUN_AKIMBO — dual-pistol tighten
    {
        "Akimbo", false,
        0.86f, 66.0f, 16.5f, 0.42f, 0.74f, 19.0f,
        vec(0.02f, 0.10f, -0.05f),
        vec(-0.14f, 0.08f, 0.12f),
        vec(2.0f, 0.0f, 0.0f),
        0.22f, 6.2f, 1.00f, 0.48f
    }
};

// Real controllable aim-recoil table per weapon (degrees vertical climb, degrees horizontal drift)
struct AimRecoilSpec { float pitch_deg; float yaw_deg; };
static const AimRecoilSpec g_aim_recoil[NUMGUNS] =
{
    { 0.00f, 0.00f }, // 0: GUN_KNIFE
    { 1.15f, 0.28f }, // 1: GUN_PISTOL
    { 2.10f, 0.35f }, // 2: GUN_CARBINE
    { 3.50f, 0.55f }, // 3: GUN_SHOTGUN
    { 0.78f, 0.42f }, // 4: GUN_SUBGUN
    { 4.20f, 0.45f }, // 5: GUN_SNIPER
    { 1.05f, 0.34f }, // 6: GUN_ASSAULT
    { 0.00f, 0.00f }, // 7: GUN_GRENADE
    { 0.95f, 0.55f }, // 8: GUN_AKIMBO
};

struct GunplayState
{
    bool ads_held = false;
    bool ads_toggled = false;
    bool sprint_held = false;
    bool sprinting = false;
    bool sliding = false;

    float ads_alpha = 0.0f;
    float sprint_alpha = 0.0f;
    float slide_alpha = 0.0f;
    float slide_timer = 0.0f;
    float slide_cooldown = 0.0f;
    float slide_air_grace = 0.0f;
    float slide_slope_boost = 0.0f;
    vec   slide_dir = vec(0, 0, 0);

    float crouch_alpha = 0.0f;
    float crouch_prev = 0.0f;
    float crouch_vel = 0.0f;
    float inspect_dip = 0.0f;
    float equip_timer = 0.0f;
    float equip_dur = 0.36f;
    float sprint_out_pop = 0.0f;
    float slide_exit_pop = 0.0f;
    float vault_timer = 0.0f;
    float vault_cooldown = 0.0f;
    float step_smooth_z = 0.0f;
    float melee_timer = 0.0f;
    float melee_dur = 0.28f;
    bool  melee_is_quick = false;
    float grenade_throw_timer = 0.0f;
    float reload_alpha = 0.0f;
    float reload_progress = 0.0f;
    bool  inspecting = false;
    float inspect_timer = 0.0f;
    float inspect_dur = 2.65f;
    int   pre_reload_mag = 0;
    int   pre_reload_ammo = 0;
    bool  reload_sprint_latched = false;
    bool  reload_ads_latched = false;
    float reload_cancel_cooldown = 0.0f;

    bool  regenerating = false;
    float regen_accum = 0.0f;

    // Frame-rate independent sway, breathing & suspension springs
    float idle_time = 0.0f;
    float look_yaw_vel = 0.0f;
    float look_pitch_vel = 0.0f;
    float sway_x = 0.0f;
    float sway_y = 0.0f;
    float sway_roll = 0.0f;
    float strafe_roll = 0.0f;
    float land_dip = 0.0f;
    float land_dip_vel = 0.0f;
    float jump_dip = 0.0f;
    float jump_dip_vel = 0.0f;
    float air_alpha = 0.0f;
    float vel_z_smooth = 0.0f;
    float bob_phase = 0.0f;
    float bob_amp = 0.0f;

    // 2nd-order damped mechanical recoil springs (viewmodel + camera)
    float vm_kick_back = 0.0f;
    float vm_kick_back_vel = 0.0f;
    float vm_kick_pitch = 0.0f;
    float vm_kick_pitch_vel = 0.0f;
    float vm_kick_roll = 0.0f;
    float vm_kick_yaw = 0.0f;
    int   recoil_side = 1;

    float cam_kick_pitch = 0.0f;
    float cam_kick_yaw = 0.0f;
    float cam_kick_roll = 0.0f;
    float flinch_pitch = 0.0f;
    float flinch_yaw = 0.0f;
    float flinch_roll = 0.0f;
    float shellshock_timer = 0.0f;
    float shellshock_strength = 0.0f;
    float cam_applied_pitch = 0.0f;
    float cam_applied_yaw = 0.0f;

    // Real controllable aim recoil state (persists into crosshair/player pitch & yaw)
    float aim_recoil_vel_pitch = 0.0f;
    float aim_recoil_vel_yaw = 0.0f;
    float aim_recover_pitch = 0.0f;
    float time_since_shot = 10.0f;

    // Sniper Hold-Breath stamina
    float breath_stamina = 1.0f;
    bool  holding_breath = false;
    float breath_exhaust_timer = 0.0f;

    // Crosshair bloom & hitmarker
    float ch_bloom = 0.0f;
    float hit_timer = 0.0f;
    float hit_duration = 0.17f;
    bool  hit_headshot = false;
    bool  hit_kill = false;

    // Bolt-action ("ferrolho") post-shot chambering cycle
    bool  bolt_active = false;
    int   bolt_weapon = -1;
    float bolt_timer = 0.0f;
    float bolt_dur = 0.0f;
    int   bolt_sound_stage = 0;

    int cur_weapon = GUN_ASSAULT;
};

static GunplayState gs;

static inline float exp_lerp(float cur, float target, float rate, float dt)
{
    if(dt <= 0.0f) return cur;
    float t = 1.0f - expf(-rate * dt);
    return cur + (target - cur) * t;
}

static inline float smoothstep01(float x)
{
    x = clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

static inline float smooth_range(float edge0, float edge1, float x)
{
    return smoothstep01((x - edge0) / max(edge1 - edge0, 1e-4f));
}

static inline float bell_pulse(float t, float center, float width)
{
    float d = (t - center) / max(width, 1e-4f);
    return expf(-d * d);
}

static void compute_bolt_kinematics(float u, float &out_lift, float &out_pull,
                                    float &out_beat_lift, float &out_beat_pull,
                                    float &out_beat_push, float &out_beat_lock)
{
    u = clamp(u, 0.0f, 1.0f);
    // Reserve u in [0.00..0.14] for hand reaching knob and [0.86..1.00] for returning to grip.
    float lift_up   = smooth_range(0.14f, 0.28f, u);
    float lock_down = smooth_range(0.72f, 0.86f, u);
    out_lift = clamp(lift_up * (1.0f - lock_down), 0.0f, 1.0f);

    float pull_back = smooth_range(0.28f, 0.46f, u);
    float push_fwd  = smooth_range(0.54f, 0.72f, u);
    out_pull = clamp(pull_back * (1.0f - push_fwd), 0.0f, 1.0f);

    out_beat_lift = bell_pulse(u, 0.21f, 0.07f);
    out_beat_pull = bell_pulse(u, 0.37f, 0.08f);
    out_beat_push = bell_pulse(u, 0.63f, 0.08f);
    out_beat_lock = bell_pulse(u, 0.79f, 0.07f);
}

static void clear_bolt_cycle()
{
    gs.bolt_active = false;
    gs.bolt_weapon = -1;
    gs.bolt_timer = 0.0f;
    gs.bolt_dur = 0.0f;
    gs.bolt_sound_stage = 0;
}

static inline int clamp_weap(int weapon_type)
{
    return (weapon_type >= 0 && weapon_type < NUMGUNS) ? weapon_type : GUN_ASSAULT;
}

bool gunplay_is_enabled() { return modernfeel != 0; }
bool gunplay_is_modern_hud() { return modernfeel && modernhud; }
bool gunplay_is_cod_physics() { return modernfeel && codphysics; }
bool gunplay_autovault_enabled() { return modernfeel && autovault != 0; }
bool gunplay_headshots_enabled() { return modernfeel && modernheadshots; }

void gunplay_reset()
{
    gs = GunplayState();
}

bool gunplay_try_slide(bool onfloor, int move_dir, int strafe_dir, float yaw_deg)
{
    if(!modernfeel || !tacticalslide || !onfloor || move_dir <= 0 || gs.sliding || gs.slide_cooldown > 0.0f) return false;
    if(!gs.sprinting && !gs.sprint_held && gs.sprint_alpha < 0.35f) return false;
    gunplay_cancel_inspect();
    gs.sliding = true;
    gs.sprinting = false;
    gs.slide_timer = 0.46f;
    gs.slide_cooldown = 0.85f;
    gs.slide_air_grace = 0.0f;
    gs.slide_slope_boost = 0.0f;
    vec dir(float(move_dir) * cosf(RAD * (yaw_deg - 90.0f)) + float(strafe_dir) * cosf(RAD * (yaw_deg - 180.0f)),
            float(move_dir) * sinf(RAD * (yaw_deg - 90.0f)) + float(strafe_dir) * sinf(RAD * (yaw_deg - 180.0f)),
            0.0f);
    if(dir.magnitude() > 0.01f) dir.normalize();
    else dir = vec(cosf(RAD * (yaw_deg - 90.0f)), sinf(RAD * (yaw_deg - 90.0f)), 0.0f);
    gs.slide_dir = dir;
    audiomgr_play_modern_slide();
    return true;
}

void gunplay_cancel_slide()
{
    if(gs.sliding) gs.slide_exit_pop = 1.0f;
    gs.sliding = false;
    gs.slide_timer = 0.0f;
    gs.slide_air_grace = 0.0f;
    gs.slide_slope_boost = 0.0f;
}

bool gunplay_is_sliding()
{
    return modernfeel && gs.sliding;
}

float gunplay_slide_alpha() { return modernfeel ? gs.slide_alpha : 0.0f; }

vec gunplay_slide_velocity(float base_maxspeed)
{
    if(!modernfeel || !gs.sliding) return vec(0, 0, 0);
    float frac = clamp(gs.slide_timer / 0.46f, 0.0f, 1.0f);
    float factor = slidespeed * (0.42f + 0.58f * frac) * (1.0f + gs.slide_slope_boost);
    return vec(gs.slide_dir).mul(base_maxspeed * factor);
}

void gunplay_on_slide_slope(float dz_step)
{
    if(!modernfeel || !gs.sliding) return;
    if(dz_step < -0.008f)
    {
        float slope = clamp(-dz_step * 5.0f, 0.0f, 0.35f);
        gs.slide_slope_boost = max(gs.slide_slope_boost, slope);
        gs.slide_timer = min(gs.slide_timer + 0.003f, 0.58f);
    }
    else if(dz_step > 0.015f)
    {
        // Uphill bleeds slide momentum slightly faster
        gs.slide_timer = max(0.0f, gs.slide_timer - 0.004f);
    }
}

void gunplay_on_vault()
{
    if(!modernfeel || gs.vault_cooldown > 0.0f) return;
    gs.vault_timer = 0.28f;
    gs.vault_cooldown = 0.55f;
    gs.land_dip_vel = clamp(gs.land_dip_vel - 1.45f, -3.5f, 2.5f);
}

void gunplay_on_step_z(float dz)
{
    if(!modernfeel) return;
    gs.step_smooth_z = clamp(gs.step_smooth_z - dz, -0.95f, 0.95f);
}

void gunplay_on_damage(int damage, const vec &attacker_pos, const vec &victim_pos, float victim_yaw)
{
    if(!modernfeel || !hitflinch || damage <= 0) return;
    vec to_atk = vec(attacker_pos).sub(victim_pos);
    to_atk.z = 0.0f;
    float right_sign = 1.0f;
    if(to_atk.magnitude() > 0.01f)
    {
        to_atk.normalize();
        // Player forward = (cos(yaw-90), sin(yaw-90)), right = (cos(yaw), sin(yaw))
        float rx = cosf(RAD * victim_yaw);
        float ry = sinf(RAD * victim_yaw);
        float proj = to_atk.x * rx + to_atk.y * ry;
        right_sign = (proj >= 0.0f) ? 1.0f : -1.0f;
    }
    const float str = clamp(float(damage) / 34.0f, 0.35f, 1.45f) * (1.0f - 0.35f * gs.ads_alpha);
    gs.flinch_pitch = clamp(gs.flinch_pitch + 0.95f * str, -3.2f, 3.2f);
    gs.flinch_roll  = clamp(gs.flinch_roll  + right_sign * 2.15f * str, -4.5f, 4.5f);
    gs.flinch_yaw   = clamp(gs.flinch_yaw   - right_sign * 0.65f * str, -2.2f, 2.2f);

    gs.vm_kick_pitch_vel = min(gs.vm_kick_pitch_vel + 14.0f * str, 95.0f);
    gs.vm_kick_roll = clamp(gs.vm_kick_roll - right_sign * 2.2f * str, -6.5f, 6.5f);
}

void gunplay_on_explosion(const vec &exp_pos, const vec &player_pos, float player_yaw)
{
    if(!modernfeel) return;
    float dist = exp_pos.dist(player_pos);
    float max_r = 26.0f;
    if(dist >= max_r) return;
    float prox = clamp(1.0f - dist / max_r, 0.0f, 1.0f);
    float str = prox * prox;
    gs.shellshock_timer = max(gs.shellshock_timer, 0.35f + 0.45f * prox);
    gs.shellshock_strength = max(gs.shellshock_strength, str);
    gunplay_on_damage(int(15.0f + 45.0f * prox), exp_pos, player_pos, player_yaw);
}

void gunplay_update_health_regen(double dt_seconds, int &health, int lastpain_ms, int cur_ms, bool alive, bool allow_regen)
{
    if(!modernfeel || !healthregen || !alive || !allow_regen || health <= 0 || health >= 100)
    {
        gs.regenerating = false;
        gs.regen_accum = 0.0f;
        return;
    }
    if(cur_ms - lastpain_ms < int(regendelay * 1000.0f))
    {
        gs.regenerating = false;
        gs.regen_accum = 0.0f;
        return;
    }
    gs.regenerating = true;
    gs.regen_accum += float(dt_seconds) * regenrate;
    int add = int(gs.regen_accum);
    if(add > 0)
    {
        gs.regen_accum -= float(add);
        health = min(100, health + add);
        if(health >= 100) gs.regenerating = false;
    }
}

float gunplay_low_health_alpha(int health, int cur_ms)
{
    if(!modernfeel || health <= 0 || health >= 75) return 0.0f;
    float base = clamp((75.0f - float(health)) / 60.0f, 0.0f, 1.0f);
    if(health < 40)
    {
        float pulse = 0.78f + 0.22f * sinf(float(cur_ms) * 0.0085f);
        base *= pulse;
    }
    return clamp(base * 0.75f, 0.0f, 0.78f);
}

bool gunplay_is_regenerating() { return modernfeel && gs.regenerating; }

void gunplay_on_reload_start(int prev_mag, int prev_ammo)
{
    gs.pre_reload_mag = prev_mag;
    gs.pre_reload_ammo = prev_ammo;
    gs.reload_sprint_latched = gs.sprint_held;
    gs.reload_ads_latched = gs.ads_held;
    gs.ads_toggled = false;
    gs.reload_cancel_cooldown = 0.15f;
}

bool gunplay_should_cancel_reload(bool want_fire, bool want_ads, bool want_sprint, bool moving_forward, float progress, bool &out_restore_ammo)
{
    out_restore_ammo = false;
    if(!modernfeel || !reloadcancel || gs.reload_cancel_cooldown > 0.0f) return false;
    // Require fresh forward sprint input (not latched from reload start) to cancel via sprint
    if(want_sprint && moving_forward && !gs.reload_sprint_latched && progress < 0.85f)
    {
        out_restore_ammo = (progress < 0.58f);
        return true;
    }
    const bool fresh_ads = want_ads && !gs.reload_ads_latched;
    if((want_fire || fresh_ads) && (progress >= 0.58f || gs.pre_reload_mag > 0))
    {
        out_restore_ammo = (progress < 0.58f);
        return true;
    }
    return false;
}

void gunplay_get_pre_reload_ammo(int &out_mag, int &out_ammo)
{
    out_mag = gs.pre_reload_mag;
    out_ammo = gs.pre_reload_ammo;
}

float gunplay_reload_progress() { return gs.reload_progress; }

void gunplay_set_ads_hold(bool down)
{
    if(adstoggle)
    {
        if(down && !gs.ads_held) gs.ads_toggled = !gs.ads_toggled;
        gs.ads_held = down;
    }
    else
    {
        gs.ads_held = down;
        gs.ads_toggled = down;
    }
}

void gunplay_set_sprint_hold(bool down)
{
    gs.sprint_held = down;
}

void gunplay_on_mouse_delta(int dx, int dy)
{
    if(!modernfeel) return;
    // Scale to bounded impulse regardless of polling spikes
    gs.look_yaw_vel = clamp(gs.look_yaw_vel + float(dx) * 0.045f, -1.8f, 1.8f);
    gs.look_pitch_vel = clamp(gs.look_pitch_vel + float(dy) * 0.045f, -1.5f, 1.5f);
}

void gunplay_on_jump()
{
    if(!modernfeel) return;
    gs.jump_dip_vel = clamp(gs.jump_dip_vel - 1.35f, -3.5f, 3.5f);
    gs.land_dip_vel = clamp(gs.land_dip_vel + 0.45f, -3.0f, 3.0f);
}

void gunplay_on_land(float impact_z)
{
    if(!modernfeel) return;
    float mag = clamp(fabsf(impact_z) * 0.65f, 0.22f, 1.85f);
    gs.land_dip_vel = clamp(gs.land_dip_vel - mag * 2.8f, -5.2f, 3.0f);
}

void gunplay_on_weapon_change(int new_type)
{
    gs.cur_weapon = clamp_weap(new_type);
    gs.ads_toggled = false;
    gs.inspect_dip = 1.0f;
    gs.equip_dur = max(0.12f, 0.40f * weaponswitchspeed);
    gs.equip_timer = gs.equip_dur;
    gs.vm_kick_back = gs.vm_kick_back_vel = 0.0f;
    gs.vm_kick_pitch = gs.vm_kick_pitch_vel = 0.0f;
    gs.vm_kick_roll = 0.0f;
    gs.vm_kick_yaw = 0.0f;
    gs.melee_timer = 0.0f;
    gs.melee_is_quick = false;
    gs.grenade_throw_timer = 0.0f;
    clear_bolt_cycle();
    gunplay_cancel_inspect();
}

void gunplay_on_quickmelee()
{
    if(!modernfeel) return;
    gunplay_cancel_inspect();
    clear_bolt_cycle();
    gs.sprinting = false;
    gs.sprint_alpha = 0.0f;
    gs.melee_dur = 0.30f;
    gs.melee_timer = gs.melee_dur;
    gs.melee_is_quick = true;
    gs.vm_kick_back_vel = min(gs.vm_kick_back_vel + 2.2f, 6.0f);
    gs.vm_kick_pitch_vel -= 44.0f;
    gs.vm_kick_roll = clamp(gs.vm_kick_roll - 6.5f, -12.0f, 12.0f);
}

void gunplay_on_grenade_throw()
{
    if(!modernfeel) return;
    gunplay_cancel_inspect();
    gs.melee_timer = 0.0f;
    gs.melee_is_quick = false;
    gs.grenade_throw_timer = 0.32f;
    gs.vm_kick_back_vel -= 1.2f;
    gs.vm_kick_pitch_vel -= 24.0f;
    if(camviewkick > 0.001f)
    {
        gs.cam_kick_pitch = clamp(gs.cam_kick_pitch - 1.15f * camviewkick, -6.0f, 11.0f);
        gs.cam_kick_roll  = clamp(gs.cam_kick_roll  + 1.35f * camviewkick * camrollscale, -4.0f, 4.0f);
    }
}

bool gunplay_is_melee_active()
{
    return modernfeel && gs.melee_timer > 0.001f;
}

bool gunplay_is_quickmelee()
{
    return modernfeel && gs.melee_timer > 0.001f && gs.melee_is_quick;
}

float gunplay_melee_progress()
{
    if(!modernfeel || gs.melee_timer <= 0.001f || gs.melee_dur <= 1e-4f) return 0.0f;
    return clamp(1.0f - gs.melee_timer / gs.melee_dur, 0.0f, 1.0f);
}

void gunplay_trigger_inspect()
{
    if(!modernfeel || gs.reload_alpha > 0.05f || gs.sliding || gs.sprinting || gs.ads_alpha >= 0.1f) return;
    gs.inspecting = true;
    gs.inspect_timer = 0.0f;
}

void gunplay_cancel_inspect()
{
    gs.inspecting = false;
    gs.inspect_timer = 0.0f;
}

bool gunplay_is_inspecting()
{
    return modernfeel && gs.inspecting;
}

float gunplay_inspect_progress()
{
    if(!modernfeel || !gs.inspecting || gs.inspect_dur <= 1e-4f) return 0.0f;
    return clamp(gs.inspect_timer / gs.inspect_dur, 0.0f, 1.0f);
}

void gunplay_on_shot(int weapon_type, int shots, bool crouching)
{
    if(!modernfeel) return;
    gunplay_cancel_inspect();
    int wt = clamp_weap(weapon_type);
    const GunplayWeaponSpec &sp = g_specs[wt];
    float crouch_scale = crouching ? 0.80f : 1.0f;
    float ads_scale = 1.0f - gs.ads_alpha * (1.0f - sp.ads_recoil_mult);

    if(wt == GUN_KNIFE)
    {
        gs.melee_dur = 0.26f;
        gs.melee_timer = gs.melee_dur;
        gs.melee_is_quick = false;
        gs.vm_kick_back_vel += 1.6f;
        gs.vm_kick_pitch_vel -= 38.0f;
        return;
    }
    if(wt == GUN_GRENADE)
    {
        return;
    }

    gs.recoil_side = -gs.recoil_side;
    float jdir = float(gs.recoil_side);
    gs.time_since_shot = 0.0f;

    if(weapon_variant_is_bolt_action(player1, wt))
    {
        gs.bolt_active = true;
        gs.bolt_weapon = wt;
        gs.bolt_timer = 0.0f;
        gs.bolt_dur = clamp(float(weapon_variant_delay(player1, wt)) * 0.001f, 0.70f, 2.00f);
        gs.bolt_sound_stage = 0;
    }
    else
    {
        clear_bolt_cycle();
    }

    // 2nd-order mechanical recoil impulse (punch + damped velocity return)
    float vm_km = weapon_variant_vm_kick_mult(player1, wt);
    float cam_km = weapon_variant_cam_kick_mult(player1, wt);
    float k_back = sp.vm_kick_back * vm_km * (1.0f - 0.22f * gs.ads_alpha);
    float k_pitch = sp.vm_kick_pitch * vm_km * (1.0f - 0.18f * gs.ads_alpha);
    gs.vm_kick_back  = min(gs.vm_kick_back  + k_back * 0.62f, 0.85f);
    gs.vm_kick_back_vel = min(gs.vm_kick_back_vel + k_back * 13.5f, 6.5f);
    gs.vm_kick_pitch = min(gs.vm_kick_pitch + k_pitch * 0.58f, 18.0f);
    gs.vm_kick_pitch_vel = min(gs.vm_kick_pitch_vel + k_pitch * 14.0f, 135.0f);

    gs.vm_kick_roll  = clamp(gs.vm_kick_roll + jdir * (1.55f + 0.50f * (shots % 3)) * (1.0f - 0.45f * gs.ads_alpha), -9.5f, 9.5f);
    gs.vm_kick_yaw   = clamp(gs.vm_kick_yaw  + jdir * 0.85f * (1.0f - 0.50f * gs.ads_alpha), -5.0f, 5.0f);

    // Camera viewkick + controllable real aim climb (sustained spray rises until player compensates)
    if(camviewkick > 0.001f)
    {
        float kick_p = sp.cam_kick_pitch * cam_km * camviewkick * crouch_scale * ads_scale;
        float kick_y = jdir * sp.cam_kick_yaw * cam_km * camviewkick * crouch_scale * ads_scale * (0.65f + 0.35f * ((shots * 7) % 3) * 0.5f);
        gs.cam_kick_pitch = min(gs.cam_kick_pitch + kick_p, 11.0f);
        gs.cam_kick_yaw   = clamp(gs.cam_kick_yaw + kick_y, -5.5f, 5.5f);
        gs.cam_kick_roll  = clamp(gs.cam_kick_roll + jdir * kick_p * 0.52f * camrollscale, -4.0f, 4.0f);

        float spray_scale = 1.0f + float(min(max(shots - 1, 0), 8)) * 0.065f;
        float climb_p = g_aim_recoil[wt].pitch_deg * cam_km * camviewkick * crouch_scale * ads_scale * spray_scale;
        float climb_y = jdir * g_aim_recoil[wt].yaw_deg * cam_km * camviewkick * crouch_scale * ads_scale * (0.55f + 0.45f * float((shots * 5 + 1) % 3) * 0.5f);
        gs.aim_recoil_vel_pitch = clamp(gs.aim_recoil_vel_pitch + climb_p * 22.0f, -20.0f, 110.0f);
        gs.aim_recoil_vel_yaw   = clamp(gs.aim_recoil_vel_yaw   + climb_y * 20.0f, -45.0f, 45.0f);
        gs.aim_recover_pitch    = min(gs.aim_recover_pitch + climb_p * 0.35f, 2.2f);
    }

    gs.ch_bloom = min(gs.ch_bloom + 0.42f + 0.12f * min(shots, 5), 1.85f);
}

void gunplay_apply_aim_recoil(double dt_seconds, float &io_pitch, float &io_yaw)
{
    if(!modernfeel || camviewkick <= 0.001f)
    {
        gs.aim_recoil_vel_pitch = gs.aim_recoil_vel_yaw = gs.aim_recover_pitch = 0.0f;
        return;
    }
    float dt = clamp(float(dt_seconds), 0.0f, 0.05f);
    if(dt <= 0.0f) return;

    io_pitch += gs.aim_recoil_vel_pitch * dt;
    io_yaw   += gs.aim_recoil_vel_yaw * dt;
    gs.aim_recoil_vel_pitch = exp_lerp(gs.aim_recoil_vel_pitch, 0.0f, 22.0f, dt);
    gs.aim_recoil_vel_yaw   = exp_lerp(gs.aim_recoil_vel_yaw,   0.0f, 20.0f, dt);
    if(fabsf(gs.aim_recoil_vel_pitch) < 0.01f) gs.aim_recoil_vel_pitch = 0.0f;
    if(fabsf(gs.aim_recoil_vel_yaw)   < 0.01f) gs.aim_recoil_vel_yaw   = 0.0f;

    // Gentle tap-fire settle after brief pause; cancelled if player already pulled down
    if(gs.time_since_shot > 0.14f && gs.aim_recover_pitch > 0.001f)
    {
        float rec = gs.aim_recover_pitch * (1.0f - expf(-6.5f * dt));
        io_pitch -= rec;
        gs.aim_recover_pitch -= rec;
        if(gs.aim_recover_pitch < 0.002f) gs.aim_recover_pitch = 0.0f;
    }
}

void gunplay_on_player_mouse_pitch(float delta_pitch_deg)
{
    if(!modernfeel || delta_pitch_deg >= 0.0f) return;
    // Pulling down cancels pending tap recovery and directly counters upward climb
    gs.aim_recover_pitch = max(0.0f, gs.aim_recover_pitch + delta_pitch_deg);
    if(gs.aim_recoil_vel_pitch > 0.0f)
        gs.aim_recoil_vel_pitch = max(0.0f, gs.aim_recoil_vel_pitch + delta_pitch_deg * 8.0f);
}

void gunplay_on_hit(bool headshot, bool kill, int /*damage*/)
{
    if(!modernfeel) return;
    // Preserve strongest indicator within the same frame (e.g., shotgun pellets)
    if(gs.hit_timer >= gs.hit_duration - 0.02f)
    {
        gs.hit_headshot = gs.hit_headshot || headshot;
        gs.hit_kill = gs.hit_kill || kill;
    }
    else
    {
        gs.hit_headshot = headshot;
        gs.hit_kill = kill;
    }
    gs.hit_timer = gs.hit_duration;
}

bool gunplay_want_ads()
{
    return modernfeel && (adstoggle ? gs.ads_toggled : gs.ads_held);
}

bool gunplay_want_sprint()
{
    return modernfeel && gs.sprint_held;
}

bool gunplay_is_sprinting()
{
    return modernfeel && gs.sprinting;
}

float gunplay_sprint_alpha() { return modernfeel ? gs.sprint_alpha : 0.0f; }
float gunplay_ads_alpha() { return modernfeel ? gs.ads_alpha : 0.0f; }

bool gunplay_sniper_scoped()
{
    return modernfeel && gs.cur_weapon == GUN_SNIPER && gs.ads_alpha >= 0.85f;
}

bool gunplay_holding_breath()
{
    return modernfeel && gs.holding_breath;
}

float gunplay_breath_stamina()
{
    return gs.breath_stamina;
}

void gunplay_update(double dt_seconds, int weapon_type, bool alive, bool editing,
                    bool onfloor, bool crouching, int move_dir, int strafe_dir,
                    const vec &vel, float maxspeed, bool reloading, float reload_progress,
                    bool weaponchanging, bool firing)
{
    float dt = clamp(float(dt_seconds), 0.0f, 0.05f);
    gs.cur_weapon = clamp_weap(weapon_type);
    const GunplayWeaponSpec &sp = g_specs[gs.cur_weapon];

    if(!modernfeel || !alive || editing)
    {
        gs.sprinting = false;
        gs.sliding = false;
        gs.slide_timer = 0.0f;
        gs.slide_alpha = 0.0f;
        gs.regenerating = false;
        gs.ads_held = false;
        gs.ads_toggled = false;
        gs.reload_ads_latched = false;
        gs.ads_alpha = 0.0f;
        gs.sprint_alpha = 0.0f;
        gs.cam_kick_pitch = gs.cam_kick_yaw = gs.cam_kick_roll = 0.0f;
        gs.cam_applied_pitch = gs.cam_applied_yaw = 0.0f;
        gs.aim_recoil_vel_pitch = gs.aim_recoil_vel_yaw = gs.aim_recover_pitch = 0.0f;
        gs.holding_breath = false;
        gs.breath_stamina = 1.0f;
        gs.breath_exhaust_timer = 0.0f;
        gs.hit_timer = max(0.0f, gs.hit_timer - dt);
        clear_bolt_cycle();
        gunplay_cancel_inspect();
        return;
    }

    gs.time_since_shot = min(gs.time_since_shot + dt, 10.0f);
    if(!gs.sprint_held) gs.reload_sprint_latched = false;
    if(!gs.ads_held) gs.reload_ads_latched = false;
    gs.reload_cancel_cooldown = max(0.0f, gs.reload_cancel_cooldown - dt);

    if(gs.cur_weapon == GUN_SNIPER && gs.ads_alpha >= 0.85f)
    {
        if(gs.sprint_held && gs.breath_stamina > 0.02f && gs.breath_exhaust_timer <= 0.0f)
        {
            gs.holding_breath = true;
            gs.breath_stamina = max(0.0f, gs.breath_stamina - dt / 3.5f);
            if(gs.breath_stamina <= 0.02f) gs.breath_exhaust_timer = 1.4f;
        }
        else
        {
            gs.holding_breath = false;
            gs.breath_stamina = min(1.0f, gs.breath_stamina + dt / 4.2f);
            gs.breath_exhaust_timer = max(0.0f, gs.breath_exhaust_timer - dt);
        }
    }
    else
    {
        gs.holding_breath = false;
        gs.breath_stamina = min(1.0f, gs.breath_stamina + dt / 2.5f);
        gs.breath_exhaust_timer = max(0.0f, gs.breath_exhaust_timer - dt);
    }

    gs.slide_cooldown = max(0.0f, gs.slide_cooldown - dt);
    gs.vault_cooldown = max(0.0f, gs.vault_cooldown - dt);
    gs.vault_timer = max(0.0f, gs.vault_timer - dt);
    gs.step_smooth_z = exp_lerp(gs.step_smooth_z, 0.0f, 24.0f, dt);
    if(fabsf(gs.step_smooth_z) < 0.001f) gs.step_smooth_z = 0.0f;
    if(gs.sliding)
    {
        gs.slide_timer -= dt;
        if(!onfloor) gs.slide_air_grace += dt;
        else gs.slide_air_grace = 0.0f;
        if(gs.slide_timer <= 0.0f || gs.slide_air_grace > 0.11f)
        {
            gs.sliding = false;
            gs.slide_timer = 0.0f;
            gs.slide_air_grace = 0.0f;
        }
    }
    gs.slide_slope_boost = exp_lerp(gs.slide_slope_boost, 0.0f, gs.sliding ? 4.5f : 14.0f, dt);
    gs.slide_alpha = exp_lerp(gs.slide_alpha, gs.sliding ? 1.0f : 0.0f, gs.sliding ? 18.0f : 12.0f, dt);

    if(gs.bolt_active)
    {
        if(reloading || weaponchanging || gs.cur_weapon != gs.bolt_weapon || !weapon_variant_is_bolt_action(player1, gs.cur_weapon))
        {
            clear_bolt_cycle();
        }
        else
        {
            gs.bolt_timer += dt;
            float p = gs.bolt_timer / max(gs.bolt_dur, 0.01f);
            if(p >= 1.0f)
            {
                clear_bolt_cycle();
            }
            else if(p >= 0.06f && p < 0.94f)
            {
                float u = (p - 0.06f) / 0.88f;
                if(gs.bolt_weapon == GUN_CARBINE && u >= 0.18f && gs.bolt_sound_stage < 1)
                {
                    gs.bolt_sound_stage = 1;
                    audiomgr_play_modern_reload_click();
                }
                else if(u >= 0.78f && gs.bolt_sound_stage < 2)
                {
                    gs.bolt_sound_stage = 2;
                    audiomgr_play_modern_reload_click();
                }
            }
        }
    }

    bool bolt_unscope = false;
    if(gs.bolt_active && gs.bolt_weapon == GUN_SNIPER && weapon_variant_is_bolt_action(player1, GUN_SNIPER))
    {
        float p = gs.bolt_timer / max(gs.bolt_dur, 0.01f);
        bolt_unscope = (p >= 0.08f && p < 0.74f);
    }

    bool want_ads = gunplay_want_ads() && !reloading && !weaponchanging && !bolt_unscope;

    // Sprint requires forward input, not crouching/sliding, not aiming/reloading (or cancelled on fire/ADS)
    bool allow_sprint = gs.sprint_held && move_dir > 0 && !crouching && !gs.sliding && !reloading && !weaponchanging;
    if(sprintcancelads && (want_ads || firing)) allow_sprint = false;
    else if(!sprintcancelads && want_ads) allow_sprint = false;

    gs.sprinting = allow_sprint;

    if(reloading || weaponchanging || firing || gs.ads_held || gs.ads_toggled || gs.sprinting || gs.sliding)
    {
        gunplay_cancel_inspect();
    }
    else if(gs.inspecting)
    {
        gs.inspect_timer += dt;
        if(gs.inspect_timer >= gs.inspect_dur)
        {
            gs.inspecting = false;
            gs.inspect_timer = 0.0f;
        }
    }

    float ads_rate = (want_ads ? sp.ads_speed : sp.ads_speed * 1.15f) * weapon_variant_ads_speed_mult(player1, gs.cur_weapon);
    float sprint_rate = gs.sprinting ? 10.5f : (want_ads || firing ? sp.sprint_out_speed : 11.5f);

    gs.ads_alpha = exp_lerp(gs.ads_alpha, want_ads ? 1.0f : 0.0f, ads_rate, dt);
    if(gs.ads_alpha < 0.001f) gs.ads_alpha = 0.0f;
    if(gs.ads_alpha > 0.999f) gs.ads_alpha = 1.0f;

    gs.sprint_alpha = exp_lerp(gs.sprint_alpha, gs.sprinting ? 1.0f : 0.0f, sprint_rate, dt);
    if(gs.sprint_alpha < 0.001f) gs.sprint_alpha = 0.0f;

    gs.crouch_prev = gs.crouch_alpha;
    gs.crouch_alpha = exp_lerp(gs.crouch_alpha, crouching ? 1.0f : 0.0f, 13.5f, dt);
    float inst_crouch_vel = (dt > 1e-4f) ? clamp((gs.crouch_alpha - gs.crouch_prev) / dt, -8.0f, 8.0f) : 0.0f;
    gs.crouch_vel = exp_lerp(gs.crouch_vel, inst_crouch_vel, 18.0f, dt);

    gs.reload_alpha = exp_lerp(gs.reload_alpha, reloading ? 1.0f : 0.0f, reloading ? 16.0f : 14.0f, dt);
    gs.reload_progress = reloading ? clamp(reload_progress, 0.0f, 1.0f) : 0.0f;
    gs.inspect_dip  = exp_lerp(gs.inspect_dip, weaponchanging ? 1.0f : 0.0f, weaponchanging ? 16.0f : 12.0f, dt);
    gs.equip_timer  = max(0.0f, gs.equip_timer - dt);
    gs.melee_timer  = max(0.0f, gs.melee_timer - dt);
    if(gs.melee_timer <= 0.001f) gs.melee_is_quick = false;
    gs.grenade_throw_timer = max(0.0f, gs.grenade_throw_timer - dt);
    gs.slide_exit_pop = exp_lerp(gs.slide_exit_pop, 0.0f, 14.0f, dt);

    if(gs.sprint_alpha > 0.35f && !gs.sprinting && (want_ads || firing))
        gs.sprint_out_pop = 1.0f;
    gs.sprint_out_pop = exp_lerp(gs.sprint_out_pop, 0.0f, 18.0f, dt);

    // Breathing & airborne state
    gs.idle_time += dt;
    if(gs.idle_time > 1000.0f) gs.idle_time -= 1000.0f;
    gs.air_alpha = exp_lerp(gs.air_alpha, onfloor ? 0.0f : 1.0f, onfloor ? 15.0f : 9.0f, dt);
    gs.vel_z_smooth = exp_lerp(gs.vel_z_smooth, onfloor ? 0.0f : clamp(vel.z, -2.2f, 2.2f), onfloor ? 16.0f : 9.5f, dt);

    // Look sway & damping (heavily steadied during ADS)
    float ads_steady = 1.0f - 0.78f * gs.ads_alpha;
    gs.sway_x = exp_lerp(gs.sway_x, clamp(-gs.look_yaw_vel * 0.09f * ads_steady * vm_sway, -0.14f, 0.14f), 16.0f, dt);
    gs.sway_y = exp_lerp(gs.sway_y, clamp(gs.look_pitch_vel * 0.07f * ads_steady * vm_sway, -0.10f, 0.10f), 16.0f, dt);
    gs.sway_roll = exp_lerp(gs.sway_roll, clamp(-gs.look_yaw_vel * 3.5f * ads_steady * vm_sway, -6.0f, 6.0f), 14.0f, dt);
    gs.look_yaw_vel = exp_lerp(gs.look_yaw_vel, 0.0f, 22.0f, dt);
    gs.look_pitch_vel = exp_lerp(gs.look_pitch_vel, 0.0f, 22.0f, dt);

    // Strafe, jump & landing spring suspensions
    gs.strafe_roll = exp_lerp(gs.strafe_roll, float(strafe_dir) * 2.8f * (1.0f - 0.65f * gs.ads_alpha), 11.0f, dt);
    gs.land_dip_vel += (-gs.land_dip * 145.0f - gs.land_dip_vel * 15.5f) * dt;
    gs.land_dip = clamp(gs.land_dip + gs.land_dip_vel * dt, -0.26f, 0.14f);

    gs.jump_dip_vel += (-gs.jump_dip * 155.0f - gs.jump_dip_vel * 16.0f) * dt;
    gs.jump_dip = clamp(gs.jump_dip + gs.jump_dip_vel * dt, -0.16f, 0.14f);

    // Walk & sprint figure-8 bob cadence (weapon-class weighted, suppressed when sliding)
    const bool is_light = (gs.cur_weapon == GUN_KNIFE || gs.cur_weapon == GUN_PISTOL || gs.cur_weapon == GUN_GRENADE);
    float horiz_speed = vel.magnitudexy();
    float move_frac = clamp(horiz_speed / max(maxspeed, 1.0f), 0.0f, 1.5f);
    float crouch_bob_scale = 1.0f - 0.28f * gs.crouch_alpha;
    float reload_bob_scale = reloading ? 0.55f : 1.0f;
    float target_amp = (onfloor && !gs.sliding && move_frac > 0.05f)
        ? move_frac * (1.0f - 0.80f * gs.ads_alpha) * crouch_bob_scale * reload_bob_scale
        : 0.0f;
    gs.bob_amp = exp_lerp(gs.bob_amp, target_amp, gs.sliding ? 18.0f : 10.5f, dt);
    if(onfloor && !gs.sliding)
    {
        float class_freq = is_light ? 1.15f : 0.96f;
        float cadence = (8.8f + 4.4f * gs.sprint_alpha) * class_freq;
        gs.bob_phase += dt * cadence * (0.45f + 0.55f * min(move_frac, 1.25f));
        if(gs.bob_phase > PI2 * 100.0f) gs.bob_phase -= PI2 * 100.0f;
    }

    // 2nd-order damped mechanical recoil springs
    gs.vm_kick_back_vel  += (-gs.vm_kick_back * 300.0f - gs.vm_kick_back_vel * 27.0f) * dt;
    gs.vm_kick_back       = clamp(gs.vm_kick_back + gs.vm_kick_back_vel * dt, -0.08f, 0.90f);
    gs.vm_kick_pitch_vel += (-gs.vm_kick_pitch * 275.0f - gs.vm_kick_pitch_vel * 24.0f) * dt;
    gs.vm_kick_pitch      = clamp(gs.vm_kick_pitch + gs.vm_kick_pitch_vel * dt, -2.5f, 20.0f);

    gs.vm_kick_roll = exp_lerp(gs.vm_kick_roll, 0.0f, 18.0f, dt);
    gs.vm_kick_yaw  = exp_lerp(gs.vm_kick_yaw,  0.0f, 20.0f, dt);

    // Camera viewkick & hit flinch smooth spring return
    gs.cam_kick_pitch = exp_lerp(gs.cam_kick_pitch, 0.0f, 13.0f, dt);
    gs.cam_kick_yaw   = exp_lerp(gs.cam_kick_yaw,   0.0f, 15.0f, dt);
    gs.cam_kick_roll  = exp_lerp(gs.cam_kick_roll,  0.0f, 16.0f, dt);
    gs.flinch_pitch   = exp_lerp(gs.flinch_pitch,   0.0f, 12.0f, dt);
    gs.flinch_yaw     = exp_lerp(gs.flinch_yaw,     0.0f, 14.0f, dt);
    gs.flinch_roll    = exp_lerp(gs.flinch_roll,    0.0f, 13.0f, dt);
    gs.shellshock_timer = max(0.0f, gs.shellshock_timer - dt);
    if(gs.shellshock_timer <= 0.0f) gs.shellshock_strength = 0.0f;
    else gs.shellshock_strength = exp_lerp(gs.shellshock_strength, 0.0f, 2.2f, dt);

    // Crosshair bloom & hitmarker decay
    float target_bloom = move_frac * 0.45f + gs.sprint_alpha * 0.65f + (onfloor ? 0.0f : 0.55f);
    gs.ch_bloom = exp_lerp(gs.ch_bloom, target_bloom, (gs.ch_bloom > target_bloom) ? 10.0f : 14.0f, dt);
    gs.hit_timer = max(0.0f, gs.hit_timer - dt);
}

float gunplay_speed_multiplier()
{
    if(!modernfeel) return 1.0f;
    // Slight realistic strafe/ADS movement trim (~82% at full ADS) + crisp sprint speed + weapon weight
    float sprint_mul = 1.0f + (sprintspeed - 1.0f) * gs.sprint_alpha;
    float ads_mul = 1.0f - 0.18f * gs.ads_alpha;
    return sprint_mul * ads_mul * weapon_variant_move_speed_mult(player1, gs.cur_weapon);
}

float gunplay_air_control_multiplier()
{
    return modernfeel ? 1.15f : 1.0f;
}

float gunplay_effective_fov(float base_fov, float scope_fov, bool sniper_active)
{
    if(!modernfeel) return base_fov;
    float sprint_fov = min(122.0f, base_fov + sprintfovboost * gs.sprint_alpha + (sprintfovboost + 2.5f) * gs.slide_alpha);
    float ads_scale = weapon_variant_ads_fov_scale(player1, gs.cur_weapon, g_specs[gs.cur_weapon].ads_fov_scale);
    float target_ads_fov = sniper_active ? scope_fov : (base_fov * ads_scale);
    float t = smoothstep01(gs.ads_alpha);
    return sprint_fov + (target_ads_fov - sprint_fov) * t;
}

float gunplay_mouse_sens_multiplier(float base_fov, float scope_fov, bool sniper_active)
{
    if(!modernfeel || gs.ads_alpha <= 0.001f) return 1.0f;
    float target_scale = adssensscale;
    if(autoadssens)
    {
        float cur_fov = gunplay_effective_fov(base_fov, scope_fov, sniper_active);
        float base_tan = tanf(base_fov * 0.5f * RAD);
        float cur_tan = tanf(cur_fov * 0.5f * RAD);
        return (base_tan > 1e-4f) ? clamp(cur_tan / base_tan, 0.10f, 1.5f) : 1.0f;
    }
    return 1.0f + (target_scale - 1.0f) * smoothstep01(gs.ads_alpha);
}

float gunplay_viewmodel_fov()
{
    if(!modernfeel) return 75.0f;
    float ads_vm = g_specs[gs.cur_weapon].ads_vm_fov;
    return viewmodelfov + (ads_vm - viewmodelfov) * smoothstep01(gs.ads_alpha);
}

float gunplay_weapon_switch_scale()
{
    return modernfeel ? weaponswitchspeed : 1.0f;
}

float gunplay_crosshair_alpha()
{
    if(!modernfeel || !crosshairfadeads) return 1.0f;
    return clamp(1.0f - gs.ads_alpha * 1.25f, 0.0f, 1.0f);
}

float gunplay_crosshair_bloom(int shots)
{
    if(!modernfeel || !crosshairbloom) return 1.0f;
    float bloom = 1.0f + 0.42f * gs.ch_bloom + 0.08f * min(shots, 4);
    float ads_tighten = 1.0f - 0.40f * gs.ads_alpha;
    return clamp(bloom * ads_tighten, 0.65f, 2.25f);
}

float gunplay_ads_dot_alpha()
{
    if(!modernfeel || !adsdot || gs.ads_alpha <= 0.15f) return 0.0f;
    if(gs.cur_weapon == GUN_SNIPER && gunplay_sniper_scoped()) return 0.0f;
    if(adsdot == 1 && g_specs[gs.cur_weapon].true_irons) return 0.0f;
    return clamp((gs.ads_alpha - 0.15f) / 0.65f, 0.0f, 1.0f);
}

float gunplay_spread_multiplier(int weapon_type)
{
    if(!modernfeel) return 1.0f;
    int wt = clamp_weap(weapon_type);
    float m = 1.0f - gs.ads_alpha * (1.0f - g_specs[wt].ads_spread_mult);
    return m * (1.0f + 0.45f * gs.sprint_alpha);
}

float gunplay_recoil_multiplier(int weapon_type)
{
    if(!modernfeel) return 1.0f;
    int wt = clamp_weap(weapon_type);
    return 1.0f - gs.ads_alpha * (1.0f - g_specs[wt].ads_recoil_mult);
}

void gunplay_consume_camera_kick(float &out_pitch, float &out_yaw, float &out_roll)
{
    if(!modernfeel)
    {
        out_pitch = out_yaw = out_roll = 0.0f;
        return;
    }
    const float ads_damp = 1.0f - 0.85f * smoothstep01(gs.ads_alpha);
    const float sprint_mult = 1.0f + 0.65f * gs.sprint_alpha;
    const float bob_p = (sinf(gs.bob_phase * 2.0f) * 0.24f * gs.bob_amp * sprint_mult + gs.land_dip * 7.5f + gs.jump_dip * 3.5f - gs.crouch_vel * 0.28f) * cam_bob * ads_damp;
    const float bob_r = (sinf(gs.bob_phase) * 0.34f * gs.bob_amp * sprint_mult) * cam_bob * camrollscale * ads_damp;
    const float vault_p = (gs.vault_timer > 0.001f) ? (-2.2f * sinf(clamp(gs.vault_timer / 0.28f, 0.0f, 1.0f) * PI)) : 0.0f;
    const float shock_p = (gs.shellshock_timer > 0.001f) ? (sinf(gs.idle_time * 42.0f) * 1.15f * gs.shellshock_strength) : 0.0f;
    const float shock_r = (gs.shellshock_timer > 0.001f) ? (cosf(gs.idle_time * 35.0f) * 1.65f * gs.shellshock_strength) : 0.0f;
    float melee_cam_p = 0.0f, melee_cam_r = 0.0f;
    if(gs.melee_timer > 0.001f)
    {
        float mp = 1.0f - clamp(gs.melee_timer / max(gs.melee_dur, 0.01f), 0.0f, 1.0f);
        float strike = bell_pulse(mp, 0.32f, 0.14f);
        melee_cam_p = -1.35f * strike * camviewkick;
        melee_cam_r = -1.85f * strike * camviewkick * camrollscale;
    }

    float scope_p = 0.0f, scope_y = 0.0f;
    if(gunplay_sniper_scoped())
    {
        float sway_mult = gs.holding_breath ? 0.08f : (gs.breath_exhaust_timer > 0.0f ? 1.55f : 1.0f);
        scope_p = sinf(gs.idle_time * 1.45f) * 0.28f * sway_mult;
        scope_y = cosf(gs.idle_time * 0.92f) * 0.34f * sway_mult;
    }

    float bolt_cam_p = 0.0f, bolt_cam_r = 0.0f;
    if(gs.bolt_active && gs.bolt_dur > 0.01f && !gunplay_sniper_scoped())
    {
        float p = gs.bolt_timer / gs.bolt_dur;
        if(p >= 0.06f && p < 0.94f)
        {
            float u = (p - 0.06f) / 0.88f;
            float lift = 0.0f, pull = 0.0f, bl = 0.0f, bp = 0.0f, bpu = 0.0f, blo = 0.0f;
            compute_bolt_kinematics(u, lift, pull, bl, bp, bpu, blo);
            float cam_d = (1.0f - 0.55f * smoothstep01(gs.ads_alpha)) * camviewkick;
            bolt_cam_p = (-0.38f * bp + 0.25f * bpu - 0.22f * blo) * cam_d;
            bolt_cam_r = (-0.75f * bl + 0.85f * blo) * cam_d * camrollscale;
        }
    }

    out_pitch = gs.cam_kick_pitch + gs.flinch_pitch + bob_p + vault_p + shock_p + scope_p + bolt_cam_p + melee_cam_p - (1.4f + 1.1f * gs.slide_slope_boost) * gs.slide_alpha;
    out_yaw   = gs.cam_kick_yaw + gs.flinch_yaw + scope_y;
    out_roll  = gs.cam_kick_roll + gs.flinch_roll + bob_r + shock_r + bolt_cam_r + melee_cam_r + (-3.8f * gs.slide_alpha * camrollscale);
}

static void compute_melee_motion(float &out_right, float &out_forward, float &out_up,
                                 float &out_yaw, float &out_pitch, float &out_roll)
{
    out_right = out_forward = out_up = out_yaw = out_pitch = out_roll = 0.0f;
    if(gs.melee_timer <= 0.001f) return;
    float p = 1.0f - clamp(gs.melee_timer / max(gs.melee_dur, 0.01f), 0.0f, 1.0f);
    // 3-phase melee: anticipation coil [0..0.18] -> explosive strike [0.18..0.52] -> return [0.52..1.0]
    float coil = bell_pulse(p, 0.11f, 0.07f);
    float strike = smooth_range(0.14f, 0.34f, p) * (1.0f - smooth_range(0.46f, 0.96f, p));
    if(gs.melee_is_quick)
    {
        // Rifle-butt / pistol-whip horizontal sweep across chest
        out_right   =  0.045f * coil - 0.14f * strike;
        out_forward = -0.040f * coil + 0.24f * strike;
        out_up      =  0.025f * coil - 0.03f * strike;
        out_yaw     = -10.0f * coil + 28.0f * strike;
        out_pitch   =  6.0f * coil - 10.0f * strike;
        out_roll    =  10.0f * coil - 26.0f * strike;
    }
    else
    {
        // Crisp diagonal knife slash lunge
        out_right   =  0.055f * coil - 0.16f * strike;
        out_forward = -0.045f * coil + 0.28f * strike;
        out_up      =  0.035f * coil - 0.05f * strike;
        out_yaw     = -12.0f * coil + 22.0f * strike;
        out_pitch   =  10.0f * coil - 20.0f * strike;
        out_roll    =  14.0f * coil - 32.0f * strike;
    }
}

static void compute_locomotion_bob(int wt, float t_ads, float t_spr, float side_sign,
                                   float &out_right, float &out_forward, float &out_up,
                                   float &out_yaw, float &out_pitch, float &out_roll)
{
    const bool is_light = (wt == GUN_KNIFE || wt == GUN_PISTOL || wt == GUN_GRENADE);
    const float w_scale = is_light ? 0.78f : 1.05f;
    // C-infinity smooth figure-8 Lissajous (no cusp discontinuities)
    const float bx = sinf(gs.bob_phase);
    const float by = 0.5f * (cosf(gs.bob_phase * 2.0f) - 1.0f); // [0..-1], dips at each step
    const float bro = sinf(gs.bob_phase + 0.35f);
    const float bpi = sinf(gs.bob_phase * 2.0f + 0.25f);

    const float walk_w = (1.0f - t_spr) * (1.0f - gs.slide_alpha) * gs.bob_amp * vm_bob;
    out_right   = (bx * 0.034f * walk_w) * side_sign;
    out_forward = (-by * 0.014f * walk_w);
    out_up      = (by * 0.024f * walk_w);
    out_yaw     = (bx * 0.55f * walk_w) * side_sign;
    out_pitch   = (bpi * 0.65f * walk_w);
    out_roll    = (bro * 1.15f * walk_w) * side_sign;

    if(t_spr > 0.001f)
    {
        const float spr_amp = t_spr * (1.0f - gs.slide_alpha) * (0.35f + 0.65f * min(gs.bob_amp, 1.25f)) * vm_bob * w_scale;
        out_right   += (bx * 0.078f * spr_amp) * side_sign;
        out_forward += (cosf(gs.bob_phase * 2.0f) * 0.032f * spr_amp);
        out_up      += ((by + 0.35f) * 0.064f * spr_amp);
        out_yaw     += (bx * 3.4f * spr_amp) * side_sign;
        out_pitch   += (bpi * 2.4f * spr_amp);
        out_roll    += (cosf(gs.bob_phase) * 2.8f * spr_amp) * side_sign;
    }
    (void)t_ads;
}

float gunplay_camera_z_offset()
{
    return modernfeel ? gs.step_smooth_z : 0.0f;
}

void gunplay_compute_viewmodel(int weapon_type, int hand_index, bool righthanded,
                               float &out_right, float &out_forward, float &out_up,
                               float &out_yaw, float &out_pitch, float &out_roll)
{
    if(!modernfeel)
    {
        out_right = out_forward = out_up = out_yaw = out_pitch = out_roll = 0.0f;
        return;
    }

    int wt = clamp_weap(weapon_type);
    const GunplayWeaponSpec &sp = g_specs[wt];
    float t_ads = smoothstep01(gs.ads_alpha);
    float t_spr = smoothstep01(gs.sprint_alpha);
    // side_sign = +1 when gun sits on the right side of screen (non-mirrored MD3), -1 when on left side (ANIM_MIRROR)
    bool on_right_side = (righthanded == (hand_index == 0));
    float side_sign = on_right_side ? 1.0f : -1.0f;

    // Base hipfire -> dead-center ADS interpolation
    vec hip(sp.hip_offset.x + vm_hip_x, sp.hip_offset.y + vm_hip_y, sp.hip_offset.z + vm_hip_z);
    vec ads(sp.ads_offset.x + vm_ads_x, sp.ads_offset.y + vm_ads_y, sp.ads_offset.z + vm_ads_z);

    out_right   = (hip.x + (ads.x - hip.x) * t_ads) * side_sign;
    out_forward =  hip.y + (ads.y - hip.y) * t_ads;
    out_up      =  hip.z + (ads.z - hip.z) * t_ads;

    // Eye-space rotations around weapon grip pivot + weighted ADS cheek-weld arc
    const float ads_arc = sinf(PI * t_ads);
    out_right   += (-0.018f * ads_arc) * side_sign;
    out_forward += ( 0.022f * ads_arc);
    out_yaw      = (sp.ads_angles.x * t_ads + 0.8f * ads_arc) * side_sign;
    out_pitch    =  sp.ads_angles.y * t_ads + 0.9f * ads_arc;
    out_roll     = (sp.ads_angles.z * t_ads - 2.2f * ads_arc) * side_sign;

    // Organic Lissajous idle breathing (heavily steadied in ADS & crouch)
    const float breath_damp = (1.0f - 0.85f * t_ads) * (1.0f - 0.35f * gs.crouch_alpha);
    out_right += cosf(gs.idle_time * 0.82f) * 0.005f * breath_damp * side_sign;
    out_up    += sinf(gs.idle_time * 1.65f) * 0.008f * breath_damp;
    out_roll  += sinf(gs.idle_time * 0.82f) * 0.45f  * breath_damp * side_sign;

    // Clip-free athletic sprint poses (per-weapon-class cadence + crisp sprint-out pop)
    const bool is_light = (wt == GUN_KNIFE || wt == GUN_PISTOL || wt == GUN_GRENADE);
    if(t_spr > 0.001f)
    {
        const float w_scale = is_light ? 0.78f : 1.05f;
        float stride_x = sinf(gs.bob_phase) * 0.045f * vm_bob * w_scale;
        float stride_y = (0.5f * cosf(gs.bob_phase * 2.0f)) * 0.055f * vm_bob * w_scale;
        float stride_p = sinf(gs.bob_phase * 2.0f) * 1.6f * vm_bob * w_scale;
        if(sprintstyle == 1)
        {
            out_right   += (-0.02f + stride_x * 0.7f) * t_spr * side_sign;
            out_forward += ( 0.18f + cosf(gs.bob_phase) * 0.025f * vm_bob) * t_spr;
            out_up      += (-0.15f + stride_y) * t_spr;
            out_yaw     += ((is_light ? 7.0f : 11.0f) + sinf(gs.bob_phase) * 2.2f * vm_bob) * t_spr * side_sign;
            out_pitch   += ((is_light ? -6.0f : -10.5f) + stride_p) * t_spr;
            out_roll    += (-2.5f + cosf(gs.bob_phase) * 1.4f * vm_bob) * t_spr * side_sign;
        }
        else
        {
            out_right   += ( 0.00f + stride_x * 0.5f) * t_spr * side_sign;
            out_forward += ( 0.16f) * t_spr;
            out_up      += (-0.18f + stride_y * 0.75f) * t_spr;
            out_yaw     += ( 6.5f) * t_spr * side_sign;
            out_pitch   += (-11.5f + stride_p * 0.7f) * t_spr;
            out_roll    += ( 0.0f) * t_spr * side_sign;
        }
    }
    if(gs.sprint_out_pop > 0.001f)
    {
        float sp_pop = gs.sprint_out_pop * (1.0f - 0.5f * t_ads);
        out_up    += 0.022f * sp_pop;
        out_pitch += 2.6f * sp_pop;
        out_roll  += 3.2f * sp_pop * side_sign;
    }

    // Smooth figure-8 walk bob, look sway, jump/land/airborne float & crouch inertia
    const float bx = sinf(gs.bob_phase);
    const float by = 0.5f * (cosf(gs.bob_phase * 2.0f) - 1.0f);
    float wbob_x = bx * 0.022f * gs.bob_amp * vm_bob;
    float wbob_y = by * 0.016f * gs.bob_amp * vm_bob;
    float air_fall_lift = gs.air_alpha * (0.028f - 0.014f * clamp(gs.vel_z_smooth, -1.5f, 1.5f)) * (1.0f - 0.72f * t_ads);
    out_right   += (wbob_x * side_sign + gs.sway_x) * (1.0f - 0.55f * t_spr) * (1.0f - 0.85f * gs.slide_alpha);
    out_up      += wbob_y * (1.0f - 0.55f * t_spr) + gs.sway_y + gs.land_dip + gs.jump_dip
                 + air_fall_lift
                 - 0.022f * gs.crouch_alpha * (1.0f - t_ads)
                 - gs.crouch_vel * 0.004f * (1.0f - 0.7f * t_ads);
    out_pitch   += (gs.land_dip * 18.0f + gs.jump_dip * 10.0f - gs.air_alpha * 2.5f) * (1.0f - 0.65f * t_ads);
    out_roll    += (-gs.sway_roll - gs.strafe_roll) * (1.0f - 0.6f * t_ads)
                 + bx * 0.75f * gs.bob_amp * vm_bob * (1.0f - 0.55f * t_spr) * side_sign
                 + 2.5f * gs.crouch_alpha * (1.0f - t_ads) * side_sign
                 + gs.crouch_vel * 0.65f * (1.0f - 0.6f * t_ads) * side_sign;

    // Tactical Slide cant + jump slide-cancel pop
    if(gs.slide_alpha > 0.001f)
    {
        float sa = gs.slide_alpha * (1.0f - t_ads);
        out_forward += 0.14f * sa;
        out_up      -= 0.085f * sa;
        out_yaw     += 14.0f * sa * side_sign;
        out_pitch   -= 4.5f * sa;
        out_roll    -= 16.0f * sa * side_sign;
    }
    if(gs.slide_exit_pop > 0.001f)
    {
        out_up    += 0.028f * gs.slide_exit_pop;
        out_pitch += 3.2f * gs.slide_exit_pop;
    }

    // Ledge mantle / vault hand dip
    if(gs.vault_timer > 0.001f)
    {
        float vp = sinf(clamp(gs.vault_timer / 0.28f, 0.0f, 1.0f) * PI);
        out_up      -= 0.095f * vp;
        out_forward += 0.09f * vp;
        out_pitch   -= 9.5f * vp;
        out_roll    -= 12.0f * vp * side_sign;
    }

    // 2-stage weapon-switch Holster (0..0.5) -> Draw (0.5..1.0) with upward settle
    if(gs.equip_timer > 0.001f && gs.equip_dur > 0.01f)
    {
        float ep = 1.0f - clamp(gs.equip_timer / gs.equip_dur, 0.0f, 1.0f);
        float dip = (ep < 0.5f) ? smoothstep01(ep * 2.0f) : (1.0f - smoothstep01((ep - 0.5f) * 2.0f));
        float settle = (ep >= 0.5f) ? sinf((ep - 0.5f) * 2.0f * PI) * 0.018f : 0.0f;
        out_up      += (-0.18f * dip + settle);
        out_forward +=  0.09f * dip;
        out_pitch   += (-15.0f * dip + settle * 85.0f);
        out_roll    -=  9.5f * dip * side_sign;
    }

    // 3-phase melee slash / quickmelee gun-bash
    if(gs.melee_timer > 0.001f)
    {
        float mr = 0.0f, mf = 0.0f, mu = 0.0f, my = 0.0f, mp = 0.0f, mro = 0.0f;
        compute_melee_motion(mr, mf, mu, my, mp, mro);
        out_right   += mr * side_sign;
        out_forward += mf;
        out_up      += mu;
        out_yaw     += my * side_sign;
        out_pitch   += mp;
        out_roll    += mro * side_sign;
    }

    // Choreographed 4-stage procedural reload per weapon class
    if(gs.reload_alpha > 0.001f)
    {
        float rt = gs.reload_progress;
        if(wt == GUN_AKIMBO && hand_index == 1) rt = clamp(rt - 0.06f, 0.0f, 1.0f);
        float env = smooth_range(0.0f, 0.16f, rt) * (1.0f - smooth_range(0.85f, 1.0f, rt)) * gs.reload_alpha;

        float r_right = -0.05f * env;
        float r_fwd   =  0.16f * env;
        float r_up    = -0.12f * env;
        float r_yaw   =  16.0f * env;
        float r_pitch = -10.5f * env;
        float r_roll  = -16.0f * env;

        if(wt == GUN_SHOTGUN)
        {
            r_roll -= 10.0f * env;
            float shells = bell_pulse(rt, 0.26f, 0.045f) + bell_pulse(rt, 0.44f, 0.045f) + bell_pulse(rt, 0.62f, 0.045f);
            r_up    += 0.048f * shells * gs.reload_alpha;
            r_pitch += 6.0f * shells * gs.reload_alpha;
            float rack = bell_pulse(rt, 0.82f, 0.045f);
            r_fwd   -= 0.09f * rack * gs.reload_alpha;
            r_pitch -= 4.5f * rack * gs.reload_alpha;
        }
        else if(weapon_variant_is_bolt_action(player1, wt))
        {
            // Cant -> mag swap -> 4-beat bolt-action cycle (lift, pull, push, lock)
            float mag_out = bell_pulse(rt, 0.22f, 0.068f);
            float mag_in  = bell_pulse(rt, 0.42f, 0.045f);
            float u_bolt = clamp((rt - 0.50f) / 0.44f, 0.0f, 1.0f);
            float b_lift = 0.0f, b_pull = 0.0f, bolt_lift = 0.0f, bolt_pull = 0.0f, bolt_push = 0.0f, bolt_lock = 0.0f;
            if(rt >= 0.50f && rt <= 0.94f)
                compute_bolt_kinematics(u_bolt, b_lift, b_pull, bolt_lift, bolt_pull, bolt_push, bolt_lock);

            r_up    += (-0.042f * mag_out + 0.055f * mag_in + 0.025f * bolt_lift - 0.030f * bolt_lock) * gs.reload_alpha;
            r_fwd   += ( 0.020f * mag_out - 0.085f * bolt_pull + 0.055f * bolt_push) * gs.reload_alpha;
            r_pitch += (-5.0f * mag_out + 6.0f * mag_in + 4.5f * bolt_lift - 5.5f * bolt_pull + 4.0f * bolt_lock) * gs.reload_alpha;
            r_roll  += (-4.0f * mag_out + 5.0f * mag_in - 9.0f * bolt_lift + 11.0f * bolt_lock) * gs.reload_alpha;
        }
        else if(wt == GUN_PISTOL || wt == GUN_AKIMBO)
        {
            float eject = bell_pulse(rt, 0.24f, 0.068f);
            float seat  = bell_pulse(rt, 0.54f, 0.042f);
            float slide_rel = bell_pulse(rt, 0.78f, 0.036f);

            r_up    += (-0.040f * eject + 0.060f * seat + 0.018f * slide_rel) * gs.reload_alpha;
            r_fwd   += ( 0.020f * eject - 0.065f * slide_rel) * gs.reload_alpha;
            r_pitch += (-6.0f * eject + 7.5f * seat - 5.5f * slide_rel) * gs.reload_alpha;
            r_roll  += (-4.5f * eject + 5.5f * seat + 10.5f * slide_rel) * gs.reload_alpha;
        }
        else
        {
            // Assault / Carbine / Subgun: mag release flick -> seat thump -> charging handle pull & bolt slam
            float eject = bell_pulse(rt, 0.25f, 0.072f);
            float seat  = bell_pulse(rt, 0.56f, 0.044f);
            float pull  = bell_pulse(rt, 0.78f, 0.038f);
            float slam  = bell_pulse(rt, 0.85f, 0.028f);

            r_up    += (-0.045f * eject + 0.058f * seat - 0.018f * pull + 0.022f * slam) * gs.reload_alpha;
            r_fwd   += ( 0.025f * eject - 0.080f * pull + 0.045f * slam) * gs.reload_alpha;
            r_pitch += (-5.5f * eject + 6.8f * seat - 5.0f * pull + 4.5f * slam) * gs.reload_alpha;
            r_roll  += (-3.5f * eject + 5.0f * seat + 9.5f * pull - 7.5f * slam) * gs.reload_alpha;
        }

        out_right   += r_right * side_sign;
        out_forward += r_fwd;
        out_up      += r_up;
        out_yaw     += r_yaw * side_sign;
        out_pitch   += r_pitch;
        out_roll    += r_roll * side_sign;
    }

    // 3-phase tactical weapon inspect choreography
    if(gs.inspecting && gs.reload_alpha < 0.05f && t_ads < 0.05f)
    {
        const float it = gunplay_inspect_progress();
        const float env = smooth_range(0.0f, 0.14f, it) * (1.0f - smooth_range(0.84f, 1.0f, it));
        const float p1 = bell_pulse(it, 0.24f, 0.14f);
        const float p2 = bell_pulse(it, 0.58f, 0.14f);
        const float p3 = smooth_range(0.76f, 0.96f, it);
        const float settle = 1.0f - p3 * 0.25f;

        out_right   += (-0.12f * p1 + 0.04f * p2) * env * settle * side_sign;
        out_up      += ( 0.06f * p1 + 0.04f * p2) * env * settle;
        out_forward += ( 0.08f * env) * settle;
        out_yaw     += ( 28.0f * p1 - 18.0f * p2) * env * settle * side_sign;
        out_roll    += (-26.0f * p1 + 32.0f * p2) * env * settle * side_sign;
        out_pitch   += (  8.0f * p1 -  4.0f * p2) * env * settle;
    }

    // Post-shot bolt-action chambering cycle (MD3 viewmodel fallback)
    if(gs.bolt_active && gs.reload_alpha <= 0.01f)
    {
        float br = 0.0f, bf = 0.0f, bu = 0.0f, by = 0.0f, bp = 0.0f, bro = 0.0f, bpull = 0.0f, blift = 0.0f;
        gunplay_get_bolt_motion(br, bf, bu, by, bp, bro, bpull, blift);
        float bolt_ads_damp = 1.0f - 0.30f * t_ads;
        out_right   += br * bolt_ads_damp * side_sign;
        out_forward += bf * bolt_ads_damp;
        out_up      += bu * bolt_ads_damp;
        out_yaw     += by * bolt_ads_damp * side_sign;
        out_pitch   += bp * bolt_ads_damp;
        out_roll    += bro * bolt_ads_damp * side_sign;
    }

    // Mechanical recoil springs (strong shoulder punch + visible muzzle rise)
    out_forward -= gs.vm_kick_back * 0.92f;
    out_pitch   += gs.vm_kick_pitch * (1.0f - 0.15f * t_ads);
    out_yaw     += gs.vm_kick_yaw * (1.0f - 0.45f * t_ads) * side_sign;
    out_roll    += gs.vm_kick_roll * 0.65f * (1.0f - 0.50f * t_ads) * side_sign;
}

void gunplay_get_gltf_motion(float &out_right, float &out_forward, float &out_up,
                             float &out_yaw, float &out_pitch, float &out_roll,
                             bool right_handed)
{
    if(!modernfeel)
    {
        out_right = out_forward = out_up = out_yaw = out_pitch = out_roll = 0.0f;
        return;
    }
    const float side = right_handed ? 1.0f : -1.0f;
    const float t_ads = smoothstep01(gs.ads_alpha);
    const float t_spr = smoothstep01(gs.sprint_alpha);
    const float ads_damp_sway = 1.0f - 0.85f * t_ads;
    const float ads_damp_phys = 1.0f - 0.65f * t_ads;
    const float breath_damp = (1.0f - 0.85f * t_ads) * (1.0f - 0.35f * gs.crouch_alpha);

    float bob_r = 0.0f, bob_f = 0.0f, bob_u = 0.0f, bob_y = 0.0f, bob_p = 0.0f, bob_ro = 0.0f;
    compute_locomotion_bob(gs.cur_weapon, t_ads, t_spr, side, bob_r, bob_f, bob_u, bob_y, bob_p, bob_ro);

    // Airborne float responds naturally to vertical velocity (rise lag vs fall weightlessness)
    const float air_lift = gs.air_alpha * (0.032f - 0.018f * clamp(gs.vel_z_smooth, -1.5f, 1.5f)) * ads_damp_phys;
    const float land_pitch = gs.land_dip * 14.0f + gs.jump_dip * 8.0f;

    out_right   = bob_r + gs.sway_x * 0.30f * (1.0f - 0.6f * t_spr) * (1.0f - 0.8f * gs.slide_alpha)
                + cosf(gs.idle_time * 0.82f) * 0.005f * breath_damp * side;
    out_forward = bob_f;
    out_up      = bob_u + gs.sway_y * 0.28f + gs.land_dip + gs.jump_dip
                + sinf(gs.idle_time * 1.65f) * 0.007f * breath_damp
                + air_lift
                - 0.022f * gs.crouch_alpha * (1.0f - t_ads)
                - gs.crouch_vel * 0.005f * ads_damp_phys;
    out_yaw     = bob_y;
    out_pitch   = bob_p + (land_pitch - gs.air_alpha * 2.2f + gs.vel_z_smooth * gs.air_alpha * 1.1f) * ads_damp_phys;
    out_roll    = bob_ro
                + (-gs.sway_roll - gs.strafe_roll) * ads_damp_sway
                + (2.4f * gs.crouch_alpha + gs.crouch_vel * 0.65f) * (1.0f - t_ads) * side
                - gs.land_dip * 8.0f * ads_damp_phys * side;

    // Optional across-chest sprint style offset on top of glTF sprint stance
    if(sprintstyle == 0 && t_spr > 0.001f)
    {
        out_yaw   += 6.0f * t_spr * side;
        out_pitch -= 2.5f * t_spr;
        out_roll  -= 7.0f * t_spr * side;
    }

    if(gs.slide_alpha > 0.001f)
    {
        float sa = gs.slide_alpha * (1.0f - t_ads);
        out_forward += 0.14f * sa;
        out_up      -= 0.085f * sa;
        out_yaw     += 11.5f * sa * side;
        out_pitch   -= 4.0f * sa;
        out_roll    -= 15.0f * sa * side;
    }
    if(gs.slide_exit_pop > 0.001f)
    {
        out_up    += 0.030f * gs.slide_exit_pop;
        out_pitch += 2.8f * gs.slide_exit_pop;
    }
    if(gs.sprint_out_pop > 0.001f)
    {
        float sp_pop = gs.sprint_out_pop * (1.0f - 0.5f * t_ads);
        out_up    += 0.024f * sp_pop;
        out_pitch += 2.2f * sp_pop;
        out_roll  += 2.8f * sp_pop * side;
    }
    if(gs.vault_timer > 0.001f)
    {
        float vp = sinf(clamp(gs.vault_timer / 0.28f, 0.0f, 1.0f) * PI);
        out_up      -= 0.090f * vp;
        out_forward += 0.085f * vp;
        out_pitch   -= 7.0f * vp;
        out_roll    -= 9.5f * vp * side;
    }
    if(gs.melee_timer > 0.001f)
    {
        float mr = 0.0f, mf = 0.0f, mu = 0.0f, my = 0.0f, mp = 0.0f, mro = 0.0f;
        compute_melee_motion(mr, mf, mu, my, mp, mro);
        out_right   += mr * side;
        out_forward += mf;
        out_up      += mu;
        out_yaw     += my * side;
        out_pitch   += mp;
        out_roll    += mro * side;
    }
}

bool gunplay_is_bolt_cycling()
{
    if(!modernfeel) return false;
    if(gs.bolt_active && gs.bolt_dur > 0.01f)
    {
        float p = gs.bolt_timer / gs.bolt_dur;
        if(p >= 0.06f && p < 0.94f) return true;
    }
    if(gs.reload_alpha > 0.01f && weapon_variant_is_bolt_action(player1, gs.cur_weapon))
    {
        if(gs.reload_progress >= 0.50f && gs.reload_progress <= 0.94f) return true;
    }
    return false;
}

float gunplay_bolt_cycle_progress()
{
    if(!modernfeel) return 0.0f;
    if(gs.bolt_active && gs.bolt_dur > 0.01f)
    {
        float p = gs.bolt_timer / gs.bolt_dur;
        if(p >= 0.06f && p < 0.94f)
            return clamp((p - 0.06f) / 0.88f, 0.0f, 1.0f);
        return 0.0f;
    }
    if(gs.reload_alpha > 0.01f && weapon_variant_is_bolt_action(player1, gs.cur_weapon))
    {
        if(gs.reload_progress >= 0.50f && gs.reload_progress <= 0.94f)
            return clamp((gs.reload_progress - 0.50f) / 0.44f, 0.0f, 1.0f);
    }
    return 0.0f;
}

float gunplay_bolt_hand_weight()
{
    if(!modernfeel || !gunplay_is_bolt_cycling()) return 0.0f;
    float u = gunplay_bolt_cycle_progress();
    float w = smooth_range(0.00f, 0.14f, u) * (1.0f - smooth_range(0.86f, 1.00f, u));
    if(gs.reload_alpha > 0.01f && !gs.bolt_active)
        w *= gs.reload_alpha;
    return clamp(w, 0.0f, 1.0f);
}

void gunplay_get_bolt_motion(float &out_right, float &out_forward, float &out_up,
                             float &out_yaw, float &out_pitch, float &out_roll,
                             float &out_bolt_pull, float &out_bolt_lift_deg)
{
    out_right = out_forward = out_up = 0.0f;
    out_yaw = out_pitch = out_roll = 0.0f;
    out_bolt_pull = out_bolt_lift_deg = 0.0f;
    if(!modernfeel) return;

    if(gs.bolt_active && gs.bolt_dur > 0.01f)
    {
        float p = clamp(gs.bolt_timer / gs.bolt_dur, 0.0f, 1.0f);
        if(p >= 0.06f && p < 0.94f)
        {
            float u = clamp((p - 0.06f) / 0.88f, 0.0f, 1.0f);
            float lift = 0.0f, pull = 0.0f, beat_lift = 0.0f, beat_pull = 0.0f, beat_push = 0.0f, beat_lock = 0.0f;
            compute_bolt_kinematics(u, lift, pull, beat_lift, beat_pull, beat_push, beat_lock);

            float env = smooth_range(0.00f, 0.14f, u) * (1.0f - smooth_range(0.86f, 1.00f, u));
            float spr_scale = 1.0f - 0.55f * smoothstep01(gs.sprint_alpha);

            out_right   = (-0.028f * env + 0.016f * beat_lift - 0.012f * beat_lock) * spr_scale;
            out_forward = ( 0.015f * env - 0.085f * pull - 0.032f * beat_pull + 0.040f * beat_push) * spr_scale;
            out_up      = (-0.016f * env + 0.024f * beat_lift - 0.012f * beat_pull - 0.022f * beat_lock) * spr_scale;

            out_yaw     = (  7.5f * env + 3.0f * beat_pull - 2.0f * beat_lock) * spr_scale;
            out_pitch   = (  2.5f * env + 3.8f * beat_lift - 4.8f * beat_pull + 2.8f * beat_push - 2.6f * beat_lock) * spr_scale;
            out_roll    = (-13.5f * env - 5.5f * beat_lift + 7.5f * beat_lock) * spr_scale;

            out_bolt_pull     = 0.058f * pull;
            out_bolt_lift_deg = 62.0f * lift;
        }
        return;
    }

    if(gs.reload_alpha > 0.01f && weapon_variant_is_bolt_action(player1, gs.cur_weapon))
    {
        if(gs.reload_progress >= 0.50f && gs.reload_progress <= 0.94f)
        {
            float u = clamp((gs.reload_progress - 0.50f) / 0.44f, 0.0f, 1.0f);
            float lift = 0.0f, pull = 0.0f, beat_lift = 0.0f, beat_pull = 0.0f, beat_push = 0.0f, beat_lock = 0.0f;
            compute_bolt_kinematics(u, lift, pull, beat_lift, beat_pull, beat_push, beat_lock);
            out_bolt_pull     = 0.058f * pull * gs.reload_alpha;
            out_bolt_lift_deg = 62.0f * lift * gs.reload_alpha;
        }
    }
}

bool gunplay_get_hitmarker(float &out_alpha, float &out_scale, bool &out_headshot, bool &out_kill)
{
    if(!modernfeel || !hitmarker || gs.hit_timer <= 0.0f) return false;
    float t = clamp(gs.hit_timer / max(gs.hit_duration, 0.01f), 0.0f, 1.0f);
    out_alpha = min(1.0f, t * 1.45f);
    // Crisp pop-in expansion on impact
    out_scale = 1.0f + 0.45f * powf(t, 2.0f);
    out_headshot = gs.hit_headshot;
    out_kill = gs.hit_kill;
    return true;
}

GunplayWeaponSpec &gunplay_get_spec(int weapon_type)
{
    return g_specs[clamp_weap(weapon_type)];
}

void gunplay_apply_preset(int preset_id)
{
    if(preset_id == 0) // Tactical Balanced
    {
        modernfeel = 1;
        modernhud = 1; codphysics = 1; tacticalslide = 1; healthregen = 1; modernheadshots = 1; reloadcancel = 1;
        adstoggle = 0;
        autoadssens = 1;
        viewmodelfov = 78.0f;
        vm_hip_x = 0.02f; vm_hip_y = 0.08f; vm_hip_z = -0.06f;
        vm_sway = 1.0f; vm_bob = 1.0f;
        sprintspeed = 1.38f; sprintfovboost = 4.5f; sprintstyle = 1; sprintcancelads = 1;
        weaponswitchspeed = 0.65f;
        camviewkick = 1.0f; camrollscale = 1.0f;
        hitmarker = 1; hitmarkersound = 1; crosshairbloom = 1; crosshairfadeads = 1; adsdot = 1;
    }
    else if(preset_id == 1) // Competitive Crisp (minimal visual noise, fast swap/ADS)
    {
        modernfeel = 1;
        modernhud = 1; codphysics = 1; tacticalslide = 1; healthregen = 1; modernheadshots = 1; reloadcancel = 1;
        adstoggle = 0;
        autoadssens = 1;
        viewmodelfov = 86.0f;
        vm_hip_x = 0.06f; vm_hip_y = 0.14f; vm_hip_z = -0.10f;
        vm_sway = 0.45f; vm_bob = 0.40f;
        sprintspeed = 1.42f; sprintfovboost = 3.0f; sprintstyle = 1; sprintcancelads = 1;
        weaponswitchspeed = 0.50f;
        camviewkick = 0.65f; camrollscale = 0.40f;
        hitmarker = 1; hitmarkersound = 1; crosshairbloom = 1; crosshairfadeads = 1; adsdot = 1;
    }
    else if(preset_id == 2) // Stock AC behavior
    {
        modernfeel = 0;
    }
}

// CubeScript commands for keybinds & console
void cmd_ads(bool isdown) { gunplay_set_ads_hold(isdown); }
void cmd_sprint(bool isdown) { gunplay_set_sprint_hold(isdown); }
COMMANDN(ads, cmd_ads, "d");
COMMANDN(sprint, cmd_sprint, "d");
COMMANDF(setads, "i", (int *on) { gunplay_set_ads_hold(*on != 0); });
COMMANDF(gunplaypreset, "i", (int *id) { gunplay_apply_preset(*id); });
COMMANDF(inspect, "", () { gunplay_trigger_inspect(); });
