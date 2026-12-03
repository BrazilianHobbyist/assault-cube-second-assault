#include <algorithm>
#include <cmath>

#include <glad/glad.h>

#include "cube.h"
#include "gunplay.h"
#include "postfx.h"

static bool g_fbo_dirty = false;
static void invalidate_postfx_fbo() { g_fbo_dirty = true; }

VARP(postfx, 0, 1, 1);
VARP(postfx_fxaa, 0, 1, 1);
VARP(postfx_filmtweaks, 0, 1, 1);
VARP(postfx_reactive, 0, 1, 1);
VARFP(postfx_preset, 0, 0, 3, postfx_apply_preset(postfx_preset));

VARFP(postfx_hdr, 0, 1, 1, invalidate_postfx_fbo());
VARP(postfx_ssao, 0, 1, 1);
FVARP(postfx_ssao_strength, 0.0f, 0.55f, 1.5f);
FVARP(postfx_ssao_radius, 0.5f, 2.4f, 8.0f);
VARP(postfx_bloom, 0, 1, 1);
FVARP(postfx_bloom_threshold, 0.5f, 1.05f, 3.0f);
FVARP(postfx_bloom_intensity, 0.0f, 0.30f, 1.5f);
VARP(postfx_atmo, 0, 1, 1);
FVARP(postfx_atmo_density, 0.0f, 0.35f, 1.5f);
VARP(postfx_ads_dof, 0, 1, 1);
FVARP(postfx_ads_dof_strength, 0.0f, 0.42f, 1.0f);

FVARP(postfx_sharpen, 0.0f, 0.42f, 1.5f);
FVARP(postfx_contrast, 0.6f, 1.12f, 1.6f);
FVARP(postfx_brightness, -0.25f, 0.02f, 0.25f);
FVARP(postfx_saturation, 0.0f, 0.94f, 1.8f);
FVARP(postfx_filmic, 0.0f, 0.35f, 1.0f);
FVARP(postfx_vignette, 0.0f, 0.16f, 0.8f);
FVARP(postfx_motion, 0.0f, 0.22f, 1.0f);

FVARP(postfx_dark_r, 0.5f, 0.92f, 1.5f);
FVARP(postfx_dark_g, 0.5f, 0.96f, 1.5f);
FVARP(postfx_dark_b, 0.5f, 1.05f, 1.5f);
FVARP(postfx_light_r, 0.5f, 1.04f, 1.5f);
FVARP(postfx_light_g, 0.5f, 1.00f, 1.5f);
FVARP(postfx_light_b, 0.5f, 0.94f, 1.5f);

namespace
{
    constexpr int kBloomMips = 4;

    bool g_init_attempted = false;
    bool g_supported = false;

    GLuint g_vao = 0;

    // Scene FBO (HDR RGBA16F + Depth24Stencil8 texture)
    GLuint g_fbo = 0;
    GLuint g_color_tex = 0;
    GLuint g_depth_tex = 0;
    int    g_fbo_w = 0;
    int    g_fbo_h = 0;
    bool   g_is_hdr = false;
    bool   g_fbo_hdr_req = true;
    bool   g_active_this_frame = false;

    // Half-res SSAO ping-pong (GL_R8)
    GLuint g_ssao_fbo[2] = {};
    GLuint g_ssao_tex[2] = {};
    int    g_ssao_w = 0;
    int    g_ssao_h = 0;

    // Dual Kawase HDR Bloom pyramid (w/2 .. w/16)
    GLuint g_bloom_fbo[kBloomMips] = {};
    GLuint g_bloom_tex[kBloomMips] = {};
    int    g_bloom_w[kBloomMips] = {};
    int    g_bloom_h[kBloomMips] = {};

    // Programs
    GLuint g_ssao_prog = 0;
    GLuint g_ssao_blur_prog = 0;
    GLuint g_bloom_prefilter_prog = 0;
    GLuint g_bloom_down_prog = 0;
    GLuint g_bloom_up_prog = 0;
    GLuint g_program = 0;

    // Uniform locations: SSAO
    GLint u_ssao_depth_tex = -1;
    GLint u_ssao_params = -1;      // x=near, y=far, z=fog_dist, w=radius
    GLint u_ssao_inv_res = -1;     // xy=1/ssao_wh

    // Uniform locations: SSAO Bilateral Blur
    GLint u_blur_ssao_tex = -1;
    GLint u_blur_depth_tex = -1;
    GLint u_blur_dir_planes = -1;  // xy=dir*inv_ssao_res, z=near, w=far

    // Uniform locations: Bloom
    GLint u_bp_scene_tex = -1;
    GLint u_bp_inv_src = -1;
    GLint u_bp_thresh = -1;

    GLint u_bd_tex = -1;
    GLint u_bd_halfpixel = -1;

    GLint u_bu_tex = -1;
    GLint u_bu_halfpixel = -1;
    GLint u_bu_weight = -1;

    // Uniform locations: Final Compose
    GLint u_scene_tex = -1;
    GLint u_depth_tex = -1;
    GLint u_ssao_tex = -1;
    GLint u_bloom_tex = -1;
    GLint u_inv_res = -1;
    GLint u_fxaa_sharpen = -1;     // x: fxaa (0/1), y: sharpen, z: filmtweaks (0/1), w: reactive (0/1)
    GLint u_grade = -1;            // x: contrast, y: brightness, z: saturation, w: filmic
    GLint u_dark_tint = -1;
    GLint u_light_tint = -1;
    GLint u_vignette_motion = -1;  // x: base vignette, y: ads, z: speed, w: motion scale
    GLint u_damage_state = -1;     // x: low_hp, y: damage_pulse, z: time, w: underwater
    GLint u_depth_params = -1;     // x: near, y: far, z: fog_dist, w: hdr_active
    GLint u_fx_strength = -1;      // x: ssao_strength, y: bloom_intensity, z: atmo_density, w: ads_dof_strength
    GLint u_fog_color = -1;        // rgb: world fog color
    GLint u_dmg_dir = -1;          // xy: screen dir toward attacker (+y up), z: directional flash strength
    GLint u_scope_state = -1;      // x: sniper scope alpha (0..1), y: viewport aspect (w/h)

    vec  g_dmg_attacker_pos(0, 0, 0);
    int  g_dmg_start_ms = 0;
    int  g_dmg_end_ms = 0;
    bool g_dmg_has_dir = false;

    const char *kVertexShader = R"GLSL(#version 330 core
out vec2 v_uv;
void main()
{
    vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,
                    (gl_VertexID == 2) ? 3.0 : -1.0);
    v_uv = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}
)GLSL";

    const char *kSsaoFragmentShader = R"GLSL(#version 330 core
in vec2 v_uv;
out float frag_ao;

uniform sampler2D u_depth_tex;
uniform vec4 u_ssao_params; // x=near, y=far, z=fog_dist, w=radius
uniform vec2 u_ssao_inv_res;

float linearize_depth(float d)
{
    float n = u_ssao_params.x;
    float f = u_ssao_params.y;
    return (n * f) / max(f - d * (f - n), 1e-4);
}

const vec2 kDirs4[4] = vec2[4](
    vec2( 0.9239,  0.3827),
    vec2(-0.3827,  0.9239),
    vec2( 0.5556, -0.8315),
    vec2(-0.8315, -0.5556)
);

void main()
{
    float d0 = texture(u_depth_tex, v_uv).r;
    float z0 = linearize_depth(d0);

    // Mask out viewmodel depth range (0.0..0.08) and skybox without hard near cutoff
    if(d0 <= 0.085 || d0 >= 0.9995 || z0 > u_ssao_params.z * 1.15)
    {
        frag_ao = 1.0;
        return;
    }

    float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float ang = ign * 6.2831853;
    float cs = cos(ang);
    float sn = sin(ang);
    mat2 rot = mat2(cs, -sn, sn, cs);

    float world_rad = u_ssao_params.w;
    float uv_rad = clamp(world_rad / max(z0, 2.0) * 0.032, 0.003, 0.022);
    float bias = 0.025 * z0 + 0.04;
    float max_range = max(2.2, world_rad * 2.2);

    float occ = 0.0;
    float valid = 0.0;
    for(int i = 0; i < 4; i++)
    {
        vec2 off = (rot * kDirs4[i]) * uv_rad * (0.45 + 0.55 * (float(i + 1) / 4.0));
        vec2 suv1 = clamp(v_uv + off, vec2(0.001), vec2(0.999));
        vec2 suv2 = clamp(v_uv - off, vec2(0.001), vec2(0.999));
        float d1 = texture(u_depth_tex, suv1).r;
        float d2 = texture(u_depth_tex, suv2).r;
        if(d1 <= 0.085 || d2 <= 0.085 || d1 >= 0.9995 || d2 >= 0.9995) continue;

        float z1 = linearize_depth(d1);
        float z2 = linearize_depth(d2);
        if(max(abs(z0 - z1), abs(z0 - z2)) > max_range) continue;

        // Paired opposite-sample depth concavity: flat oblique walls have z_mid == z0 (zero self-occlusion)
        float z_mid = 0.5 * (z1 + z2);
        float dz = z0 - z_mid;
        if(dz > bias)
            occ += smoothstep(bias, bias + max_range * 0.55, dz);
        valid += 1.0;
    }

    float near_fade = smoothstep(0.95, 2.2, z0);
    float ao = (valid > 0.5) ? (1.0 - (occ / valid)) : 1.0;
    frag_ao = clamp(mix(1.0, ao, near_fade), 0.0, 1.0);
}
)GLSL";

    const char *kSsaoBlurFragmentShader = R"GLSL(#version 330 core
in vec2 v_uv;
out float frag_ao;

uniform sampler2D u_ssao_tex;
uniform sampler2D u_depth_tex;
uniform vec4 u_dir_planes; // xy=step uv, z=near, w=far

float linearize_depth(float d)
{
    float n = u_dir_planes.z;
    float f = u_dir_planes.w;
    return (n * f) / max(f - d * (f - n), 1e-4);
}

void main()
{
    float d0 = texture(u_depth_tex, v_uv).r;
    if(d0 <= 0.085 || d0 >= 0.9995)
    {
        frag_ao = 1.0;
        return;
    }

    float z0 = linearize_depth(d0);
    float ao_sum = texture(u_ssao_tex, v_uv).r;
    float w_sum = 1.0;
    float sigma_z = max(0.30, z0 * 0.065);

    const float kWeights[3] = float[3](0.90, 0.65, 0.38);
    for(int i = -3; i <= 3; i++)
    {
        if(i == 0) continue;
        vec2 suv = clamp(v_uv + u_dir_planes.xy * float(i), vec2(0.001), vec2(0.999));
        float ds = texture(u_depth_tex, suv).r;
        if(ds <= 0.085 || ds >= 0.9995) continue;
        float zs = linearize_depth(ds);
        float wz = exp(-abs(zs - z0) / sigma_z);
        float w = kWeights[abs(i) - 1] * wz;
        ao_sum += texture(u_ssao_tex, suv).r * w;
        w_sum += w;
    }

    frag_ao = clamp(ao_sum / max(w_sum, 1e-4), 0.0, 1.0);
}
)GLSL";

    const char *kBloomPrefilterFragmentShader = R"GLSL(#version 330 core
in vec2 v_uv;
out vec4 frag_color;

uniform sampler2D u_scene_tex;
uniform vec2 u_inv_src;
uniform float u_threshold;

void main()
{
    vec2 h = u_inv_src * 0.5;
    vec3 c0 = texture(u_scene_tex, v_uv + vec2(-h.x, -h.y)).rgb;
    vec3 c1 = texture(u_scene_tex, v_uv + vec2( h.x, -h.y)).rgb;
    vec3 c2 = texture(u_scene_tex, v_uv + vec2(-h.x,  h.y)).rgb;
    vec3 c3 = texture(u_scene_tex, v_uv + vec2( h.x,  h.y)).rgb;
    vec3 c = clamp((c0 + c1 + c2 + c3) * 0.25, vec3(0.0), vec3(8.0));

    float br = max(c.r, max(c.g, c.b));
    float knee = 0.35;
    float soft = br - u_threshold + knee;
    soft = clamp(soft, 0.0, 2.0 * knee);
    soft = (soft * soft) / (4.0 * knee + 1e-5);
    float contrib = max(soft, br - u_threshold) / max(br, 1e-4);
    frag_color = vec4(c * clamp(contrib, 0.0, 4.0), 1.0);
}
)GLSL";

    const char *kBloomDownFragmentShader = R"GLSL(#version 330 core
in vec2 v_uv;
out vec4 frag_color;

uniform sampler2D u_src_tex;
uniform vec2 u_halfpixel;

void main()
{
    vec3 sum = texture(u_src_tex, v_uv).rgb * 4.0;
    sum += texture(u_src_tex, v_uv - u_halfpixel * 2.0).rgb;
    sum += texture(u_src_tex, v_uv + u_halfpixel * 2.0).rgb;
    sum += texture(u_src_tex, v_uv + vec2( u_halfpixel.x, -u_halfpixel.y) * 2.0).rgb;
    sum += texture(u_src_tex, v_uv + vec2(-u_halfpixel.x,  u_halfpixel.y) * 2.0).rgb;
    frag_color = vec4(sum * (1.0 / 8.0), 1.0);
}
)GLSL";

    const char *kBloomUpFragmentShader = R"GLSL(#version 330 core
in vec2 v_uv;
out vec4 frag_color;

uniform sampler2D u_src_tex;
uniform vec2 u_halfpixel;
uniform float u_weight;

void main()
{
    vec3 sum = texture(u_src_tex, v_uv + vec2(-u_halfpixel.x * 2.0, 0.0)).rgb;
    sum += texture(u_src_tex, v_uv + vec2(-u_halfpixel.x,  u_halfpixel.y)).rgb * 2.0;
    sum += texture(u_src_tex, v_uv + vec2( 0.0,            u_halfpixel.y * 2.0)).rgb;
    sum += texture(u_src_tex, v_uv + vec2( u_halfpixel.x,  u_halfpixel.y)).rgb * 2.0;
    sum += texture(u_src_tex, v_uv + vec2( u_halfpixel.x * 2.0, 0.0)).rgb;
    sum += texture(u_src_tex, v_uv + vec2( u_halfpixel.x, -u_halfpixel.y)).rgb * 2.0;
    sum += texture(u_src_tex, v_uv + vec2( 0.0,           -u_halfpixel.y * 2.0)).rgb;
    sum += texture(u_src_tex, v_uv + vec2(-u_halfpixel.x, -u_halfpixel.y)).rgb * 2.0;
    frag_color = vec4(sum * (u_weight / 12.0), 1.0);
}
)GLSL";

    const char *kComposeFragmentShader = R"GLSL(#version 330 core
in vec2 v_uv;
out vec4 frag_color;

uniform sampler2D u_scene_tex;
uniform sampler2D u_depth_tex;
uniform sampler2D u_ssao_tex;
uniform sampler2D u_bloom_tex;
uniform vec2  u_inv_res;
uniform vec4  u_fxaa_sharpen;     // x=fxaa, y=sharpen, z=filmtweaks, w=reactive
uniform vec4  u_grade;            // x=contrast, y=brightness, z=saturation, w=filmic
uniform vec3  u_dark_tint;
uniform vec3  u_light_tint;
uniform vec4  u_vignette_motion;  // x=base_vig, y=ads_alpha, z=speed_alpha, w=motion_scale
uniform vec4  u_damage_state;     // x=low_hp, y=dmg_pulse, z=time, w=underwater
uniform vec4  u_depth_params;     // x=near, y=far, z=fog_dist, w=hdr_active
uniform vec4  u_fx_strength;      // x=ssao_strength, y=bloom_intensity, z=atmo_density, w=ads_dof_strength
uniform vec3  u_fog_color;
uniform vec3  u_dmg_dir;          // xy=screen UV dir toward attacker (+y up), z=directional strength
uniform vec2  u_scope_state;      // x=scope_alpha, y=aspect (w/h)

float luma(vec3 c)
{
    return dot(c, vec3(0.299, 0.587, 0.114));
}

float compressed_luma(vec3 c)
{
    float l = max(luma(c), 0.0);
    return l / (1.0 + l);
}

float linearize_depth(float d)
{
    float n = u_depth_params.x;
    float f = u_depth_params.y;
    return (n * f) / max(f - d * (f - n), 1e-4);
}

// HDR-safe FXAA 3.11 edge antialiasing
vec3 sample_fxaa(vec2 uv, vec2 rcp, out vec3 cN, out vec3 cS, out vec3 cE, out vec3 cW)
{
    vec3 cM = texture(u_scene_tex, uv).rgb;
    cN = textureOffset(u_scene_tex, uv, ivec2( 0,  1)).rgb;
    cS = textureOffset(u_scene_tex, uv, ivec2( 0, -1)).rgb;
    cE = textureOffset(u_scene_tex, uv, ivec2( 1,  0)).rgb;
    cW = textureOffset(u_scene_tex, uv, ivec2(-1,  0)).rgb;

    if(u_fxaa_sharpen.x < 0.5)
        return cM;

    float lM = compressed_luma(cM);
    float lN = compressed_luma(cN);
    float lS = compressed_luma(cS);
    float lE = compressed_luma(cE);
    float lW = compressed_luma(cW);

    float lMin = min(lM, min(min(lN, lS), min(lE, lW)));
    float lMax = max(lM, max(max(lN, lS), max(lE, lW)));
    float lRange = lMax - lMin;

    if(lRange < max(0.036, lMax * 0.11))
        return cM;

    vec3 cNW = textureOffset(u_scene_tex, uv, ivec2(-1,  1)).rgb;
    vec3 cNE = textureOffset(u_scene_tex, uv, ivec2( 1,  1)).rgb;
    vec3 cSW = textureOffset(u_scene_tex, uv, ivec2(-1, -1)).rgb;
    vec3 cSE = textureOffset(u_scene_tex, uv, ivec2( 1, -1)).rgb;

    float lNW = compressed_luma(cNW);
    float lNE = compressed_luma(cNE);
    float lSW = compressed_luma(cSW);
    float lSE = compressed_luma(cSE);

    float edgeHorz = abs((lNW + lNE) - 2.0 * lN) + 2.0 * abs((lW + lE) - 2.0 * lM) + abs((lSW + lSE) - 2.0 * lS);
    float edgeVert = abs((lNW + lSW) - 2.0 * lW) + 2.0 * abs((lN + lS) - 2.0 * lM) + abs((lNE + lSE) - 2.0 * lE);
    bool horzSpan = edgeHorz >= edgeVert;

    vec2 dir;
    dir.x = -((lNW + lNE) - (lSW + lSE));
    dir.y =  ((lNW + lSW) - (lNE + lSE));

    float dirReduce = max((lNW + lNE + lSW + lSE) * 0.03125, 0.0078125);
    float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir * rcpDirMin, vec2(-6.0), vec2(6.0)) * rcp;

    vec3 rgbA = 0.5 * (
        texture(u_scene_tex, uv + dir * (1.0 / 3.0 - 0.5)).rgb +
        texture(u_scene_tex, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 rgbB = rgbA * 0.5 + 0.25 * (
        texture(u_scene_tex, uv + dir * -0.5).rgb +
        texture(u_scene_tex, uv + dir *  0.5).rgb);

    float lB = compressed_luma(rgbB);
    vec3 aa = (lB < lMin || lB > lMax) ? rgbA : rgbB;

    float subpix = clamp(abs(0.25 * (lN + lS + lE + lW) - lM) / lRange, 0.0, 1.0);
    float blend = smoothstep(0.0, 1.0, subpix);
    float factor = blend * 0.72;
    return mix(aa, rgbA, factor * 0.35);
}

// HDR-safe Contrast-Adaptive Sharpening (CAS-inspired 5-tap)
vec3 apply_cas(vec3 c, vec3 n, vec3 s, vec3 e, vec3 w, float amount)
{
    if(amount <= 0.001) return c;
    float lc = compressed_luma(c);
    float ln = compressed_luma(n);
    float ls = compressed_luma(s);
    float le = compressed_luma(e);
    float lw = compressed_luma(w);
    float mn = min(lc, min(min(ln, ls), min(le, lw)));
    float mx = max(lc, max(max(ln, ls), max(le, lw)));
    float amp = clamp(min(mn, 1.0 - mx) / max(mx, 1e-4), 0.0, 1.0);
    float weight = -0.15 * amount * sqrt(amp);
    vec3 blurred = (n + s + e + w);
    vec3 outc = (c + blurred * weight) / (1.0 + 4.0 * weight);
    return max(outc, vec3(0.0));
}

// ACES Filmic tone mapping curve
vec3 aces_tonemap(vec3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main()
{
    vec2 centered = v_uv - 0.5;
    float dist2 = dot(centered, centered);
    float dist = sqrt(dist2);

    float depth = texture(u_depth_tex, v_uv).r;
    float z_lin = linearize_depth(depth);
    bool is_viewmodel = (depth <= 0.085);
    bool is_sky       = (depth >= 0.9995 || z_lin > u_depth_params.z * 1.15);

    vec3 cN, cS, cE, cW;
    vec3 col = sample_fxaa(v_uv, u_inv_res, cN, cS, cE, cW);

    // Subtle peripheral ADS Depth of Field on background world (never on viewmodel)
    if(u_fx_strength.w > 0.005 && u_vignette_motion.y > 0.01 && u_scope_state.x < 0.05 && !is_viewmodel)
    {
        float dof_mask = smoothstep(0.28, 0.70, dist) * u_vignette_motion.y * u_fx_strength.w;
        if(dof_mask > 0.01)
        {
            vec2 rad_uv = u_inv_res * (2.4 * dof_mask);
            const vec2 kDofOff[4] = vec2[4](
                vec2(-0.7, -0.7), vec2(0.7, -0.7), vec2(-0.7, 0.7), vec2(0.7, 0.7)
            );
            vec3 dof_acc = col;
            float dof_w = 1.0;
            for(int i = 0; i < 4; i++)
            {
                vec2 suv = clamp(v_uv + kDofOff[i] * rad_uv, vec2(0.001), vec2(0.999));
                float sd = texture(u_depth_tex, suv).r;
                if(sd > 0.085)
                {
                    dof_acc += texture(u_scene_tex, suv).rgb;
                    dof_w += 1.0;
                }
            }
            col = mix(col, dof_acc / dof_w, clamp(dof_mask * 0.80, 0.0, 0.72));
        }
    }

    // Optical sniper scope outer lens edge softness (keeps center reticle area 100% tack-sharp)
    if(u_scope_state.x > 0.01)
    {
        vec2 aspect_uv = vec2(centered.x * u_scope_state.y, centered.y);
        float scope_r = length(aspect_uv);
        float scope_edge = smoothstep(0.24, 0.415, scope_r) * u_scope_state.x;
        if(scope_edge > 0.01)
        {
            vec2 rad_uv = u_inv_res * (3.0 * scope_edge);
            const vec2 kScopeOff[6] = vec2[6](
                vec2( 1.0,  0.0), vec2(-1.0,  0.0),
                vec2( 0.5,  0.866), vec2(-0.5,  0.866),
                vec2( 0.5, -0.866), vec2(-0.5, -0.866)
            );
            vec3 blur_acc = col;
            for(int i = 0; i < 6; i++)
            {
                vec2 suv = clamp(v_uv + kScopeOff[i] * rad_uv, vec2(0.001), vec2(0.999));
                blur_acc += texture(u_scene_tex, suv).rgb;
            }
            col = mix(col, blur_acc / 7.0, clamp(scope_edge * 0.65, 0.0, 0.62));
        }
    }

    float cas_near = is_viewmodel ? 1.0 : smoothstep(0.45, 1.6, z_lin);
    col = apply_cas(col, cN, cS, cE, cW, u_fxaa_sharpen.y * cas_near);

    // Reactive peripheral sprint/slide motion + damage CA before SSAO/haze (depth-guarded vs viewmodel)
    if(u_fxaa_sharpen.w > 0.5 && !is_viewmodel)
    {
        float speed_fx = min(u_vignette_motion.z * u_vignette_motion.w, 1.0) * smoothstep(0.65, 1.8, z_lin);
        float dmg_fx = u_damage_state.y;
        float periph = smoothstep(0.32, 0.78, dist);
        if(speed_fx > 0.01 && periph > 0.001)
        {
            vec2 dir_uv = centered * (speed_fx * periph * 0.0045);
            vec3 acc = col;
            float sw = 1.0;
            for(int k = 1; k <= 5; k++)
            {
                vec2 suv = clamp(v_uv - dir_uv * (0.20 * float(k)), vec2(0.001), vec2(0.999));
                if(texture(u_depth_tex, suv).r > 0.085)
                {
                    acc += texture(u_scene_tex, suv).rgb;
                    sw += 1.0;
                }
            }
            col = mix(col, acc / sw, 0.38 * periph * speed_fx);
        }
        if(dmg_fx > 0.01 && periph > 0.001)
        {
            vec2 dir_n = (dist > 1e-4) ? (centered / dist) : vec2(0.0, 1.0);
            float dir_ca = (u_dmg_dir.z > 0.01) ? (0.45 + 0.55 * max(dot(dir_n, u_dmg_dir.xy), 0.0)) : 1.0;
            vec2 ca = centered * (dmg_fx * periph * 0.0022 * dir_ca);
            vec2 uv_r = clamp(v_uv + ca, 0.001, 0.999);
            vec2 uv_b = clamp(v_uv - ca, 0.001, 0.999);
            if(texture(u_depth_tex, uv_r).r > 0.085)
                col.r = mix(col.r, texture(u_scene_tex, uv_r).r, 0.45);
            if(texture(u_depth_tex, uv_b).r > 0.085)
                col.b = mix(col.b, texture(u_scene_tex, uv_b).b, 0.45);
        }
    }

    // Depth-aware SSAO & atmospheric aerial haze (only world + models, never viewmodel or sky)
    if(!is_viewmodel && !is_sky)
    {
        if(u_fx_strength.x > 0.001)
        {
            float ao = texture(u_ssao_tex, v_uv).r;
            // Smooth near & far fade keeps oblique close walls clean at wide FOV
            float near_fade = smoothstep(0.95, 2.2, z_lin);
            float dist_fade = 1.0 - smoothstep(u_depth_params.z * 0.45, u_depth_params.z * 0.90, z_lin);
            float ao_factor = mix(1.0, ao, clamp(u_fx_strength.x * near_fade * dist_fade, 0.0, 1.0));
            col *= ao_factor;
        }

        if(u_fx_strength.z > 0.001 && u_damage_state.w < 0.5)
        {
            float z_norm = clamp((z_lin - 14.0) / max(u_depth_params.z, 32.0), 0.0, 1.0);
            float haze = (1.0 - exp(-z_norm * z_norm * u_fx_strength.z * 1.9)) * 0.42;
            vec3 atmo_col = mix(u_fog_color, vec3(0.68, 0.76, 0.86), 0.22);
            col = mix(col, atmo_col, clamp(haze, 0.0, 0.48));
        }
    }

    // Dual Kawase HDR Bloom composite BEFORE tone mapping
    if(u_fx_strength.y > 0.001)
    {
        vec3 bloom = texture(u_bloom_tex, v_uv).rgb;
        col += bloom * u_fx_strength.y;
    }

    // Underwater subtle teal depth absorption
    if(u_damage_state.w > 0.5)
    {
        col *= vec3(0.76, 0.94, 1.05);
    }

    // HDR shoulder compression / ACES Filmic Tone Mapping
    if(u_depth_params.w > 0.5)
    {
        // Always compress HDR headroom > 1.0 smoothly even when FilmTweaks is low/neutral
        vec3 ac_hdr = aces_tonemap(col * 1.08);
        float hdr_amt = (u_fxaa_sharpen.z > 0.5) ? clamp(u_grade.w, 0.18, 1.0) : 0.20;
        vec3 soft_reinhard = col / (1.0 + max(luma(col) - 0.85, 0.0) * 0.65);
        col = mix(clamp(soft_reinhard, 0.0, 1.0), ac_hdr, hdr_amt);
    }
    else if(u_fxaa_sharpen.z > 0.5 && u_grade.w > 0.001)
    {
        vec3 ac = aces_tonemap(col * 1.15);
        col = mix(col, ac, u_grade.w);
    }

    col = clamp(col, 0.0, 1.0);

    // FilmTweaks & split toning
    if(u_fxaa_sharpen.z > 0.5)
    {
        col = (col - 0.46) * u_grade.x + 0.46 + u_grade.y;
        col = clamp(col, 0.0, 1.0);

        float post_lum = luma(col);
        col = mix(vec3(post_lum), col, u_grade.z);

        vec3 tint = mix(u_dark_tint, u_light_tint, smoothstep(0.18, 0.82, post_lum));
        col *= tint;
        col = clamp(col, 0.0, 1.0);
    }

    // Subtle tactical vignette + ADS focus darkening + Scope optical rim + Low-HP & directional damage FX
    float vig_strength = u_vignette_motion.x;
    if(u_fxaa_sharpen.w > 0.5)
    {
        vig_strength += u_vignette_motion.y * 0.10;
    }
    if(vig_strength > 0.001)
    {
        float vig = 1.0 - smoothstep(0.30, 0.86, dist) * vig_strength;
        col *= vig;
    }

    if(u_scope_state.x > 0.01)
    {
        vec2 aspect_uv = vec2(centered.x * u_scope_state.y, centered.y);
        float scope_r = length(aspect_uv);
        float scope_vig = smoothstep(0.28, 0.425, scope_r) * 0.22 * u_scope_state.x;
        col *= (1.0 - scope_vig);
    }

    if(u_fxaa_sharpen.w > 0.5)
    {
        float low_hp = u_damage_state.x;
        float dmg_pulse = u_damage_state.y;
        float dir_strength = u_dmg_dir.z;

        if(low_hp > 0.005)
        {
            float edge = smoothstep(0.24, 0.78, dist);
            float pulse = 0.86 + 0.14 * sin(u_damage_state.z * 6.8);
            float g = luma(col);
            float desat = clamp(low_hp * (0.14 + 0.50 * edge), 0.0, 0.62);
            col = mix(col, vec3(g), desat);
            float rim = clamp(edge * low_hp * pulse, 0.0, 1.0);
            col *= mix(vec3(1.0), vec3(0.76, 0.48, 0.46), rim * 0.48);
            col += vec3(0.11, 0.012, 0.010) * (rim * 0.55);
        }

        float flash = max(dmg_pulse, dir_strength);
        if(flash > 0.005)
        {
            float edge = smoothstep(0.24, 0.76, dist);
            vec2 dir_n = (dist > 1e-4) ? (centered / dist) : vec2(0.0, 1.0);
            float dir_align = 1.0;
            if(dir_strength > 0.01)
            {
                float facing = max(dot(dir_n, u_dmg_dir.xy), 0.0);
                dir_align = 0.28 + 0.72 * pow(facing, 1.75);
            }
            float w_flash = clamp(edge * flash * dir_align, 0.0, 1.0);
            col *= mix(vec3(1.0), vec3(1.08, 0.68, 0.64), w_flash * 0.52);
            col += vec3(0.20, 0.022, 0.018) * (w_flash * 0.45);
        }
    }

    frag_color = vec4(clamp(col, 0.0, 1.0), 1.0);
}
)GLSL";

    GLuint compile_shader(GLenum type, const char *src)
    {
        GLuint s = glCreateShader(type);
        if(!s) return 0;
        glShaderSource(s, 1, &src, NULL);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if(!ok)
        {
            char logbuf[1024] = {};
            glGetShaderInfoLog(s, sizeof(logbuf) - 1, NULL, logbuf);
            clientlogf("PostFX shader compile error: %s", logbuf);
            glDeleteShader(s);
            return 0;
        }
        return s;
    }

    GLuint link_program(GLuint vs, const char *fs_src, const char *label)
    {
        GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_src);
        if(!fs) return 0;
        GLuint prog = glCreateProgram();
        glAttachShader(prog, vs);
        glAttachShader(prog, fs);
        glLinkProgram(prog);
        glDeleteShader(fs);

        GLint linked = 0;
        glGetProgramiv(prog, GL_LINK_STATUS, &linked);
        if(!linked)
        {
            char logbuf[1024] = {};
            glGetProgramInfoLog(prog, sizeof(logbuf) - 1, NULL, logbuf);
            clientlogf("PostFX (%s) link error: %s", label, logbuf);
            glDeleteProgram(prog);
            return 0;
        }
        return prog;
    }

    bool init_pipeline()
    {
        if(g_init_attempted) return g_supported;
        g_init_attempted = true;

        if(GLVersion.major < 3 || (GLVersion.major == 3 && GLVersion.minor < 3))
        {
            clientlogf("PostFX disabled: requires OpenGL 3.3+, got %d.%d", GLVersion.major, GLVersion.minor);
            return false;
        }
        if(!glGenFramebuffers || !glGenVertexArrays || !glCreateProgram)
        {
            clientlogf("PostFX disabled: required GLAD entrypoints unavailable");
            return false;
        }

        GLuint vs = compile_shader(GL_VERTEX_SHADER, kVertexShader);
        if(!vs) return false;

        g_ssao_prog            = link_program(vs, kSsaoFragmentShader, "ssao");
        g_ssao_blur_prog       = link_program(vs, kSsaoBlurFragmentShader, "ssao_blur");
        g_bloom_prefilter_prog = link_program(vs, kBloomPrefilterFragmentShader, "bloom_prefilter");
        g_bloom_down_prog      = link_program(vs, kBloomDownFragmentShader, "bloom_down");
        g_bloom_up_prog        = link_program(vs, kBloomUpFragmentShader, "bloom_up");
        g_program              = link_program(vs, kComposeFragmentShader, "compose");
        glDeleteShader(vs);

        if(!g_ssao_prog || !g_ssao_blur_prog || !g_bloom_prefilter_prog || !g_bloom_down_prog || !g_bloom_up_prog || !g_program)
        {
            postfx_shutdown();
            g_init_attempted = true;
            return false;
        }

        u_ssao_depth_tex = glGetUniformLocation(g_ssao_prog, "u_depth_tex");
        u_ssao_params    = glGetUniformLocation(g_ssao_prog, "u_ssao_params");
        u_ssao_inv_res   = glGetUniformLocation(g_ssao_prog, "u_ssao_inv_res");

        u_blur_ssao_tex   = glGetUniformLocation(g_ssao_blur_prog, "u_ssao_tex");
        u_blur_depth_tex  = glGetUniformLocation(g_ssao_blur_prog, "u_depth_tex");
        u_blur_dir_planes = glGetUniformLocation(g_ssao_blur_prog, "u_dir_planes");

        u_bp_scene_tex = glGetUniformLocation(g_bloom_prefilter_prog, "u_scene_tex");
        u_bp_inv_src   = glGetUniformLocation(g_bloom_prefilter_prog, "u_inv_src");
        u_bp_thresh    = glGetUniformLocation(g_bloom_prefilter_prog, "u_threshold");

        u_bd_tex       = glGetUniformLocation(g_bloom_down_prog, "u_src_tex");
        u_bd_halfpixel = glGetUniformLocation(g_bloom_down_prog, "u_halfpixel");

        u_bu_tex       = glGetUniformLocation(g_bloom_up_prog, "u_src_tex");
        u_bu_halfpixel = glGetUniformLocation(g_bloom_up_prog, "u_halfpixel");
        u_bu_weight    = glGetUniformLocation(g_bloom_up_prog, "u_weight");

        u_scene_tex       = glGetUniformLocation(g_program, "u_scene_tex");
        u_depth_tex       = glGetUniformLocation(g_program, "u_depth_tex");
        u_ssao_tex        = glGetUniformLocation(g_program, "u_ssao_tex");
        u_bloom_tex       = glGetUniformLocation(g_program, "u_bloom_tex");
        u_inv_res         = glGetUniformLocation(g_program, "u_inv_res");
        u_fxaa_sharpen    = glGetUniformLocation(g_program, "u_fxaa_sharpen");
        u_grade           = glGetUniformLocation(g_program, "u_grade");
        u_dark_tint       = glGetUniformLocation(g_program, "u_dark_tint");
        u_light_tint      = glGetUniformLocation(g_program, "u_light_tint");
        u_vignette_motion = glGetUniformLocation(g_program, "u_vignette_motion");
        u_damage_state    = glGetUniformLocation(g_program, "u_damage_state");
        u_depth_params    = glGetUniformLocation(g_program, "u_depth_params");
        u_fx_strength     = glGetUniformLocation(g_program, "u_fx_strength");
        u_fog_color       = glGetUniformLocation(g_program, "u_fog_color");
        u_dmg_dir         = glGetUniformLocation(g_program, "u_dmg_dir");
        u_scope_state     = glGetUniformLocation(g_program, "u_scope_state");

        glGenVertexArrays(1, &g_vao);
        g_supported = (g_vao != 0 && g_program != 0);
        if(g_supported)
            clientlogf("PostFX initialized: GLSL 330 HDR RGBA16F + Depth24S8 + SSAO + Dual Kawase Bloom");
        return g_supported;
    }

    void destroy_fbo()
    {
        if(g_fbo)       { glDeleteFramebuffers(1, &g_fbo); g_fbo = 0; }
        if(g_color_tex) { glDeleteTextures(1, &g_color_tex); g_color_tex = 0; }
        if(g_depth_tex) { glDeleteTextures(1, &g_depth_tex); g_depth_tex = 0; }

        for(int i = 0; i < 2; i++)
        {
            if(g_ssao_fbo[i]) { glDeleteFramebuffers(1, &g_ssao_fbo[i]); g_ssao_fbo[i] = 0; }
            if(g_ssao_tex[i]) { glDeleteTextures(1, &g_ssao_tex[i]); g_ssao_tex[i] = 0; }
        }
        for(int i = 0; i < kBloomMips; i++)
        {
            if(g_bloom_fbo[i]) { glDeleteFramebuffers(1, &g_bloom_fbo[i]); g_bloom_fbo[i] = 0; }
            if(g_bloom_tex[i]) { glDeleteTextures(1, &g_bloom_tex[i]); g_bloom_tex[i] = 0; }
            g_bloom_w[i] = 0;
            g_bloom_h[i] = 0;
        }
        g_fbo_w = 0;
        g_fbo_h = 0;
        g_ssao_w = 0;
        g_ssao_h = 0;
        g_is_hdr = false;
    }

    bool create_scene_fbo(int w, int h, bool want_hdr)
    {
        destroy_fbo();

        glGenTextures(1, &g_color_tex);
        glBindTexture(GL_TEXTURE_2D, g_color_tex);
        if(want_hdr)
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, NULL);
        else
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        glGenTextures(1, &g_depth_tex);
        glBindTexture(GL_TEXTURE_2D, g_depth_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, w, h, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
        glBindTexture(GL_TEXTURE_2D, 0);

        glGenFramebuffers(1, &g_fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_color_tex, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, g_depth_tex, 0);

        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if(status != GL_FRAMEBUFFER_COMPLETE)
        {
            clientlogf("PostFX FBO (%s) incomplete: 0x%x", want_hdr ? "RGBA16F" : "RGBA8", unsigned(status));
            destroy_fbo();
            return false;
        }

        // Half-res SSAO ping-pong FBOs
        g_ssao_w = std::max(1, w / 2);
        g_ssao_h = std::max(1, h / 2);
        for(int i = 0; i < 2; i++)
        {
            glGenTextures(1, &g_ssao_tex[i]);
            glBindTexture(GL_TEXTURE_2D, g_ssao_tex[i]);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, g_ssao_w, g_ssao_h, 0, GL_RED, GL_UNSIGNED_BYTE, NULL);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

            glGenFramebuffers(1, &g_ssao_fbo[i]);
            glBindFramebuffer(GL_FRAMEBUFFER, g_ssao_fbo[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_ssao_tex[i], 0);
            if(glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            {
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                glBindTexture(GL_TEXTURE_2D, 0);
                destroy_fbo();
                return false;
            }
        }

        // 4-mip Dual Kawase Bloom chain (w/2 .. w/16)
        int bw = std::max(1, w / 2);
        int bh = std::max(1, h / 2);
        for(int i = 0; i < kBloomMips; i++)
        {
            g_bloom_w[i] = bw;
            g_bloom_h[i] = bh;
            glGenTextures(1, &g_bloom_tex[i]);
            glBindTexture(GL_TEXTURE_2D, g_bloom_tex[i]);
            if(want_hdr)
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, bw, bh, 0, GL_RGBA, GL_HALF_FLOAT, NULL);
            else
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, bw, bh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

            glGenFramebuffers(1, &g_bloom_fbo[i]);
            glBindFramebuffer(GL_FRAMEBUFFER, g_bloom_fbo[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_bloom_tex[i], 0);
            if(glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            {
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                glBindTexture(GL_TEXTURE_2D, 0);
                destroy_fbo();
                return false;
            }
            bw = std::max(1, bw / 2);
            bh = std::max(1, bh / 2);
        }

        glBindTexture(GL_TEXTURE_2D, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        g_fbo_w = w;
        g_fbo_h = h;
        g_is_hdr = want_hdr;
        return true;
    }

    bool ensure_fbo(int w, int h)
    {
        if(w <= 0 || h <= 0) return false;
        const bool want_hdr = (postfx_hdr != 0);
        if(!g_fbo_dirty && g_fbo && g_fbo_w == w && g_fbo_h == h && g_fbo_hdr_req == want_hdr)
            return true;

        g_fbo_dirty = false;
        g_fbo_hdr_req = want_hdr;

        if(want_hdr && create_scene_fbo(w, h, true))
            return true;

        if(create_scene_fbo(w, h, false))
        {
            if(want_hdr) clientlogf("PostFX fell back from RGBA16F to RGBA8 FBO");
            return true;
        }

        clientlogf("PostFX FBO creation failed, falling back to backbuffer");
        g_supported = false;
        return false;
    }
}

void postfx_shutdown()
{
    destroy_fbo();
    if(g_vao) { glDeleteVertexArrays(1, &g_vao); g_vao = 0; }
    if(g_ssao_prog) { glDeleteProgram(g_ssao_prog); g_ssao_prog = 0; }
    if(g_ssao_blur_prog) { glDeleteProgram(g_ssao_blur_prog); g_ssao_blur_prog = 0; }
    if(g_bloom_prefilter_prog) { glDeleteProgram(g_bloom_prefilter_prog); g_bloom_prefilter_prog = 0; }
    if(g_bloom_down_prog) { glDeleteProgram(g_bloom_down_prog); g_bloom_down_prog = 0; }
    if(g_bloom_up_prog) { glDeleteProgram(g_bloom_up_prog); g_bloom_up_prog = 0; }
    if(g_program) { glDeleteProgram(g_program); g_program = 0; }
    g_init_attempted = false;
    g_supported = false;
    g_active_this_frame = false;
    g_fbo_dirty = false;
}

bool postfx_begin_scene(int w, int h)
{
    g_active_this_frame = false;
    if(!postfx) return false;
    if(!init_pipeline()) return false;
    if(!ensure_fbo(w, h)) return false;

    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glViewport(0, 0, w, h);
    g_active_this_frame = true;
    return true;
}

void postfx_end_scene_and_compose(int w, int h, const PostFXParams &params)
{
    if(!g_active_this_frame) return;
    g_active_this_frame = false;

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_FOG);

    glBindVertexArray(g_vao);

    const float near_p = std::max(0.02f, params.near_plane > 0.0f ? params.near_plane : 0.05f);
    const float far_p  = std::max(near_p + 10.0f, params.far_plane > 0.0f ? params.far_plane : 600.0f);
    const float fog_d  = std::max(32.0f, params.fog_dist > 0.0f ? params.fog_dist : 240.0f);

    // 1. Half-resolution SSAO + separable depth-aware bilateral blur
    const bool do_ssao = (postfx_ssao != 0 && postfx_ssao_strength > 0.001f);
    if(do_ssao)
    {
        glViewport(0, 0, g_ssao_w, g_ssao_h);
        glBindFramebuffer(GL_FRAMEBUFFER, g_ssao_fbo[0]);
        glUseProgram(g_ssao_prog);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g_depth_tex);
        if(u_ssao_depth_tex >= 0) glUniform1i(u_ssao_depth_tex, 0);
        if(u_ssao_params >= 0)    glUniform4f(u_ssao_params, near_p, far_p, fog_d, postfx_ssao_radius);
        if(u_ssao_inv_res >= 0)   glUniform2f(u_ssao_inv_res, 1.0f / float(g_ssao_w), 1.0f / float(g_ssao_h));
        glDrawArrays(GL_TRIANGLES, 0, 3);

        // Horizontal blur: ssao[0] -> ssao[1]
        glUseProgram(g_ssao_blur_prog);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, g_depth_tex);
        if(u_blur_depth_tex >= 0) glUniform1i(u_blur_depth_tex, 1);

        glBindFramebuffer(GL_FRAMEBUFFER, g_ssao_fbo[1]);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g_ssao_tex[0]);
        if(u_blur_ssao_tex >= 0)   glUniform1i(u_blur_ssao_tex, 0);
        if(u_blur_dir_planes >= 0) glUniform4f(u_blur_dir_planes, 1.0f / float(g_ssao_w), 0.0f, near_p, far_p);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        // Vertical blur: ssao[1] -> ssao[0]
        glBindFramebuffer(GL_FRAMEBUFFER, g_ssao_fbo[0]);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g_ssao_tex[1]);
        if(u_blur_dir_planes >= 0) glUniform4f(u_blur_dir_planes, 0.0f, 1.0f / float(g_ssao_h), near_p, far_p);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    // 2. Dual Kawase HDR Bloom (4-mip downsample + additive upsample)
    const bool do_bloom = (postfx_bloom != 0 && postfx_bloom_intensity > 0.001f);
    if(do_bloom)
    {
        // Prefilter + downsample scene -> mip 0
        glViewport(0, 0, g_bloom_w[0], g_bloom_h[0]);
        glBindFramebuffer(GL_FRAMEBUFFER, g_bloom_fbo[0]);
        glUseProgram(g_bloom_prefilter_prog);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g_color_tex);
        if(u_bp_scene_tex >= 0) glUniform1i(u_bp_scene_tex, 0);
        if(u_bp_inv_src >= 0)   glUniform2f(u_bp_inv_src, 1.0f / float(std::max(1, w)), 1.0f / float(std::max(1, h)));
        if(u_bp_thresh >= 0)    glUniform1f(u_bp_thresh, postfx_bloom_threshold);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        // Downsample 0 -> 1 -> 2 -> 3
        glUseProgram(g_bloom_down_prog);
        if(u_bd_tex >= 0) glUniform1i(u_bd_tex, 0);
        for(int i = 1; i < kBloomMips; i++)
        {
            glViewport(0, 0, g_bloom_w[i], g_bloom_h[i]);
            glBindFramebuffer(GL_FRAMEBUFFER, g_bloom_fbo[i]);
            glBindTexture(GL_TEXTURE_2D, g_bloom_tex[i - 1]);
            if(u_bd_halfpixel >= 0)
                glUniform2f(u_bd_halfpixel, 0.5f / float(g_bloom_w[i - 1]), 0.5f / float(g_bloom_h[i - 1]));
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }

        // Upsample 3 -> 2 -> 1 -> 0 with additive blending
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glUseProgram(g_bloom_up_prog);
        if(u_bu_tex >= 0) glUniform1i(u_bu_tex, 0);
        for(int i = kBloomMips - 1; i >= 1; i--)
        {
            glViewport(0, 0, g_bloom_w[i - 1], g_bloom_h[i - 1]);
            glBindFramebuffer(GL_FRAMEBUFFER, g_bloom_fbo[i - 1]);
            glBindTexture(GL_TEXTURE_2D, g_bloom_tex[i]);
            if(u_bu_halfpixel >= 0)
                glUniform2f(u_bu_halfpixel, 0.5f / float(g_bloom_w[i]), 0.5f / float(g_bloom_h[i]));
            if(u_bu_weight >= 0)
                glUniform1f(u_bu_weight, 0.55f);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glDisable(GL_BLEND);
    }

    // 3. Final compose to backbuffer 0
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    glUseProgram(g_program);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_color_tex);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, g_depth_tex);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, g_ssao_tex[0]);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, g_bloom_tex[0]);

    const float speed_fx = std::min(1.0f, params.sprint_alpha * 0.55f + params.slide_alpha * 1.0f);

    if(u_scene_tex >= 0)       glUniform1i(u_scene_tex, 0);
    if(u_depth_tex >= 0)       glUniform1i(u_depth_tex, 1);
    if(u_ssao_tex >= 0)        glUniform1i(u_ssao_tex, 2);
    if(u_bloom_tex >= 0)       glUniform1i(u_bloom_tex, 3);
    if(u_inv_res >= 0)         glUniform2f(u_inv_res, 1.0f / float(std::max(1, w)), 1.0f / float(std::max(1, h)));
    if(u_fxaa_sharpen >= 0)    glUniform4f(u_fxaa_sharpen, postfx_fxaa ? 1.0f : 0.0f, postfx_sharpen, postfx_filmtweaks ? 1.0f : 0.0f, postfx_reactive ? 1.0f : 0.0f);
    if(u_grade >= 0)           glUniform4f(u_grade, postfx_contrast, postfx_brightness, postfx_saturation, postfx_filmic);
    if(u_dark_tint >= 0)       glUniform3f(u_dark_tint, postfx_dark_r, postfx_dark_g, postfx_dark_b);
    if(u_light_tint >= 0)      glUniform3f(u_light_tint, postfx_light_r, postfx_light_g, postfx_light_b);
    if(u_vignette_motion >= 0) glUniform4f(u_vignette_motion, postfx_vignette, params.ads_alpha, speed_fx, postfx_motion);
    if(u_damage_state >= 0)    glUniform4f(u_damage_state, params.low_hp_alpha, params.damage_pulse, params.time_seconds, params.underwater ? 1.0f : 0.0f);
    if(u_depth_params >= 0)    glUniform4f(u_depth_params, near_p, far_p, fog_d, g_is_hdr ? 1.0f : 0.0f);
    if(u_fx_strength >= 0)
        glUniform4f(u_fx_strength,
                    do_ssao ? postfx_ssao_strength : 0.0f,
                    do_bloom ? postfx_bloom_intensity : 0.0f,
                    postfx_atmo ? postfx_atmo_density : 0.0f,
                    postfx_ads_dof ? postfx_ads_dof_strength : 0.0f);
    if(u_fog_color >= 0)       glUniform3f(u_fog_color, params.fog_r, params.fog_g, params.fog_b);

    float dmg_dir_x = 0.0f, dmg_dir_y = 1.0f, dmg_dir_str = 0.0f;
    if(g_dmg_has_dir && lastmillis < g_dmg_end_ms && g_dmg_end_ms > g_dmg_start_ms && camera1)
    {
        float remain = float(g_dmg_end_ms - lastmillis) / float(g_dmg_end_ms - g_dmg_start_ms);
        remain = clamp(remain, 0.0f, 1.0f);
        vec base_d = camera1->o;
        base_d.sub(g_dmg_attacker_pos);
        float dir_rad = (720.0f - camera1->yaw - base_d.anglexy()) * RAD;
        dmg_dir_x = std::sin(dir_rad);
        dmg_dir_y = std::cos(dir_rad);
        dmg_dir_str = remain * remain * 0.90f;
    }
    if(u_dmg_dir >= 0) glUniform3f(u_dmg_dir, dmg_dir_x, dmg_dir_y, dmg_dir_str);

    const float scope_alpha = gunplay_sniper_scoped() ? clamp(params.ads_alpha, 0.0f, 1.0f) : 0.0f;
    const float aspect = float(std::max(1, w)) / float(std::max(1, h));
    if(u_scope_state >= 0) glUniform2f(u_scope_state, scope_alpha, aspect);

    glDrawArrays(GL_TRIANGLES, 0, 3);

    // Clean GL state restore for fixed-function HUD + ImGui
    for(int unit = 3; unit >= 0; unit--)
    {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    glBindVertexArray(0);
    glUseProgram(0);
    glEnable(GL_DEPTH_TEST);
}

bool postfx_is_supported() { return g_supported; }
bool postfx_is_active()    { return postfx != 0 && g_supported; }
bool postfx_is_hdr()       { return g_is_hdr; }
bool postfx_has_depth()    { return g_depth_tex != 0; }
int  postfx_fbo_width()    { return g_fbo_w; }
int  postfx_fbo_height()   { return g_fbo_h; }

void postfx_notify_damage(const vec &attacker_pos, int duration_ms)
{
    g_dmg_attacker_pos = attacker_pos;
    g_dmg_start_ms = lastmillis;
    g_dmg_end_ms = lastmillis + std::max(120, duration_ms);
    g_dmg_has_dir = true;
}

void postfx_apply_preset(int preset_id)
{
    postfx = 1;
    postfx_fxaa = 1;
    postfx_reactive = 1;
    postfx_hdr = 1;
    switch(preset_id)
    {
        case 0: // Desert Tactical
            postfx_filmtweaks = 1;
            postfx_sharpen    = 0.42f;
            postfx_contrast   = 1.12f;
            postfx_brightness = 0.02f;
            postfx_saturation = 0.94f;
            postfx_filmic     = 0.35f;
            postfx_vignette   = 0.16f;
            postfx_motion     = 0.22f;
            postfx_dark_r = 0.92f;  postfx_dark_g = 0.96f;  postfx_dark_b = 1.05f;
            postfx_light_r = 1.04f; postfx_light_g = 1.00f; postfx_light_b = 0.94f;
            postfx_ssao = 1; postfx_ssao_strength = 0.55f;
            postfx_bloom = 1; postfx_bloom_threshold = 1.05f; postfx_bloom_intensity = 0.30f;
            postfx_atmo = 1; postfx_atmo_density = 0.38f;
            postfx_ads_dof = 1; postfx_ads_dof_strength = 0.42f;
            break;

        case 1: // Competitive Sharp
            postfx_filmtweaks = 1;
            postfx_sharpen    = 0.58f;
            postfx_contrast   = 1.16f;
            postfx_brightness = 0.03f;
            postfx_saturation = 0.84f;
            postfx_filmic     = 0.22f;
            postfx_vignette   = 0.08f;
            postfx_motion     = 0.00f;
            postfx_dark_r = 0.93f;  postfx_dark_g = 0.97f;  postfx_dark_b = 1.04f;
            postfx_light_r = 1.03f; postfx_light_g = 1.02f; postfx_light_b = 0.98f;
            postfx_ssao = 1; postfx_ssao_strength = 0.42f;
            postfx_bloom = 1; postfx_bloom_threshold = 1.20f; postfx_bloom_intensity = 0.18f;
            postfx_atmo = 1; postfx_atmo_density = 0.15f;
            postfx_ads_dof = 0; postfx_ads_dof_strength = 0.20f;
            break;

        case 2: // Clean Ops
            postfx_filmtweaks = 1;
            postfx_sharpen    = 0.38f;
            postfx_contrast   = 1.10f;
            postfx_brightness = 0.01f;
            postfx_saturation = 0.90f;
            postfx_filmic     = 0.48f;
            postfx_vignette   = 0.20f;
            postfx_motion     = 0.25f;
            postfx_dark_r = 0.90f;  postfx_dark_g = 0.97f;  postfx_dark_b = 1.03f;
            postfx_light_r = 1.01f; postfx_light_g = 1.01f; postfx_light_b = 1.02f;
            postfx_ssao = 1; postfx_ssao_strength = 0.62f;
            postfx_bloom = 1; postfx_bloom_threshold = 1.00f; postfx_bloom_intensity = 0.34f;
            postfx_atmo = 1; postfx_atmo_density = 0.32f;
            postfx_ads_dof = 1; postfx_ads_dof_strength = 0.48f;
            break;

        case 3: // Neutral + FXAA
        default:
            postfx_filmtweaks = 0;
            postfx_sharpen    = 0.25f;
            postfx_contrast   = 1.00f;
            postfx_brightness = 0.00f;
            postfx_saturation = 1.00f;
            postfx_filmic     = 0.00f;
            postfx_vignette   = 0.00f;
            postfx_motion     = 0.20f;
            postfx_dark_r = 1.00f;  postfx_dark_g = 1.00f;  postfx_dark_b = 1.00f;
            postfx_light_r = 1.00f; postfx_light_g = 1.00f; postfx_light_b = 1.00f;
            postfx_ssao = 1; postfx_ssao_strength = 0.40f;
            postfx_bloom = 1; postfx_bloom_threshold = 1.25f; postfx_bloom_intensity = 0.15f;
            postfx_atmo = 0; postfx_atmo_density = 0.00f;
            postfx_ads_dof = 0; postfx_ads_dof_strength = 0.00f;
            break;
    }
}
