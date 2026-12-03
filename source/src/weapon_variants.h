#pragma once

class playerent;

struct WeaponVariantSpec
{
    const char *id;
    const char *title;
    const char *short_label;
    const char *role;
    const char *trait;
    const char *model_dir;
    unsigned char swatch_rgb[3];

    int   damage;
    int   attackdelay;
    int   reloadtime;
    int   magsize;
    int   start_ammo;
    int   max_ammo;
    int   add_ammo;
    int   piercing;
    int   spread;
    float recoil;
    float hs_mult;

    float ads_fov_scale;   // <= 0 keeps GunplayWeaponSpec default
    float ads_speed_mult;
    float move_speed_mult;
    float vm_kick_mult;
    float cam_kick_mult;

    bool  isauto;
    bool  is_slug;
    bool  is_iron_bolt;
    bool  is_semi_sniper;
    bool  is_impact_nade;

    float melee_range;
    float blast_radius;
    int   fuse_ms;
};

bool weapon_variants_allowed();
int  weapon_variant_get(int gun);
void weapon_variant_set(int gun, int variant_idx, bool apply_live = true);
void weapon_variants_reapply_live();

const WeaponVariantSpec &weapon_variant_spec(int gun, int variant_idx);
const WeaponVariantSpec *weapon_variant_active_spec(const playerent *owner, int gun);

const char *weapon_variant_title(const playerent *owner, int gun);
const char *weapon_variant_short_label(const playerent *owner, int gun);
const char *weapon_variant_model_dir(const playerent *owner, int gun);

int   weapon_variant_damage(const playerent *owner, int gun);
int   weapon_variant_delay(const playerent *owner, int gun);
int   weapon_variant_reload(const playerent *owner, int gun);
int   weapon_variant_magsize(const playerent *owner, int gun);
int   weapon_variant_spread(const playerent *owner, int gun);
float weapon_variant_recoil(const playerent *owner, int gun);
bool  weapon_variant_isauto(const playerent *owner, int gun);
float weapon_variant_hs_mult(const playerent *owner, int gun);

bool  weapon_variant_is_slug(const playerent *owner, int gun);
bool  weapon_variant_is_iron_bolt(const playerent *owner, int gun);
bool  weapon_variant_is_semi_sniper(const playerent *owner, int gun);
bool  weapon_variant_is_bolt_action(const playerent *owner, int gun);
bool  weapon_variant_is_impact_nade(const playerent *owner, int gun);

float weapon_variant_melee_range(const playerent *owner, int gun);
float weapon_variant_blast_radius(const playerent *owner, int gun);
int   weapon_variant_fuse_ms(const playerent *owner, int gun);

float weapon_variant_ads_fov_scale(const playerent *owner, int gun, float fallback_scale);
float weapon_variant_ads_speed_mult(const playerent *owner, int gun);
float weapon_variant_move_speed_mult(const playerent *owner, int gun);
float weapon_variant_vm_kick_mult(const playerent *owner, int gun);
float weapon_variant_cam_kick_mult(const playerent *owner, int gun);

void  weapon_variants_apply_spawn(playerent *d, int gamemode);
int   weapon_variant_effective_piercing(int gun);
int   weapon_variant_effective_magsize(int gun);
int   weapon_variant_ammo_add(int gun);
int   weapon_variant_ammo_max(int gun);
void  weapon_variants_preload_models();
