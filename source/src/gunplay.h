#pragma once

struct GunplayWeaponSpec
{
    const char *label;
    bool  true_irons;         // True if MD3 model supports full centered iron sights without hollow shell artifacts
    float ads_fov_scale;      // Camera FOV multiplier at full ADS (sniper uses scopefov)
    float ads_vm_fov;         // Viewmodel FOV at full ADS
    float ads_speed;          // Transition rate (1/s)
    float ads_spread_mult;    // Spread multiplier at full ADS
    float ads_recoil_mult;    // Camera/physics recoil multiplier at full ADS
    float sprint_out_speed;   // Recovery rate from sprint when firing/ADSing (1/s)
    vec hip_offset;           // Base hipfire offset: (right, forward, up)
    vec ads_offset;           // ADS sight-alignment offset: (right, forward, up)
    vec ads_angles;           // ADS rotation offset: (yaw, pitch, roll)
    float vm_kick_back;       // Procedural recoil pushback
    float vm_kick_pitch;      // Procedural muzzle rise (degrees)
    float cam_kick_pitch;     // Camera vertical kick (degrees)
    float cam_kick_yaw;       // Camera horizontal jitter (degrees)
};

// Frame-rate independent update driven from sub-ms clock before physics/render
void gunplay_update(double dt_seconds, int weapon_type, bool alive, bool editing,
                    bool onfloor, bool crouching, int move_dir, int strafe_dir,
                    const vec &vel, float maxspeed, bool reloading, float reload_progress,
                    bool weaponchanging, bool firing);

// Input & state queries
void gunplay_set_ads_hold(bool down);
void gunplay_set_sprint_hold(bool down);
bool gunplay_try_slide(bool onfloor, int move_dir, int strafe_dir, float yaw_deg);
void gunplay_cancel_slide();
void gunplay_on_mouse_delta(int dx, int dy);
void gunplay_on_jump();
void gunplay_on_land(float impact_z);
void gunplay_on_vault();
void gunplay_on_step_z(float dz);
void gunplay_on_slide_slope(float dz_step);
void gunplay_on_damage(int damage, const vec &attacker_pos, const vec &victim_pos, float victim_yaw);
void gunplay_on_explosion(const vec &exp_pos, const vec &player_pos, float player_yaw);
void gunplay_on_shot(int weapon_type, int shots, bool crouching);
void gunplay_on_hit(bool headshot, bool kill, int damage);
void gunplay_on_weapon_change(int new_type);
void gunplay_on_quickmelee();
void gunplay_on_grenade_throw();
bool gunplay_is_melee_active();
bool gunplay_is_quickmelee();
float gunplay_melee_progress();
void gunplay_trigger_inspect();
void gunplay_cancel_inspect();
bool gunplay_is_inspecting();
float gunplay_inspect_progress();
void gunplay_apply_aim_recoil(double dt_seconds, float &io_pitch, float &io_yaw);
void gunplay_on_player_mouse_pitch(float delta_pitch_deg);
void gunplay_reset();

// Tactical health regeneration (offline/SP) & low-health vignette
void  gunplay_update_health_regen(double dt_seconds, int &health, int lastpain_ms, int cur_ms, bool alive, bool allow_regen);
float gunplay_low_health_alpha(int health, int cur_ms);
bool  gunplay_is_regenerating();

// Reload cancel tracking
void  gunplay_on_reload_start(int prev_mag, int prev_ammo);
bool  gunplay_should_cancel_reload(bool want_fire, bool want_ads, bool want_sprint, bool moving_forward, float progress, bool &out_restore_ammo);
void  gunplay_get_pre_reload_ammo(int &out_mag, int &out_ammo);

bool  gunplay_is_enabled();
bool  gunplay_is_modern_hud();
bool  gunplay_is_cod_physics();
bool  gunplay_autovault_enabled();
bool  gunplay_headshots_enabled();
bool  gunplay_is_sprinting();
bool  gunplay_is_sliding();
float gunplay_sprint_alpha();
float gunplay_slide_alpha();
vec   gunplay_slide_velocity(float base_maxspeed);
float gunplay_ads_alpha();
bool  gunplay_want_ads();
bool  gunplay_want_sprint();
bool  gunplay_sniper_scoped();
bool  gunplay_holding_breath();
float gunplay_breath_stamina();
float gunplay_reload_progress();

// Physics, FOV & camera multipliers
float gunplay_speed_multiplier();
float gunplay_air_control_multiplier();
float gunplay_effective_fov(float base_fov, float scope_fov, bool sniper_active);
float gunplay_mouse_sens_multiplier(float base_fov, float scope_fov, bool sniper_active);
float gunplay_viewmodel_fov();
float gunplay_weapon_switch_scale();
float gunplay_crosshair_alpha();
float gunplay_crosshair_bloom(int shots);
float gunplay_ads_dot_alpha();

// Spread & recoil modifiers
float gunplay_spread_multiplier(int weapon_type);
float gunplay_recoil_multiplier(int weapon_type);
void  gunplay_consume_camera_kick(float &out_pitch, float &out_yaw, float &out_roll);
float gunplay_camera_z_offset();

// Procedural modern viewmodel transform
void gunplay_compute_viewmodel(int weapon_type, int hand_index, bool righthanded,
                               float &out_right, float &out_forward, float &out_up,
                               float &out_yaw, float &out_pitch, float &out_roll);
void gunplay_get_gltf_motion(float &out_right, float &out_forward, float &out_up,
                             float &out_yaw, float &out_pitch, float &out_roll,
                             bool right_handed = true);

// Bolt-action ("ferrolho") cycle state for bolt-action sniper/scout rifles
// out_right/forward/up: AC viewmodel translation units (+right, +forward, +up); not pre-damped by ADS
// out_yaw/pitch/roll: eye-space rotation in degrees (+yaw left, +pitch up, -roll cant right-side-up); not pre-damped by ADS
// out_bolt_pull: rearward bolt travel in glTF meters [0.0 .. 0.058] along +Z
// out_bolt_lift_deg: bolt handle lift rotation in degrees [0.0 .. 62.0] around +Z (+X -> +Y)
bool  gunplay_is_bolt_cycling();
float gunplay_bolt_cycle_progress();
float gunplay_bolt_hand_weight();
void  gunplay_get_bolt_motion(float &out_right, float &out_forward, float &out_up,
                              float &out_yaw, float &out_pitch, float &out_roll,
                              float &out_bolt_pull, float &out_bolt_lift_deg);

// Visual hitmarker state for HUD
bool gunplay_get_hitmarker(float &out_alpha, float &out_scale, bool &out_headshot, bool &out_kill);

// Live ImGui tuning accessors
GunplayWeaponSpec &gunplay_get_spec(int weapon_type);
void gunplay_apply_preset(int preset_id); // 0 = Tactical Balanced, 1 = Competitive Crisp, 2 = Stock AC
