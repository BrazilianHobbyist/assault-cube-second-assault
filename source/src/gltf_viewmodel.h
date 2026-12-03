#pragma once

struct GltfViewmodelState
{
    int   weapon_type;
    int   variant_index;
    const char *variant_model_dir;
    bool  right_handed;
    bool  reloading;
    float reload_progress;    // [0..1]
    bool  weapon_changing;
    float equip_progress;     // [0..1]
    bool  inspecting;
    float inspect_progress;   // [0..1]
    float ads_alpha;          // [0..1]
    float sprint_alpha;       // [0..1]
    float slide_alpha;        // [0..1]
    float fire_age_sec;       // seconds since last shot (or large value if idle)
    bool  muzzle_flash;
    float aspect;
    float viewmodel_fov;
    float sway_right;
    float sway_up;
    float sway_forward;
    float proc_yaw;
    float proc_pitch;
    float proc_roll;
    float sector_r;
    float sector_g;
    float sector_b;
    float dt_seconds;

    // Multi-stage grenade & melee state
    int   grenade_state = 0;           // 0=idle, 1=cook(GST_INHAND), 2=throw(GST_THROWING), 3=redraw
    float grenade_stage_sec = 0.0f;    // elapsed seconds in current cook/throw stage
    float grenade_redraw_progress = 0.0f; // [0..1]
    float grenade_fuse_frac = 0.0f;    // [0..1] fuse burned while cooking
    bool  melee_active = false;
    bool  melee_is_quick = false;
    float melee_progress = 0.0f;       // [0..1]
};

void gltf_viewmodel_preload();
void gltf_viewmodel_shutdown();

// Returns true if weapon_type has an active glTF rig and was rendered; false to fall back to MD3.
bool gltf_viewmodel_has(int weapon_type);
bool gltf_viewmodel_render(const GltfViewmodelState &state);

const char *gltf_viewmodel_active_clip_name();
int gltf_viewmodel_triangle_count(int weapon_type);
int gltf_viewmodel_joint_count(int weapon_type);
bool gltf_viewmodel_has_pbr_maps(int weapon_type);
