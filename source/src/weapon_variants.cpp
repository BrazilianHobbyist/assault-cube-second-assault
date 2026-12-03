#include "cube.h"
#include "weapon_variants.h"
#include "gunplay.h"
#include "bot/bot.h"

VARP(weaponrebalance, 0, 1, 1);

VARP(weapvar_knife,   0, 0, 1);
VARP(weapvar_pistol,  0, 0, 1);
VARP(weapvar_carbine, 0, 0, 1);
VARP(weapvar_shotgun, 0, 0, 1);
VARP(weapvar_subgun,  0, 0, 1);
VARP(weapvar_sniper,  0, 0, 1);
VARP(weapvar_assault, 0, 0, 1);
VARP(weapvar_grenade, 0, 0, 1);
VARP(weapvar_akimbo,  0, 0, 1);

static int *variant_cvar_ptr(int gun)
{
    switch(gun)
    {
        case GUN_KNIFE:   return &weapvar_knife;
        case GUN_PISTOL:  return &weapvar_pistol;
        case GUN_CARBINE: return &weapvar_carbine;
        case GUN_SHOTGUN: return &weapvar_shotgun;
        case GUN_SUBGUN:  return &weapvar_subgun;
        case GUN_SNIPER:  return &weapvar_sniper;
        case GUN_ASSAULT: return &weapvar_assault;
        case GUN_GRENADE: return &weapvar_grenade;
        case GUN_AKIMBO:  return &weapvar_akimbo;
        default:          return nullptr;
    }
}

// Indexed by [gun][variant_idx] where 0 = Rebalanced Standard, 1 = Recolored Variant
static const WeaponVariantSpec g_variant_specs[NUMGUNS][2] =
{
    // 0: GUN_KNIFE
    {
        {
            "knife_std", "K-7 Combat Knife", "KNIFE",
            "Balanced Tactical Melee", "Fast slash, light sprint weight",
            "knife", { 165, 174, 184 },
            60, 420, 0, 1, 1, 1, 1, 100, 1, 1.0f, 1.0f,
            0.0f, 1.00f, 1.04f, 1.00f, 1.00f,
            false, false, false, false, false,
            3.4f, 0.0f, 0
        },
        {
            "knife_tanto", "K-7 Titan Tanto", "TANTO",
            "Bead-Blasted Titanium Tanto", "Extended reach + rapid combo swing + 7% sprint",
            "knife_tanto", { 96, 112, 128 },
            55, 320, 0, 1, 1, 1, 1, 100, 1, 1.0f, 1.0f,
            0.0f, 1.00f, 1.07f, 0.90f, 0.90f,
            false, false, false, false, false,
            4.2f, 0.0f, 0
        }
    },
    // 1: GUN_PISTOL
    {
        {
            "pistol_std", "MK-77 Sidearm", "PISTOL",
            "Crisp Backup Semi-Auto", "Tighter ADS spread, 12-rd mag, fast reload",
            "pistol", { 120, 128, 138 },
            22, 145, 1250, 12, 60, 84, 24, 0, 28, 10.0f, 1.75f,
            0.0f, 1.05f, 1.02f, 1.00f, 1.00f,
            false, false, false, false, false,
            0.0f, 0.0f, 0
        },
        {
            "pistol_magnum", "MK-50 Silverback Magnum", "MAGNUM",
            "Brushed-Steel Heavy Hand Cannon", "High-caliber 48 dmg, AP penetration, heavy kick",
            "pistol_magnum", { 196, 206, 218 },
            48, 310, 1550, 7, 35, 49, 14, 45, 18, 38.0f, 1.75f,
            0.76f, 0.96f, 1.00f, 1.55f, 1.65f,
            false, false, false, false, false,
            0.0f, 0.0f, 0
        }
    },
    // 2: GUN_CARBINE
    {
        {
            "carbine_std", "TMP-M&A Carbine", "CARBINE",
            "Snappy Semi-Auto Marksman", "Consistent 2-tap chest, armor-piercing 5.56",
            "carbine", { 132, 136, 140 },
            58, 560, 1650, 10, 40, 60, 10, 45, 8, 45.0f, 1.75f,
            0.0f, 1.04f, 1.00f, 1.00f, 1.00f,
            false, false, false, false, false,
            0.0f, 0.0f, 0
        },
        {
            "carbine_bolt", "M40-OD Scout Bolt-Action", "BOLT",
            "Olive-Drab Unscoped Bolt Rifle", "92 dmg body, 1-shot HS, tight iron zoom, bolt cycle",
            "carbine_bolt", { 90, 106, 72 },
            92, 1180, 2100, 5, 25, 35, 10, 65, 3, 76.0f, 1.75f,
            0.56f, 0.92f, 0.98f, 1.45f, 1.50f,
            false, false, true, false, false,
            0.0f, 0.0f, 0
        }
    },
    // 3: GUN_SHOTGUN
    {
        {
            "shotgun_std", "V-19 Combat Shotgun", "SHOTGUN",
            "63-Ray Buckshot Breacher", "Snappier pump & reload for tight CQB clears",
            "shotgun", { 138, 134, 128 },
            1, 780, 2100, 7, 28, 35, 7, 0, 1, 35.0f, 1.0f,
            0.0f, 1.04f, 1.00f, 1.00f, 1.00f,
            false, false, false, false, false,
            0.0f, 0.0f, 0
        },
        {
            "shotgun_slug", "V-19S Nightfall Slug", "SLUG",
            "Obsidian Matte 12ga Solid Slug", "Single heavy slug, 88 dmg mid-range, 1.75x HS",
            "shotgun_slug", { 44, 48, 56 },
            88, 860, 1950, 6, 24, 36, 6, 40, 8, 52.0f, 1.75f,
            0.70f, 1.05f, 1.00f, 1.30f, 1.35f,
            false, true, false, false, false,
            0.0f, 0.0f, 0
        }
    },
    // 4: GUN_SUBGUN
    {
        {
            "subgun_std", "A-ARD/10 SMG", "SMG",
            "Mobile CQB Submachine Gun", "18 dmg punchy 800 RPM, low bloom, fast handling",
            "subgun", { 130, 138, 146 },
            18, 75, 1500, 30, 120, 180, 30, 0, 34, 12.0f, 1.65f,
            0.0f, 1.06f, 1.03f, 1.00f, 1.00f,
            true, false, false, false, false,
            0.0f, 0.0f, 0
        },
        {
            "subgun_crimson", "A-ARD/9X Viper PDW", "VIPER",
            "Brushed Titanium & Tungsten PDW", "968 RPM shredder, 36-rd ext mag, laser recoil",
            "subgun_crimson", { 126, 134, 144 },
            14, 62, 1300, 36, 144, 216, 36, 0, 30, 10.0f, 1.60f,
            0.0f, 1.18f, 1.06f, 0.78f, 0.78f,
            true, false, false, false, false,
            0.0f, 0.0f, 0
        }
    },
    // 5: GUN_SNIPER
    {
        {
            "sniper_std", "AD-81 Sniper", "SNIPER",
            "Heavy Bolt-Action Scope Rifle", "Crisper 1.32s bolt & 1.85s reload, lethal quickscope",
            "sniper", { 118, 126, 136 },
            86, 1320, 1850, 5, 20, 25, 5, 35, 42, 78.0f, 3.00f,
            0.0f, 1.08f, 0.98f, 1.00f, 1.00f,
            false, false, false, false, false,
            0.0f, 0.0f, 0
        },
        {
            "sniper_dmr", "AD-81M Ghost DMR", "GHOST-DMR",
            "Urban Tactical Grey Recon", "Rapid 420ms follow-up shots, 10-rd mag, 1-shot HS",
            "sniper_dmr", { 138, 142, 148 },
            56, 420, 1650, 10, 40, 60, 10, 40, 30, 42.0f, 2.20f,
            0.0f, 1.20f, 1.01f, 0.55f, 0.55f,
            false, false, false, true, false,
            0.0f, 0.0f, 0
        }
    },
    // 6: GUN_ASSAULT
    {
        {
            "assault_std", "MTP-57 Assault", "AR",
            "All-Range Balanced Rifle", "25 dmg 570 RPM, 24-rd mag, versatile 4-shot kill",
            "assault", { 132, 136, 140 },
            25, 105, 1850, 24, 96, 144, 24, 0, 16, 24.0f, 1.75f,
            0.0f, 1.05f, 1.00f, 1.00f, 1.00f,
            true, false, false, false, false,
            0.0f, 0.0f, 0
        },
        {
            "assault_tan", "MTP-57D Spec-Ops FDE", "FDE-AR",
            "Coyote Tan Low-Recoil Carbine", "650 RPM beam, 30-rd STANAG, fast 1.55s reload & ADS",
            "assault_tan", { 158, 140, 110 },
            22, 92, 1550, 30, 120, 180, 30, 0, 11, 17.0f, 1.70f,
            0.0f, 1.22f, 1.04f, 0.72f, 0.72f,
            true, false, false, false, false,
            0.0f, 0.0f, 0
        }
    },
    // 7: GUN_GRENADE
    {
        {
            "grenade_std", "M67 Frag Grenade", "FRAG",
            "Classic Timed High-Explosive", "1.9s cookable fuse, 10u blast radius, 200 peak dmg",
            "grenade", { 108, 124, 92 },
            200, 600, 1000, 1, 0, 3, 1, 0, 1, 1.0f, 1.0f,
            0.0f, 1.00f, 1.02f, 1.00f, 1.00f,
            false, false, false, false, false,
            0.0f, 10.0f, 1900
        },
        {
            "grenade_impact", "M84 Stinger Impact", "IMPACT",
            "Ochre-Band Contact Detonator", "Explodes on first impact (after 140ms arm), 8.5u blast",
            "grenade_impact", { 178, 108, 48 },
            165, 520, 1000, 1, 0, 3, 1, 0, 1, 1.0f, 1.0f,
            0.0f, 1.05f, 1.03f, 0.90f, 0.90f,
            false, false, false, false, true,
            0.0f, 8.5f, 2600
        }
    },
    // 8: GUN_AKIMBO
    {
        {
            "akimbo_std", "Dual MK-77 Akimbo", "AKIMBO",
            "Balanced Dual Sidearms", "24-rd total, crisp 75ms alternating fire",
            "pistol", { 120, 128, 138 },
            20, 75, 1350, 24, 96, 144, 24, 0, 36, 14.0f, 1.65f,
            0.0f, 1.04f, 1.03f, 1.00f, 1.00f,
            true, false, false, false, false,
            0.0f, 0.0f, 0
        },
        {
            "pistol_gold", "Dual Burnt-Bronze MP", "BRONZE-MP",
            "Burnt-Bronze Cerakote Machine Pistols", "Bullet-hose >1000 RPM, 32-rd twin mags, wide spray",
            "pistol_gold", { 142, 108, 72 },
            15, 58, 1500, 32, 128, 192, 32, 0, 52, 13.0f, 1.55f,
            0.0f, 1.00f, 1.04f, 0.92f, 0.92f,
            true, false, false, false, false,
            0.0f, 0.0f, 0
        }
    }
};

bool weapon_variants_allowed()
{
    return !m_mp(gamemode) || !multiplayer(NULL);
}

int weapon_variant_get(int gun)
{
    if(!valid_weapon(gun) || !weapon_variants_allowed()) return 0;
    int *cv = variant_cvar_ptr(gun);
    return (cv && *cv != 0) ? 1 : 0;
}

const WeaponVariantSpec &weapon_variant_spec(int gun, int variant_idx)
{
    int g = valid_weapon(gun) ? gun : GUN_ASSAULT;
    int v = (variant_idx == 1) ? 1 : 0;
    return g_variant_specs[g][v];
}

const WeaponVariantSpec *weapon_variant_active_spec(const playerent *owner, int gun)
{
    if(!valid_weapon(gun) || !weapon_variants_allowed()) return nullptr;
    if(owner == player1)
    {
        int var = weapon_variant_get(gun);
        if(var == 0 && !weaponrebalance) return nullptr;
        return &g_variant_specs[gun][var];
    }
    // Offline bots & remote projections share the rebalanced baseline or per-bot variant diversity
    if(weaponrebalance)
    {
        if(owner && owner->type == ENT_BOT)
        {
            const botent *be = (const botent *)owner;
            if(be->pBot) return &g_variant_specs[gun][be->pBot->m_iBotVariant ? 1 : 0];
        }
        return &g_variant_specs[gun][0];
    }
    return nullptr;
}

static void apply_player1_live_gun(int gun)
{
    if(!weapon_variants_allowed() || !player1 || !valid_weapon(gun) || !player1->weapons[gun]) return;
    weapon *w = player1->weapons[gun];
    w->reloading = 0;
    w->gunwait = 0;

    if(gun == GUN_KNIFE)
    {
        w->mag = 1;
        w->ammo = 1;
        return;
    }
    if(gun == GUN_GRENADE)
    {
        int maxn = weapon_variant_ammo_max(GUN_GRENADE);
        w->mag = clamp(w->mag, 0, maxn);
        if(w->mag == 0 && m_lms) w->mag = 1;
        return;
    }

    const WeaponVariantSpec *sp = weapon_variant_active_spec(player1, gun);
    int target_mag = sp ? sp->magsize : guns[gun].magsize;
    int target_start = sp ? sp->start_ammo : ammostats[gun].start;
    w->mag = target_mag;
    w->ammo = max(0, target_start - target_mag);
}

void weapon_variants_reapply_live()
{
    if(!weapon_variants_allowed() || !player1) return;
    loopi(NUMGUNS)
    {
        if(player1->weapons[i]) apply_player1_live_gun(i);
    }
}

void weapon_variant_set(int gun, int variant_idx, bool apply_live)
{
    if(!valid_weapon(gun)) return;
    int *cv = variant_cvar_ptr(gun);
    if(!cv) return;
    *cv = (variant_idx != 0) ? 1 : 0;
    if(apply_live) apply_player1_live_gun(gun);
}

const char *weapon_variant_title(const playerent *owner, int gun)
{
    if(!valid_weapon(gun)) return "";
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->title : guns[gun].title;
}

const char *weapon_variant_short_label(const playerent *owner, int gun)
{
    if(const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun))
        return sp->short_label;
    switch(gun)
    {
        case GUN_KNIFE:   return "KNIFE";
        case GUN_PISTOL:  return "PISTOL";
        case GUN_CARBINE: return "CARBINE";
        case GUN_SHOTGUN: return "SHOTGUN";
        case GUN_SUBGUN:  return "SMG";
        case GUN_SNIPER:  return "SNIPER";
        case GUN_ASSAULT: return "AR";
        case GUN_GRENADE: return "FRAG";
        case GUN_AKIMBO:  return "AKIMBO";
        default:          return "KILL";
    }
}

const char *weapon_variant_model_dir(const playerent *owner, int gun)
{
    if(!valid_weapon(gun)) return guns[GUN_ASSAULT].modelname;
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->model_dir : guns[gun].modelname;
}

int weapon_variant_damage(const playerent *owner, int gun)
{
    if(!valid_weapon(gun)) return 0;
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->damage : guns[gun].damage;
}

int weapon_variant_delay(const playerent *owner, int gun)
{
    if(!valid_weapon(gun)) return 100;
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->attackdelay : guns[gun].attackdelay;
}

int weapon_variant_reload(const playerent *owner, int gun)
{
    if(!valid_weapon(gun)) return 1000;
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->reloadtime : guns[gun].reloadtime;
}

int weapon_variant_magsize(const playerent *owner, int gun)
{
    if(!valid_weapon(gun)) return 1;
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->magsize : guns[gun].magsize;
}

int weapon_variant_spread(const playerent *owner, int gun)
{
    if(!valid_weapon(gun)) return 1;
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->spread : guns[gun].spread;
}

float weapon_variant_recoil(const playerent *owner, int gun)
{
    if(!valid_weapon(gun)) return 1.0f;
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->recoil : float(guns[gun].recoil);
}

bool weapon_variant_isauto(const playerent *owner, int gun)
{
    if(!valid_weapon(gun)) return false;
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->isauto : guns[gun].isauto;
}

float weapon_variant_hs_mult(const playerent *owner, int gun)
{
    if(!valid_weapon(gun)) return 1.0f;
    if(const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun))
        return sp->hs_mult;
    return (gun == GUN_SNIPER) ? 3.0f : 1.75f;
}

bool weapon_variant_is_slug(const playerent *owner, int gun)
{
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->is_slug : false;
}

bool weapon_variant_is_iron_bolt(const playerent *owner, int gun)
{
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->is_iron_bolt : false;
}

bool weapon_variant_is_semi_sniper(const playerent *owner, int gun)
{
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->is_semi_sniper : false;
}

bool weapon_variant_is_bolt_action(const playerent *owner, int gun)
{
    if(!valid_weapon(gun)) return false;
    if(gun == GUN_SNIPER) return !weapon_variant_is_semi_sniper(owner, gun);
    if(gun == GUN_CARBINE) return weapon_variant_is_iron_bolt(owner, gun);
    return false;
}

bool weapon_variant_is_impact_nade(const playerent *owner, int gun)
{
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->is_impact_nade : false;
}

float weapon_variant_melee_range(const playerent *owner, int gun)
{
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return (sp && sp->melee_range > 0.1f) ? sp->melee_range : 3.0f;
}

float weapon_variant_blast_radius(const playerent *owner, int gun)
{
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return (sp && sp->blast_radius > 0.1f) ? sp->blast_radius : float(EXPDAMRAD);
}

int weapon_variant_fuse_ms(const playerent *owner, int gun)
{
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return (sp && sp->fuse_ms > 0) ? sp->fuse_ms : 2000;
}

float weapon_variant_ads_fov_scale(const playerent *owner, int gun, float fallback_scale)
{
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return (sp && sp->ads_fov_scale > 0.05f) ? sp->ads_fov_scale : fallback_scale;
}

float weapon_variant_ads_speed_mult(const playerent *owner, int gun)
{
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->ads_speed_mult : 1.0f;
}

float weapon_variant_move_speed_mult(const playerent *owner, int gun)
{
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->move_speed_mult : 1.0f;
}

float weapon_variant_vm_kick_mult(const playerent *owner, int gun)
{
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->vm_kick_mult : 1.0f;
}

float weapon_variant_cam_kick_mult(const playerent *owner, int gun)
{
    const WeaponVariantSpec *sp = weapon_variant_active_spec(owner, gun);
    return sp ? sp->cam_kick_mult : 1.0f;
}

void weapon_variants_apply_spawn(playerent *d, int gm)
{
    if(!d || (m_mp(gm) && multiplayer(NULL))) return;
    if(!m_nopistol)
    {
        if(const WeaponVariantSpec *sp = weapon_variant_active_spec(d, GUN_PISTOL))
        {
            d->mag[GUN_PISTOL] = sp->magsize;
            d->ammo[GUN_PISTOL] = max(0, sp->start_ammo - sp->magsize);
        }
    }
    if(!m_noprimary && valid_weapon(d->primary))
    {
        if(const WeaponVariantSpec *sp = weapon_variant_active_spec(d, d->primary))
        {
            d->mag[d->primary] = sp->magsize;
            d->ammo[d->primary] = max(0, sp->start_ammo - sp->magsize);
        }
    }
}

int weapon_variant_effective_piercing(int gun)
{
    if(!valid_weapon(gun)) return 0;
    const WeaponVariantSpec *sp = weapon_variant_active_spec(player1, gun);
    return sp ? sp->piercing : guns[gun].piercing;
}

int weapon_variant_effective_magsize(int gun)
{
    return weapon_variant_magsize(player1, gun);
}

int weapon_variant_ammo_add(int gun)
{
    if(!valid_weapon(gun)) return 0;
    const WeaponVariantSpec *sp = weapon_variant_active_spec(player1, gun);
    return sp ? sp->add_ammo : ammostats[gun].add;
}

int weapon_variant_ammo_max(int gun)
{
    if(!valid_weapon(gun)) return 0;
    const WeaponVariantSpec *sp = weapon_variant_active_spec(player1, gun);
    return sp ? sp->max_ammo : ammostats[gun].max;
}

void weapon_variants_preload_models()
{
    loopi(NUMGUNS)
    {
        const char *mdir = g_variant_specs[i][1].model_dir;
        if(mdir && *mdir && strcmp(mdir, guns[i].modelname))
        {
            defformatstring(path)("weapons/%s", mdir);
            loadmodel(path);
        }
    }
}

static int parse_gun_arg(const char *s)
{
    if(!s || !*s) return -1;
    if(isdigit((unsigned char)s[0]))
    {
        int idx = atoi(s);
        return valid_weapon(idx) ? idx : -1;
    }
    return getlistindex(s, gunnames, true, -1);
}

COMMANDF(weapvar, "si", (char *gun_arg, int *val)
{
    int g = parse_gun_arg(gun_arg);
    if(!valid_weapon(g)) { conoutf("unknown weapon: %s", gun_arg); return; }
    weapon_variant_set(g, *val != 0 ? 1 : 0, true);
});

COMMANDF(weapvar_all, "i", (int *val)
{
    int v = (*val != 0) ? 1 : 0;
    loopi(NUMGUNS) weapon_variant_set(i, v, true);
});

COMMANDF(armory_equip, "si", (char *gun_arg, int *val)
{
    int g = parse_gun_arg(gun_arg);
    if(!valid_weapon(g)) { conoutf("unknown weapon: %s", gun_arg); return; }
    weapon_variant_set(g, *val != 0 ? 1 : 0, true);
    if(weapon_variants_allowed() && player1 && player1->state == CS_ALIVE)
    {
        if(player1->weaponsel && player1->weaponsel->type != g) player1->weaponsel->ondeselecting();
        if(g == GUN_CARBINE || g == GUN_SHOTGUN || g == GUN_SUBGUN || g == GUN_SNIPER || g == GUN_ASSAULT)
        {
            player1->setprimary(g);
            player1->setnextprimary(g);
        }
        gunplay_on_weapon_change(g);
        player1->selectweapon(g, false);
        player1->weaponchanging = 0;
    }
});
