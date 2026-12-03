#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include <glad/glad.h>
#include <SDL_image.h>

#include "cube.h"
#include "gunplay.h"
#include "weapon_variants.h"
#include "gltf_viewmodel.h"

#ifdef clamp
#undef clamp
#endif
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

VARP(gltfviewmodels, 0, 1, 1);

namespace
{
    constexpr int kMaxBones = 48;
    constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;

    struct Vec3
    {
        float x = 0.0f, y = 0.0f, z = 0.0f;
    };

    struct Quat
    {
        float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
    };

    struct Mat4
    {
        float m[16] = {
            1,0,0,0,
            0,1,0,0,
            0,0,1,0,
            0,0,0,1
        };
    };

    inline Vec3 v3_add(const Vec3 &a, const Vec3 &b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    inline Vec3 v3_sub(const Vec3 &a, const Vec3 &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    inline Vec3 v3_lerp(const Vec3 &a, const Vec3 &b, float t)
    {
        return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
    }

    inline Quat q_normalize(Quat q)
    {
        float len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        if(len < 1e-7f) return {0.0f, 0.0f, 0.0f, 1.0f};
        float inv = 1.0f / len;
        return {q.x * inv, q.y * inv, q.z * inv, q.w * inv};
    }

    inline Quat q_mul(const Quat &a, const Quat &b)
    {
        return {
            a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z
        };
    }

    inline Quat q_conj(const Quat &q) { return {-q.x, -q.y, -q.z, q.w}; }

    inline Quat q_slerp(Quat a, Quat b, float t)
    {
        a = q_normalize(a);
        b = q_normalize(b);
        float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
        if(dot < 0.0f)
        {
            b.x = -b.x; b.y = -b.y; b.z = -b.z; b.w = -b.w;
            dot = -dot;
        }
        if(dot > 0.9995f)
        {
            return q_normalize({
                a.x + (b.x - a.x) * t,
                a.y + (b.y - a.y) * t,
                a.z + (b.z - a.z) * t,
                a.w + (b.w - a.w) * t
            });
        }
        float theta0 = std::acos(std::clamp(dot, -1.0f, 1.0f));
        float theta = theta0 * t;
        float sin_t0 = std::sin(theta0);
        float s0 = std::cos(theta) - dot * std::sin(theta) / sin_t0;
        float s1 = std::sin(theta) / sin_t0;
        return {
            a.x * s0 + b.x * s1,
            a.y * s0 + b.y * s1,
            a.z * s0 + b.z * s1,
            a.w * s0 + b.w * s1
        };
    }

    inline Quat q_from_euler_deg(float yaw_deg, float pitch_deg, float roll_deg)
    {
        // Eye space: Y-up (yaw), X-right (pitch), Z-backward (roll)
        float hy = yaw_deg * 0.5f * kDegToRad;
        float hp = pitch_deg * 0.5f * kDegToRad;
        float hr = roll_deg * 0.5f * kDegToRad;
        Quat qy = {0.0f, std::sin(hy), 0.0f, std::cos(hy)};
        Quat qp = {std::sin(hp), 0.0f, 0.0f, std::cos(hp)};
        Quat qr = {0.0f, 0.0f, -std::sin(hr), std::cos(hr)};
        return q_normalize(q_mul(qy, q_mul(qp, qr)));
    }

    Mat4 mat4_mul(const Mat4 &a, const Mat4 &b)
    {
        Mat4 r;
        for(int col = 0; col < 4; col++)
        {
            for(int row = 0; row < 4; row++)
            {
                r.m[col * 4 + row] =
                    a.m[0 * 4 + row] * b.m[col * 4 + 0] +
                    a.m[1 * 4 + row] * b.m[col * 4 + 1] +
                    a.m[2 * 4 + row] * b.m[col * 4 + 2] +
                    a.m[3 * 4 + row] * b.m[col * 4 + 3];
            }
        }
        return r;
    }

    Mat4 mat4_trs(const Vec3 &t, Quat r, const Vec3 &s)
    {
        r = q_normalize(r);
        float xx = r.x * r.x, yy = r.y * r.y, zz = r.z * r.z;
        float xy = r.x * r.y, xz = r.x * r.z, yz = r.y * r.z;
        float wx = r.w * r.x, wy = r.w * r.y, wz = r.w * r.z;

        Mat4 m;
        m.m[0]  = (1.0f - 2.0f * (yy + zz)) * s.x;
        m.m[1]  = (2.0f * (xy + wz)) * s.x;
        m.m[2]  = (2.0f * (xz - wy)) * s.x;
        m.m[3]  = 0.0f;

        m.m[4]  = (2.0f * (xy - wz)) * s.y;
        m.m[5]  = (1.0f - 2.0f * (xx + zz)) * s.y;
        m.m[6]  = (2.0f * (yz + wx)) * s.y;
        m.m[7]  = 0.0f;

        m.m[8]  = (2.0f * (xz + wy)) * s.z;
        m.m[9]  = (2.0f * (yz - wx)) * s.z;
        m.m[10] = (1.0f - 2.0f * (xx + yy)) * s.z;
        m.m[11] = 0.0f;

        m.m[12] = t.x;
        m.m[13] = t.y;
        m.m[14] = t.z;
        m.m[15] = 1.0f;
        return m;
    }

    Mat4 mat4_perspective(float fovy_deg, float aspect, float znear, float zfar)
    {
        float f = 1.0f / std::tan(fovy_deg * 0.5f * kDegToRad);
        Mat4 m;
        std::memset(m.m, 0, sizeof(m.m));
        m.m[0]  = f / std::max(0.1f, aspect);
        m.m[5]  = f;
        m.m[10] = (zfar + znear) / (znear - zfar);
        m.m[11] = -1.0f;
        m.m[14] = (2.0f * zfar * znear) / (znear - zfar);
        return m;
    }

    struct Vertex
    {
        float pos[3];
        float norm[3];
        float uv[2];
        float col[4];
        float joints[4];
        float weights[4];
    };

    struct Material
    {
        std::string name;
        float base_color[4] = {0.8f, 0.8f, 0.8f, 1.0f};
        float emissive[3]   = {0.0f, 0.0f, 0.0f};
        float metallic      = 0.1f;
        float roughness     = 0.5f;
        float normal_scale  = 1.0f;
        GLuint texture_id        = 0;
        GLuint mr_texture_id     = 0;
        GLuint normal_texture_id = 0;
        bool double_sided   = false;
    };

    struct Primitive
    {
        GLuint vao = 0;
        GLuint vbo = 0;
        GLuint ebo = 0;
        GLsizei index_count = 0;
        int material_index = -1;
        int fallback_node = 0;
    };

    struct Node
    {
        std::string name;
        int parent = -1;
        std::vector<int> children;
        Vec3 rest_t = {0.0f, 0.0f, 0.0f};
        Quat rest_r = {0.0f, 0.0f, 0.0f, 1.0f};
        Vec3 rest_s = {1.0f, 1.0f, 1.0f};
        bool has_matrix = false;
        Mat4 rest_mat;
    };

    enum AnimPath { ANIM_PATH_T = 0, ANIM_PATH_R = 1, ANIM_PATH_S = 2 };

    struct AnimChannel
    {
        int node_index = -1;
        AnimPath path = ANIM_PATH_T;
        bool step = false;
        std::vector<float> times;
        std::vector<float> values; // 3 floats for T/S, 4 floats for R
    };

    struct AnimClip
    {
        std::string name;
        float duration = 0.0f;
        std::vector<AnimChannel> channels;
    };

    struct PoseTRS
    {
        Vec3 t;
        Quat r;
        Vec3 s;
    };

    struct GltfRig
    {
        bool loaded = false;
        bool attempted = false;
        std::string path;

        std::vector<Node> nodes;
        std::vector<int> joints;         // node indices
        std::vector<Mat4> inv_bind_mats; // 1 per joint
        int weapon_node = -1;
        int muzzle_node = -1;
        int bolt_node = -1;
        int bolt_knob_node = -1;
        int hand_r_node = -1;
        int hand_l_node = -1;
        int hands_node = -1; // legacy single-hands fallback

        std::vector<Material> materials;
        std::vector<Primitive> primitives;
        std::vector<AnimClip> clips;

        int clip_idle    = -1;
        int clip_ads     = -1;
        int clip_fire    = -1;
        int clip_reload  = -1;
        int clip_sprint  = -1;
        int clip_draw    = -1;
        int clip_inspect = -1;

        GLuint variant_weapon_tex = 0;
        std::string variant_tex_dir;

        int total_tris = 0;
    };

    GltfRig g_rigs[NUMGUNS];
    GLuint g_shader = 0;
    GLuint g_white_tex = 0;
    bool g_shader_attempted = false;
    bool g_shader_ready = false;

    // Cached shader uniform locations
    GLint u_proj = -1, u_model = -1, u_bones = -1;
    GLint u_base_color = -1, u_emissive = -1, u_pbr = -1;
    GLint u_has_tex = -1, u_tex = -1;
    GLint u_has_mr_tex = -1, u_mr_tex = -1;
    GLint u_has_norm_tex = -1, u_norm_tex = -1, u_norm_scale = -1;
    GLint u_sector_light = -1, u_muzzle_pos = -1, u_muzzle_light = -1;

    std::string g_active_clip_label = "none";

    const char *kWeaponVS = R"GLSL(#version 330 core
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_norm;
layout(location = 2) in vec2 a_uv;
layout(location = 3) in vec4 a_col;
layout(location = 4) in vec4 a_joints;
layout(location = 5) in vec4 a_weights;

uniform mat4 u_proj;
uniform mat4 u_model;
uniform mat4 u_bones[48];

out vec3 v_eye_pos;
out vec3 v_eye_norm;
out vec2 v_uv;
out vec4 v_col;

void main()
{
    ivec4 ji = clamp(ivec4(a_joints + 0.5), ivec4(0), ivec4(47));
    float wsum = a_weights.x + a_weights.y + a_weights.z + a_weights.w;
    mat4 skin = mat4(1.0);
    if(wsum > 1e-4)
    {
        vec4 w = a_weights / wsum;
        skin = u_bones[ji.x] * w.x
             + u_bones[ji.y] * w.y
             + u_bones[ji.z] * w.z
             + u_bones[ji.w] * w.w;
    }

    vec4 local_pos = skin * vec4(a_pos, 1.0);
    mat3 skin_n = mat3(skin);
    vec3 n_tmp = skin_n * a_norm;
    vec3 local_n = (dot(n_tmp, n_tmp) > 1e-8) ? normalize(n_tmp) : vec3(0.0, 1.0, 0.0);

    vec4 eye_pos = u_model * local_pos;
    v_eye_pos = eye_pos.xyz;
    vec3 eye_n = mat3(u_model) * local_n;
    v_eye_norm = (dot(eye_n, eye_n) > 1e-8) ? normalize(eye_n) : vec3(0.0, 1.0, 0.0);
    v_uv = a_uv;
    v_col = a_col;
    gl_Position = u_proj * eye_pos;
}
)GLSL";

    const char *kWeaponFS = R"GLSL(#version 330 core
in vec3 v_eye_pos;
in vec3 v_eye_norm;
in vec2 v_uv;
in vec4 v_col;

out vec4 frag_color;

uniform vec4 u_base_color;
uniform vec3 u_emissive;
uniform vec2 u_pbr;         // x = metallic, y = roughness
uniform int  u_has_tex;
uniform sampler2D u_tex;
uniform int  u_has_mr_tex;
uniform sampler2D u_mr_tex;
uniform int  u_has_norm_tex;
uniform sampler2D u_norm_tex;
uniform float u_norm_scale;
uniform vec3 u_sector_light;
uniform vec3 u_muzzle_pos;
uniform float u_muzzle_light;

vec3 perturb_normal(vec3 N, vec3 pos_eye, vec2 uv)
{
    vec3 dp1 = dFdx(pos_eye);
    vec3 dp2 = dFdy(pos_eye);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);

    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float max_len = max(dot(T, T), dot(B, B));
    if(max_len < 1e-8) return N;
    float invmax = inversesqrt(max_len);

    vec3 tn = texture(u_norm_tex, uv).xyz * 2.0 - 1.0;
    tn.xy *= u_norm_scale;
    mat3 tbn = mat3(T * invmax, B * invmax, N);
    return normalize(tbn * tn);
}

void main()
{
    vec4 albedo = u_base_color * v_col;
    if(u_has_tex != 0)
        albedo *= texture(u_tex, v_uv);

    vec3 N = normalize(v_eye_norm);
    if(!gl_FrontFacing) N = -N;
    if(u_has_norm_tex != 0)
        N = perturb_normal(N, v_eye_pos, v_uv);
    vec3 V = normalize(-v_eye_pos);

    float metallic = u_pbr.x;
    float roughness = u_pbr.y;
    if(u_has_mr_tex != 0)
    {
        vec4 mr = texture(u_mr_tex, v_uv);
        roughness *= mr.g;
        metallic  *= mr.b;
    }
    metallic = clamp(metallic, 0.0, 1.0);
    roughness = clamp(roughness, 0.06, 1.0);

    // Dual tactical key + neutral fill rig + map sector ambient
    vec3 L_key = normalize(vec3(-0.45, 0.78, 0.42));
    vec3 L_fill = normalize(vec3(0.65, 0.25, -0.35));

    float ndl_key = max(dot(N, L_key), 0.0);
    float ndl_fill = max(dot(N, L_fill), 0.0);
    float hemi = 0.5 + 0.5 * N.y;

    vec3 ambient = u_sector_light * mix(0.38, 0.65, hemi);
    vec3 diff_col = albedo.rgb * (1.0 - metallic * 0.85);

    vec3 direct = diff_col * (ndl_key * vec3(1.04, 1.02, 0.98) * 0.95 +
                              ndl_fill * (0.45 + 0.55 * u_sector_light) * vec3(0.46, 0.47, 0.49) * 0.28);

    // Crisp Blinn-Phong metallic/polymer highlight + neutral Fresnel rim
    vec3 H = normalize(L_key + V);
    float shininess = mix(196.0, 8.0, roughness * roughness);
    float spec_norm = (shininess + 8.0) / 25.1327;
    float spec = pow(max(dot(N, H), 0.0), shininess) * spec_norm * 0.14;
    vec3 F0 = mix(vec3(0.04), albedo.rgb, metallic);
    float ndv = max(dot(N, V), 0.0);
    float fresnel = pow(1.0 - ndv, 4.0);
    vec3 spec_col = mix(F0, vec3(1.0), fresnel * 0.45) * spec * ndl_key * 2.4;

    // Subtle neutral edge rim scaled by sector lighting & albedo (prevents icy-blue tint on dark barrels)
    float rim_fres = pow(1.0 - ndv, 5.0);
    vec3 rim_tint = mix(vec3(0.05), albedo.rgb, 0.65);
    vec3 rim = rim_tint * u_sector_light * rim_fres * (0.14 + 0.18 * metallic) * (0.35 + 0.65 * hemi);

    // Dynamic muzzle flash point illumination on barrel, front sight & hands
    vec3 muzzle_add = vec3(0.0);
    if(u_muzzle_light > 0.001)
    {
        vec3 to_m = u_muzzle_pos - v_eye_pos;
        float d2 = max(0.004, dot(to_m, to_m));
        vec3 Lm = normalize(to_m);
        float atten = u_muzzle_light / (1.0 + 18.0 * d2);
        float m_ndl = max(dot(N, Lm), 0.12);
        muzzle_add = (diff_col + F0 * 0.45) * vec3(1.0, 0.62, 0.24) * m_ndl * atten * 2.2;
    }

    vec3 lit = albedo.rgb * ambient + direct + spec_col + rim + muzzle_add + u_emissive;
    frag_color = vec4(clamp(lit, 0.0, 1.0), albedo.a);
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
            char buf[1024] = {};
            glGetShaderInfoLog(s, sizeof(buf) - 1, NULL, buf);
            clientlogf("glTF weapon shader compile error: %s", buf);
            glDeleteShader(s);
            return 0;
        }
        return s;
    }

    bool ensure_shader()
    {
        if(g_shader_attempted) return g_shader_ready;
        g_shader_attempted = true;

        if(GLVersion.major < 3 || (GLVersion.major == 3 && GLVersion.minor < 3))
            return false;

        GLuint vs = compile_shader(GL_VERTEX_SHADER, kWeaponVS);
        GLuint fs = compile_shader(GL_FRAGMENT_SHADER, kWeaponFS);
        if(!vs || !fs)
        {
            if(vs) glDeleteShader(vs);
            if(fs) glDeleteShader(fs);
            return false;
        }

        g_shader = glCreateProgram();
        glAttachShader(g_shader, vs);
        glAttachShader(g_shader, fs);
        glLinkProgram(g_shader);
        glDeleteShader(vs);
        glDeleteShader(fs);

        GLint ok = 0;
        glGetProgramiv(g_shader, GL_LINK_STATUS, &ok);
        if(!ok)
        {
            char buf[1024] = {};
            glGetProgramInfoLog(g_shader, sizeof(buf) - 1, NULL, buf);
            clientlogf("glTF weapon shader link error: %s", buf);
            glDeleteProgram(g_shader);
            g_shader = 0;
            return false;
        }

        u_proj         = glGetUniformLocation(g_shader, "u_proj");
        u_model        = glGetUniformLocation(g_shader, "u_model");
        u_bones        = glGetUniformLocation(g_shader, "u_bones");
        u_base_color   = glGetUniformLocation(g_shader, "u_base_color");
        u_emissive     = glGetUniformLocation(g_shader, "u_emissive");
        u_pbr          = glGetUniformLocation(g_shader, "u_pbr");
        u_has_tex      = glGetUniformLocation(g_shader, "u_has_tex");
        u_tex          = glGetUniformLocation(g_shader, "u_tex");
        u_has_mr_tex   = glGetUniformLocation(g_shader, "u_has_mr_tex");
        u_mr_tex       = glGetUniformLocation(g_shader, "u_mr_tex");
        u_has_norm_tex = glGetUniformLocation(g_shader, "u_has_norm_tex");
        u_norm_tex     = glGetUniformLocation(g_shader, "u_norm_tex");
        u_norm_scale   = glGetUniformLocation(g_shader, "u_norm_scale");
        u_sector_light = glGetUniformLocation(g_shader, "u_sector_light");
        u_muzzle_pos   = glGetUniformLocation(g_shader, "u_muzzle_pos");
        u_muzzle_light = glGetUniformLocation(g_shader, "u_muzzle_light");

        unsigned char white[4] = {255, 255, 255, 255};
        glGenTextures(1, &g_white_tex);
        glBindTexture(GL_TEXTURE_2D, g_white_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D, 0);

        g_shader_ready = (g_shader != 0);
        return g_shader_ready;
    }

    int find_node_index(const cgltf_data *data, const cgltf_node *target)
    {
        if(!target) return -1;
        for(cgltf_size i = 0; i < data->nodes_count; i++)
            if(&data->nodes[i] == target) return int(i);
        return -1;
    }

    int find_material_index(const cgltf_data *data, const cgltf_material *target)
    {
        if(!target) return -1;
        for(cgltf_size i = 0; i < data->materials_count; i++)
            if(&data->materials[i] == target) return int(i);
        return -1;
    }

    GLuint upload_surface_texture(SDL_Surface *surf)
    {
        if(!surf) return 0;
        SDL_Surface *rgba = SDL_ConvertSurfaceFormat(surf, SDL_PIXELFORMAT_RGBA32, 0);
        SDL_FreeSurface(surf);
        if(!rgba) return 0;

        const int row_bytes = rgba->w * 4;
        const void *pixel_ptr = rgba->pixels;
        std::vector<uint8_t> packed;
        if(rgba->pitch != row_bytes)
        {
            packed.resize(size_t(row_bytes) * size_t(rgba->h));
            const uint8_t *src = static_cast<const uint8_t *>(rgba->pixels);
            for(int y = 0; y < rgba->h; y++)
                std::memcpy(packed.data() + size_t(y) * size_t(row_bytes), src + size_t(y) * size_t(rgba->pitch), size_t(row_bytes));
            pixel_ptr = packed.data();
        }

        GLuint tex = 0;
        glGenTextures(1, &tex);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, rgba->w, rgba->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixel_ptr);
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glBindTexture(GL_TEXTURE_2D, 0);
        SDL_FreeSurface(rgba);
        return tex;
    }

    GLuint upload_image_texture(const cgltf_image *img)
    {
        if(!img) return 0;
        SDL_Surface *surf = nullptr;
        if(img->buffer_view && img->buffer_view->buffer && img->buffer_view->buffer->data)
        {
            const uint8_t *bytes = static_cast<const uint8_t *>(img->buffer_view->buffer->data) + img->buffer_view->offset;
            SDL_RWops *rw = SDL_RWFromConstMem(bytes, int(img->buffer_view->size));
            if(rw) surf = IMG_Load_RW(rw, 1);
        }
        else if(img->uri)
        {
            surf = IMG_Load(img->uri);
        }
        return upload_surface_texture(surf);
    }

    GLuint upload_image_path(const char *filepath)
    {
        if(!filepath || !filepath[0]) return 0;
        return upload_surface_texture(IMG_Load(filepath));
    }

    bool is_weapon_material_name(const std::string &name)
    {
        if(name.empty()) return false;
        std::string lower;
        lower.reserve(name.size());
        for(unsigned char ch : name) lower.push_back(char(std::tolower(ch)));
        return lower.find("weapon") != std::string::npos;
    }

    int find_clip_ci(const GltfRig &rig, const char *needle)
    {
        auto ci_eq = [](const std::string &a, const char *b) {
            size_t n = std::strlen(b);
            if(a.size() != n) return false;
            for(size_t i = 0; i < n; i++)
                if(std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
            return true;
        };
        for(int i = 0; i < int(rig.clips.size()); i++)
            if(ci_eq(rig.clips[i].name, needle)) return i;
        return -1;
    }

    void destroy_rig(GltfRig &rig)
    {
        for(auto &p : rig.primitives)
        {
            if(p.ebo) glDeleteBuffers(1, &p.ebo);
            if(p.vbo) glDeleteBuffers(1, &p.vbo);
            if(p.vao) glDeleteVertexArrays(1, &p.vao);
        }
        for(auto &m : rig.materials)
        {
            if(m.texture_id) glDeleteTextures(1, &m.texture_id);
            if(m.mr_texture_id) glDeleteTextures(1, &m.mr_texture_id);
            if(m.normal_texture_id) glDeleteTextures(1, &m.normal_texture_id);
        }
        if(rig.variant_weapon_tex) glDeleteTextures(1, &rig.variant_weapon_tex);
        rig = GltfRig{};
    }

    bool load_rig_from_file(GltfRig &rig, const char *filepath)
    {
        rig.attempted = true;
        rig.path = filepath;

        cgltf_options opts = {};
        cgltf_data *data = nullptr;
        if(cgltf_parse_file(&opts, filepath, &data) != cgltf_result_success)
            return false;

        if(cgltf_load_buffers(&opts, data, filepath) != cgltf_result_success)
        {
            cgltf_free(data);
            return false;
        }

        // Load materials
        rig.materials.resize(data->materials_count);
        for(cgltf_size i = 0; i < data->materials_count; i++)
        {
            const cgltf_material &sm = data->materials[i];
            Material &dm = rig.materials[i];
            dm.name = sm.name ? sm.name : "";
            if(sm.has_pbr_metallic_roughness)
            {
                std::memcpy(dm.base_color, sm.pbr_metallic_roughness.base_color_factor, sizeof(dm.base_color));
                dm.metallic  = sm.pbr_metallic_roughness.metallic_factor;
                dm.roughness = sm.pbr_metallic_roughness.roughness_factor;
                if(sm.pbr_metallic_roughness.base_color_texture.texture &&
                   sm.pbr_metallic_roughness.base_color_texture.texture->image)
                {
                    dm.texture_id = upload_image_texture(sm.pbr_metallic_roughness.base_color_texture.texture->image);
                }
                if(sm.pbr_metallic_roughness.metallic_roughness_texture.texture &&
                   sm.pbr_metallic_roughness.metallic_roughness_texture.texture->image)
                {
                    dm.mr_texture_id = upload_image_texture(sm.pbr_metallic_roughness.metallic_roughness_texture.texture->image);
                }
            }
            if(sm.normal_texture.texture && sm.normal_texture.texture->image)
            {
                dm.normal_texture_id = upload_image_texture(sm.normal_texture.texture->image);
                dm.normal_scale = (sm.normal_texture.scale > 0.0f) ? sm.normal_texture.scale : 1.0f;
            }
            std::memcpy(dm.emissive, sm.emissive_factor, sizeof(dm.emissive));
            dm.double_sided = sm.double_sided != 0;
        }

        // Load node hierarchy
        rig.nodes.resize(data->nodes_count);
        for(cgltf_size i = 0; i < data->nodes_count; i++)
        {
            const cgltf_node &sn = data->nodes[i];
            Node &dn = rig.nodes[i];
            dn.name = sn.name ? sn.name : "";
            dn.parent = find_node_index(data, sn.parent);
            for(cgltf_size c = 0; c < sn.children_count; c++)
            {
                int ci = find_node_index(data, sn.children[c]);
                if(ci >= 0) dn.children.push_back(ci);
            }
            if(sn.has_matrix)
            {
                dn.has_matrix = true;
                std::memcpy(dn.rest_mat.m, sn.matrix, sizeof(dn.rest_mat.m));
            }
            else
            {
                if(sn.has_translation) dn.rest_t = {sn.translation[0], sn.translation[1], sn.translation[2]};
                if(sn.has_rotation)    dn.rest_r = {sn.rotation[0], sn.rotation[1], sn.rotation[2], sn.rotation[3]};
                if(sn.has_scale)       dn.rest_s = {sn.scale[0], sn.scale[1], sn.scale[2]};
                dn.rest_mat = mat4_trs(dn.rest_t, dn.rest_r, dn.rest_s);
            }
            if(dn.name == "weapon")
                rig.weapon_node = int(i);
            else if(dn.name == "muzzle" || dn.name == "tag_muzzle")
                rig.muzzle_node = int(i);
            else if(dn.name == "bolt")
                rig.bolt_node = int(i);
            else if(dn.name == "bolt_knob")
                rig.bolt_knob_node = int(i);
            else if(dn.name == "hand_r")
                rig.hand_r_node = int(i);
            else if(dn.name == "hand_l")
                rig.hand_l_node = int(i);
            else if(dn.name == "hands")
                rig.hands_node = int(i);
        }

        // Skinning joints + inverse bind matrices (first skin if present)
        if(data->skins_count > 0)
        {
            const cgltf_skin &sk = data->skins[0];
            cgltf_size jc = std::min<cgltf_size>(sk.joints_count, kMaxBones);
            rig.joints.resize(jc);
            rig.inv_bind_mats.resize(jc);
            for(cgltf_size j = 0; j < jc; j++)
            {
                rig.joints[j] = find_node_index(data, sk.joints[j]);
                if(sk.inverse_bind_matrices && j < sk.inverse_bind_matrices->count)
                    cgltf_accessor_read_float(sk.inverse_bind_matrices, j, rig.inv_bind_mats[j].m, 16);
            }
        }

        // Load mesh primitives attached to nodes
        for(cgltf_size ni = 0; ni < data->nodes_count; ni++)
        {
            const cgltf_node &sn = data->nodes[ni];
            if(!sn.mesh) continue;
            const cgltf_mesh *mesh = sn.mesh;

            for(cgltf_size pi = 0; pi < mesh->primitives_count; pi++)
            {
                const cgltf_primitive &sp = mesh->primitives[pi];
                if(sp.type != cgltf_primitive_type_triangles) continue;

                const cgltf_accessor *acc_pos = nullptr;
                const cgltf_accessor *acc_norm = nullptr;
                const cgltf_accessor *acc_uv = nullptr;
                const cgltf_accessor *acc_col = nullptr;
                const cgltf_accessor *acc_jnt = nullptr;
                const cgltf_accessor *acc_wgt = nullptr;

                for(cgltf_size ai = 0; ai < sp.attributes_count; ai++)
                {
                    const cgltf_attribute &a = sp.attributes[ai];
                    if(a.type == cgltf_attribute_type_position && a.index == 0) acc_pos = a.data;
                    else if(a.type == cgltf_attribute_type_normal && a.index == 0) acc_norm = a.data;
                    else if(a.type == cgltf_attribute_type_texcoord && a.index == 0) acc_uv = a.data;
                    else if(a.type == cgltf_attribute_type_color && a.index == 0) acc_col = a.data;
                    else if(a.type == cgltf_attribute_type_joints && a.index == 0) acc_jnt = a.data;
                    else if(a.type == cgltf_attribute_type_weights && a.index == 0) acc_wgt = a.data;
                }
                if(!acc_pos || acc_pos->count == 0) continue;

                std::vector<Vertex> verts(acc_pos->count);
                for(cgltf_size vi = 0; vi < acc_pos->count; vi++)
                {
                    Vertex &v = verts[vi];
                    cgltf_accessor_read_float(acc_pos, vi, v.pos, 3);
                    if(acc_norm) cgltf_accessor_read_float(acc_norm, vi, v.norm, 3);
                    else { v.norm[0] = 0.0f; v.norm[1] = 1.0f; v.norm[2] = 0.0f; }
                    if(acc_uv) cgltf_accessor_read_float(acc_uv, vi, v.uv, 2);
                    else { v.uv[0] = 0.0f; v.uv[1] = 0.0f; }

                    if(acc_col)
                    {
                        float tmp[4] = {1.0f, 1.0f, 1.0f, 1.0f};
                        cgltf_accessor_read_float(acc_col, vi, tmp, 4);
                        std::memcpy(v.col, tmp, sizeof(v.col));
                    }
                    else
                    {
                        v.col[0] = v.col[1] = v.col[2] = v.col[3] = 1.0f;
                    }

                    if(acc_jnt && acc_wgt)
                    {
                        cgltf_uint jtmp[4] = {};
                        cgltf_accessor_read_uint(acc_jnt, vi, jtmp, 4);
                        for(int k = 0; k < 4; k++) v.joints[k] = float(jtmp[k]);
                        cgltf_accessor_read_float(acc_wgt, vi, v.weights, 4);
                    }
                    else
                    {
                        v.joints[0] = v.joints[1] = v.joints[2] = v.joints[3] = 0.0f;
                        v.weights[0] = 1.0f;
                        v.weights[1] = v.weights[2] = v.weights[3] = 0.0f;
                    }
                }

                std::vector<uint32_t> indices;
                if(sp.indices)
                {
                    indices.resize(sp.indices->count);
                    for(cgltf_size ii = 0; ii < sp.indices->count; ii++)
                        indices[ii] = uint32_t(cgltf_accessor_read_index(sp.indices, ii));
                }
                else
                {
                    indices.resize(acc_pos->count);
                    for(cgltf_size ii = 0; ii < acc_pos->count; ii++)
                        indices[ii] = uint32_t(ii);
                }

                Primitive gp;
                gp.index_count = GLsizei(indices.size());
                gp.material_index = find_material_index(data, sp.material);
                gp.fallback_node = int(ni);
                rig.total_tris += int(indices.size() / 3);

                glGenVertexArrays(1, &gp.vao);
                glGenBuffers(1, &gp.vbo);
                glGenBuffers(1, &gp.ebo);

                glBindVertexArray(gp.vao);
                glBindBuffer(GL_ARRAY_BUFFER, gp.vbo);
                glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(Vertex), verts.data(), GL_STATIC_DRAW);

                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gp.ebo);
                glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(uint32_t), indices.data(), GL_STATIC_DRAW);

                glEnableVertexAttribArray(0);
                glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, pos));
                glEnableVertexAttribArray(1);
                glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, norm));
                glEnableVertexAttribArray(2);
                glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, uv));
                glEnableVertexAttribArray(3);
                glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, col));
                glEnableVertexAttribArray(4);
                glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, joints));
                glEnableVertexAttribArray(5);
                glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, weights));

                glBindVertexArray(0);
                glBindBuffer(GL_ARRAY_BUFFER, 0);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

                rig.primitives.push_back(gp);
            }
        }

        // Load animations
        for(cgltf_size ai = 0; ai < data->animations_count; ai++)
        {
            const cgltf_animation &sa = data->animations[ai];
            AnimClip clip;
            clip.name = sa.name ? sa.name : ("anim_" + std::to_string(ai));
            for(cgltf_size ci = 0; ci < sa.channels_count; ci++)
            {
                const cgltf_animation_channel &sc = sa.channels[ci];
                if(!sc.sampler || !sc.target_node) continue;
                int ni = find_node_index(data, sc.target_node);
                if(ni < 0) continue;

                AnimChannel dc;
                dc.node_index = ni;
                if(sc.target_path == cgltf_animation_path_type_translation) dc.path = ANIM_PATH_T;
                else if(sc.target_path == cgltf_animation_path_type_rotation) dc.path = ANIM_PATH_R;
                else if(sc.target_path == cgltf_animation_path_type_scale) dc.path = ANIM_PATH_S;
                else continue;

                dc.step = (sc.sampler->interpolation == cgltf_interpolation_type_step);
                const cgltf_accessor *in_acc = sc.sampler->input;
                const cgltf_accessor *out_acc = sc.sampler->output;
                if(!in_acc || !out_acc || in_acc->count == 0 || out_acc->count < in_acc->count) continue;

                dc.times.resize(in_acc->count);
                for(cgltf_size k = 0; k < in_acc->count; k++)
                {
                    cgltf_accessor_read_float(in_acc, k, &dc.times[k], 1);
                    clip.duration = std::max(clip.duration, dc.times[k]);
                }

                int stride = (dc.path == ANIM_PATH_R) ? 4 : 3;
                dc.values.resize(out_acc->count * size_t(stride));
                for(cgltf_size k = 0; k < out_acc->count; k++)
                    cgltf_accessor_read_float(out_acc, k, &dc.values[k * size_t(stride)], stride);

                clip.channels.push_back(std::move(dc));
            }
            rig.clips.push_back(std::move(clip));
        }

        rig.clip_idle    = find_clip_ci(rig, "idle");
        rig.clip_ads     = find_clip_ci(rig, "ads");
        rig.clip_fire    = find_clip_ci(rig, "fire");
        rig.clip_reload  = find_clip_ci(rig, "reload");
        rig.clip_sprint  = find_clip_ci(rig, "sprint");
        rig.clip_draw    = find_clip_ci(rig, "draw");
        rig.clip_inspect = find_clip_ci(rig, "inspect");

        cgltf_free(data);
        rig.loaded = !rig.primitives.empty();
        if(rig.loaded)
        {
            clientlogf("glTF Viewmodel loaded: %s (%d tris, %d joints, %d clips)",
                       filepath, rig.total_tris, int(rig.joints.size()), int(rig.clips.size()));
        }
        return rig.loaded;
    }

    const char *weapon_glb_path(int weapon_type)
    {
        if(weapon_type < 0 || weapon_type >= NUMGUNS) return nullptr;
        static string buf[NUMGUNS];
        const char *name = (weapon_type == GUN_AKIMBO) ? "akimbo" : guns[weapon_type].modelname;
        formatstring(buf[weapon_type])("packages/models/weapons_glb/%s.glb", name);
        return buf[weapon_type];
    }

    GltfRig *get_or_load_rig(int weapon_type)
    {
        if(weapon_type < 0 || weapon_type >= NUMGUNS) return nullptr;
        GltfRig &rig = g_rigs[weapon_type];
        if(!rig.attempted)
        {
            const char *path = weapon_glb_path(weapon_type);
            if(path && fileexists(path, "rb"))
                load_rig_from_file(rig, path);
            else
                rig.attempted = true;
        }
        return rig.loaded ? &rig : nullptr;
    }

    void init_rest_pose(const GltfRig &rig, std::vector<PoseTRS> &out_pose)
    {
        out_pose.resize(rig.nodes.size());
        for(size_t i = 0; i < rig.nodes.size(); i++)
            out_pose[i] = {rig.nodes[i].rest_t, rig.nodes[i].rest_r, rig.nodes[i].rest_s};
    }

    void sample_clip_at(const AnimClip &clip, float time_sec, std::vector<PoseTRS> &pose)
    {
        for(const AnimChannel &ch : clip.channels)
        {
            if(ch.node_index < 0 || ch.node_index >= int(pose.size()) || ch.times.empty()) continue;
            const size_t n = ch.times.size();
            const int stride = (ch.path == ANIM_PATH_R) ? 4 : 3;

            size_t i0 = 0, i1 = 0;
            float frac = 0.0f;
            if(n == 1 || time_sec <= ch.times[0])
            {
                i0 = i1 = 0;
            }
            else if(time_sec >= ch.times[n - 1])
            {
                i0 = i1 = n - 1;
            }
            else
            {
                auto it = std::upper_bound(ch.times.begin(), ch.times.end(), time_sec);
                i1 = size_t(it - ch.times.begin());
                i0 = i1 - 1;
                float dt = ch.times[i1] - ch.times[i0];
                frac = (!ch.step && dt > 1e-6f) ? ((time_sec - ch.times[i0]) / dt) : 0.0f;
            }

            const float *v0 = &ch.values[i0 * size_t(stride)];
            const float *v1 = &ch.values[i1 * size_t(stride)];

            if(ch.path == ANIM_PATH_T)
                pose[ch.node_index].t = v3_lerp({v0[0], v0[1], v0[2]}, {v1[0], v1[1], v1[2]}, frac);
            else if(ch.path == ANIM_PATH_S)
                pose[ch.node_index].s = v3_lerp({v0[0], v0[1], v0[2]}, {v1[0], v1[1], v1[2]}, frac);
            else
                pose[ch.node_index].r = q_slerp({v0[0], v0[1], v0[2], v0[3]}, {v1[0], v1[1], v1[2], v1[3]}, frac);
        }
    }

    void blend_poses(const std::vector<PoseTRS> &a, const std::vector<PoseTRS> &b, float alpha, std::vector<PoseTRS> &out)
    {
        alpha = std::clamp(alpha, 0.0f, 1.0f);
        out.resize(a.size());
        for(size_t i = 0; i < a.size(); i++)
        {
            out[i].t = v3_lerp(a[i].t, b[i].t, alpha);
            out[i].r = q_slerp(a[i].r, b[i].r, alpha);
            out[i].s = v3_lerp(a[i].s, b[i].s, alpha);
        }
    }

    void compute_global_matrices(const GltfRig &rig, const std::vector<PoseTRS> &pose, std::vector<Mat4> &globals)
    {
        globals.resize(rig.nodes.size());
        std::vector<bool> done(rig.nodes.size(), false);

        auto eval = [&](auto &self, int idx) -> void {
            if(done[idx]) return;
            const Node &n = rig.nodes[idx];
            Mat4 local = n.has_matrix ? n.rest_mat : mat4_trs(pose[idx].t, pose[idx].r, pose[idx].s);
            if(n.parent >= 0)
            {
                self(self, n.parent);
                globals[idx] = mat4_mul(globals[n.parent], local);
            }
            else
            {
                globals[idx] = local;
            }
            done[idx] = true;
        };

        for(int i = 0; i < int(rig.nodes.size()); i++)
            eval(eval, i);
    }

    float smooth01(float x)
    {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }

    float smooth_range(float edge0, float edge1, float x)
    {
        return smooth01((x - edge0) / std::max(edge1 - edge0, 1e-4f));
    }

    float bell_pulse(float t, float center, float width)
    {
        float d = (t - center) / std::max(width, 1e-4f);
        return std::exp(-d * d);
    }

    float exp_lerp(float cur, float target, float rate, float dt)
    {
        if(dt <= 0.0f) return cur;
        return cur + (target - cur) * (1.0f - std::exp(-rate * dt));
    }

    Vec3 transform_point_trs(const PoseTRS &p, const Vec3 &v)
    {
        Mat4 m = mat4_trs(p.t, p.r, p.s);
        return {
            m.m[0] * v.x + m.m[4] * v.y + m.m[8]  * v.z + m.m[12],
            m.m[1] * v.x + m.m[5] * v.y + m.m[9]  * v.z + m.m[13],
            m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z + m.m[14]
        };
    }

    void apply_node_delta(std::vector<PoseTRS> &pose, int node_idx, const Vec3 &delta_t, const Quat &delta_r, float weight = 1.0f)
    {
        if(node_idx < 0 || node_idx >= int(pose.size()) || weight <= 1e-4f) return;
        float w = std::clamp(weight, 0.0f, 1.0f);
        PoseTRS &p = pose[node_idx];
        p.t.x += delta_t.x * w;
        p.t.y += delta_t.y * w;
        p.t.z += delta_t.z * w;
        Quat wr = q_slerp({0.0f, 0.0f, 0.0f, 1.0f}, delta_r, w);
        p.r = q_normalize(q_mul(p.r, wr));
    }

    // Keep hand_r holding the grip while hand_l performs weapon-specific reload choreography.
    void apply_reload_hand_choreography(const GltfRig &rig, const GltfViewmodelState &state, std::vector<PoseTRS> &pose)
    {
        if(rig.hand_l_node < 0 || rig.hand_l_node >= int(pose.size())) return;
        if(state.weapon_type == GUN_AKIMBO) return;

        const float p = std::clamp(state.reload_progress, 0.0f, 1.0f);
        const bool is_bolt = weapon_variant_is_bolt_action(player1, state.weapon_type);
        Vec3 dt = {0.0f, 0.0f, 0.0f};
        float yaw = 0.0f, pitch = 0.0f, roll = 0.0f;

        if(state.weapon_type == GUN_SHOTGUN)
        {
            float leave = smooth_range(0.04f, 0.16f, p) * (1.0f - smooth_range(0.70f, 0.80f, p));
            float shells = bell_pulse(p, 0.26f, 0.045f) + bell_pulse(p, 0.44f, 0.045f) + bell_pulse(p, 0.62f, 0.045f);
            float dip    = bell_pulse(p, 0.19f, 0.040f) + bell_pulse(p, 0.35f, 0.040f) + bell_pulse(p, 0.53f, 0.040f);
            float pump_back = bell_pulse(p, 0.83f, 0.042f);

            dt.x  = +0.008f * leave;
            dt.y  = -0.012f * leave - 0.065f * dip + 0.030f * shells;
            dt.z  = +0.145f * leave + 0.060f * pump_back;
            yaw   = -12.0f * leave;
            pitch =  24.0f * leave + 16.0f * shells - 12.0f * dip - 8.0f * pump_back;
            roll  =  26.0f * leave + 12.0f * shells;
        }
        else if(is_bolt)
        {
            // Mag swap in [0.04..0.52], then hand_l returns steady to forend while hand_r cycles the bolt.
            float mag_phase = smooth_range(0.04f, 0.14f, p) * (1.0f - smooth_range(0.44f, 0.52f, p));
            float mag_drop  = bell_pulse(p, 0.20f, 0.065f);
            float mag_fetch = bell_pulse(p, 0.31f, 0.055f);
            float mag_seat  = bell_pulse(p, 0.41f, 0.042f);

            dt.x  = +0.007f * mag_phase;
            dt.y  = -0.027f * mag_phase - 0.065f * mag_drop - 0.095f * mag_fetch + 0.024f * mag_seat;
            dt.z  = +0.090f * mag_phase + 0.012f * mag_drop;
            yaw   = -14.0f * mag_phase;
            pitch = -18.0f * mag_drop - 24.0f * mag_fetch + 16.0f * mag_seat;
            roll  =  22.0f * mag_phase + 14.0f * mag_seat;
        }
        else if(state.weapon_type == GUN_PISTOL)
        {
            float mag_phase   = smooth_range(0.04f, 0.15f, p) * (1.0f - smooth_range(0.60f, 0.68f, p));
            float mag_fetch   = bell_pulse(p, 0.32f, 0.085f);
            float mag_seat    = bell_pulse(p, 0.54f, 0.042f);
            float slide_phase = smooth_range(0.65f, 0.73f, p) * (1.0f - smooth_range(0.86f, 0.96f, p));
            float slide_pull  = bell_pulse(p, 0.78f, 0.038f);

            dt.x  = +0.018f * mag_phase - 0.024f * mag_fetch + 0.012f * slide_phase;
            dt.y  = -0.012f * mag_phase - 0.110f * mag_fetch + 0.024f * mag_seat + 0.042f * slide_phase;
            dt.z  = +0.010f * mag_phase - 0.015f * slide_phase + 0.038f * slide_pull;
            yaw   = -12.0f * mag_phase - 20.0f * slide_phase;
            pitch = -20.0f * mag_fetch + 18.0f * mag_seat - 12.0f * slide_pull;
            roll  =  18.0f * mag_phase + 28.0f * slide_phase;
        }
        else if(state.weapon_type == GUN_GRENADE)
        {
            float reach = bell_pulse(p, 0.25f, 0.12f);
            float pull  = bell_pulse(p, 0.55f, 0.16f);
            dt.x  = +0.048f * reach - 0.022f * pull;
            dt.y  = +0.018f * reach + 0.022f * pull;
            dt.z  = +0.035f * pull;
            yaw   = +12.0f * reach - 16.0f * pull;
            roll  = -12.0f * reach + 24.0f * pull;
        }
        else if(state.weapon_type == GUN_KNIFE)
        {
            float sweep = bell_pulse(p, 0.50f, 0.18f);
            dt.x  = +0.035f * sweep;
            dt.y  = +0.018f * sweep;
            dt.z  = -0.025f * sweep;
            yaw   =  18.0f * sweep;
            roll  = -18.0f * sweep;
        }
        else
        {
            // GUN_ASSAULT, semi-auto GUN_CARBINE, GUN_SUBGUN: mag drop/insert + charging handle rack
            float mag_phase  = smooth_range(0.04f, 0.15f, p) * (1.0f - smooth_range(0.58f, 0.68f, p));
            float mag_drop   = bell_pulse(p, 0.22f, 0.065f);
            float mag_fetch  = bell_pulse(p, 0.36f, 0.060f);
            float mag_seat   = bell_pulse(p, 0.54f, 0.042f);
            float rack_phase = smooth_range(0.64f, 0.72f, p) * (1.0f - smooth_range(0.86f, 0.96f, p));
            float rack_pull  = bell_pulse(p, 0.78f, 0.040f);

            float mag_dx = 0.004f, mag_dy = -0.054f, mag_dz = 0.080f;
            float ch_dx  = -0.006f, ch_dy = 0.044f, ch_dz = 0.125f, ch_pull = 0.045f;
            if(state.weapon_type == GUN_CARBINE)
            {
                mag_dx = 0.007f; mag_dy = -0.027f; mag_dz = 0.090f;
                ch_dx  = -0.005f; ch_dy = 0.040f; ch_dz = 0.105f; ch_pull = 0.042f;
            }
            else if(state.weapon_type == GUN_SUBGUN)
            {
                mag_dx = 0.008f; mag_dy = -0.060f; mag_dz = 0.056f;
                ch_dx  = -0.006f; ch_dy = 0.040f; ch_dz = 0.023f; ch_pull = 0.036f;
            }

            dt.x  = mag_dx * mag_phase + ch_dx * rack_phase;
            dt.y  = mag_dy * mag_phase - 0.060f * mag_drop - 0.090f * mag_fetch + 0.022f * mag_seat + ch_dy * rack_phase;
            dt.z  = mag_dz * mag_phase + ch_dz * rack_phase + ch_pull * rack_pull;
            yaw   = -14.0f * mag_phase - 18.0f * rack_phase;
            pitch = -16.0f * mag_drop - 22.0f * mag_fetch + 15.0f * mag_seat - 10.0f * rack_pull;
            roll  =  22.0f * mag_phase + 28.0f * rack_phase;
        }

        apply_node_delta(pose, rig.hand_l_node, dt, q_from_euler_deg(yaw, pitch, roll));
    }

    // Multi-stage grenade choreography: pin-pull -> cock/wind-up cook -> forceful throw -> follow-through.
    void apply_grenade_choreography(const GltfRig &rig, const GltfViewmodelState &state, std::vector<PoseTRS> &pose)
    {
        if(state.weapon_type != GUN_GRENADE) return;
        if(state.grenade_state == 1)
        {
            const float t = std::max(0.0f, state.grenade_stage_sec);
            // Stage 1: bring grenade toward center-chest & pull pin [0.00..0.44s]
            float pin_hold = smooth_range(0.00f, 0.12f, t) * (1.0f - smooth_range(0.28f, 0.46f, t));
            // Stage 2: cock back/right into athletic overhand throw poise [0.22s+]
            float w_cock   = smooth_range(0.22f, 0.50f, t);
            float tense    = smooth_range(0.35f, 0.95f, state.grenade_fuse_frac);
            float quiver   = std::sin(t * 28.0f) * 0.0012f * tense;

            Vec3 wpn_dt = {
                -0.018f * pin_hold + 0.036f * w_cock + quiver,
                +0.012f * pin_hold + 0.032f * w_cock + quiver * 0.7f,
                -0.010f * pin_hold + 0.046f * w_cock
            };
            Quat wpn_dr = q_from_euler_deg(
                10.0f * pin_hold - 18.0f * w_cock,
                 6.0f * pin_hold + 23.0f * w_cock,
                14.0f * pin_hold - 14.0f * w_cock
            );
            apply_node_delta(pose, rig.weapon_node, wpn_dt, wpn_dr);

            if(rig.hand_l_node >= 0 && rig.hand_l_node < int(pose.size()))
            {
                float reach = bell_pulse(t, 0.11f, 0.075f);
                float yank  = smooth_range(0.14f, 0.27f, t) * (1.0f - smooth_range(0.36f, 0.52f, t));
                float bal   = smooth_range(0.32f, 0.54f, t);
                Vec3 l_dt = {
                    +0.044f * reach - 0.068f * yank - 0.024f * bal,
                    +0.014f * reach + 0.022f * yank - 0.022f * bal,
                    +0.008f * reach + 0.036f * yank - 0.032f * bal
                };
                Quat l_dr = q_from_euler_deg(
                     12.0f * reach - 24.0f * yank + 14.0f * bal,
                    -12.0f * yank  +  8.0f * bal,
                    -14.0f * reach + 30.0f * yank - 10.0f * bal
                );
                apply_node_delta(pose, rig.hand_l_node, l_dt, l_dr);
            }
        }
        else if(state.grenade_state == 2)
        {
            const float throw_dur = state.weapon_changing ? 0.14f : 0.325f;
            const float u = std::clamp(state.grenade_stage_sec / throw_dur, 0.0f, 1.0f);
            // Continuous transition from cocked wind-up (u=0) -> release whip (u=0.28) -> downward exit (u=1.0)
            float w_fwd  = smooth_range(0.00f, 0.28f, u);
            float w_exit = smooth_range(0.28f, 0.92f, u);

            Vec3 c_t = { 0.036f,  0.032f,  0.046f};
            Vec3 r_t = {-0.022f,  0.006f, -0.095f};
            Vec3 e_t = {-0.055f, -0.155f, -0.045f};
            Vec3 wpn_dt = v3_lerp(v3_lerp(c_t, r_t, w_fwd), e_t, w_exit);

            float yaw   = (-18.0f + (14.0f - (-18.0f)) * w_fwd);
            yaw         = yaw + (22.0f - yaw) * w_exit;
            float pitch = (23.0f + (-26.0f - 23.0f) * w_fwd);
            pitch       = pitch + (-46.0f - pitch) * w_exit;
            float roll  = (-14.0f + (18.0f - (-14.0f)) * w_fwd);
            roll        = roll + (28.0f - roll) * w_exit;
            apply_node_delta(pose, rig.weapon_node, wpn_dt, q_from_euler_deg(yaw, pitch, roll));

            if(rig.hand_l_node >= 0 && rig.hand_l_node < int(pose.size()))
            {
                float w_drop = smooth_range(0.00f, 0.45f, u);
                Vec3 l_dt = v3_lerp({-0.024f, -0.022f, -0.032f}, {-0.052f, -0.085f, +0.034f}, w_drop);
                Quat l_dr = q_slerp(q_from_euler_deg(14.0f, 8.0f, -10.0f), q_from_euler_deg(-18.0f, -14.0f, 16.0f), w_drop);
                apply_node_delta(pose, rig.hand_l_node, l_dt, l_dr);
            }
        }
    }

    // Off-hand counter-motion for knife slash guard and quickmelee rifle-bash brace.
    void apply_action_offhand(const GltfRig &rig, const GltfViewmodelState &state, std::vector<PoseTRS> &pose)
    {
        if(rig.hand_l_node < 0 || rig.hand_l_node >= int(pose.size())) return;
        if(state.reloading || state.weapon_changing) return;

        if(state.weapon_type == GUN_KNIFE && (state.melee_active || (state.fire_age_sec >= 0.0f && state.fire_age_sec < 0.28f)))
        {
            float p = state.melee_active ? state.melee_progress : std::clamp(state.fire_age_sec / 0.26f, 0.0f, 1.0f);
            float kp = std::sin(p * 3.14159265f);
            Vec3 dt = {-0.030f * kp, -0.020f * kp, 0.044f * kp};
            apply_node_delta(pose, rig.hand_l_node, dt, q_from_euler_deg(-16.0f * kp, 10.0f * kp, 18.0f * kp));
        }
        else if(state.melee_active && state.melee_is_quick && state.weapon_type != GUN_AKIMBO && state.weapon_type != GUN_GRENADE)
        {
            float kp = std::sin(std::clamp(state.melee_progress, 0.0f, 1.0f) * 3.14159265f);
            Vec3 dt = {0.012f * kp, -0.012f * kp, -0.018f * kp};
            apply_node_delta(pose, rig.hand_l_node, dt, q_from_euler_deg(8.0f * kp, -6.0f * kp, -12.0f * kp));
        }
    }

    enum class AnimStance
    {
        None = 0,
        IdleOrAds,
        Sprint,
        Reload,
        Holster,
        Draw,
        Inspect,
        GrenadeCook,
        GrenadeThrow
    };

    struct HandAnimCache
    {
        int weapon_type = -1;
        AnimStance stance = AnimStance::None;
        std::vector<PoseTRS> last_base_pose;
        std::vector<PoseTRS> blend_from_pose;
        float blend_timer = 0.0f;
        float blend_duration = 0.0f;
        float bolt_hand_blend = 0.0f;
        Vec3  last_bolt_hand_dt = {0.0f, 0.0f, 0.0f};
        Quat  last_bolt_hand_dr = {0.0f, 0.0f, 0.0f, 1.0f};
        int last_render_millis = 0;
    };

    HandAnimCache g_hand_cache[2];
}

void gltf_viewmodel_preload()
{
    if(!gltfviewmodels) return;
    ensure_shader();
    for(int i = 0; i < NUMGUNS; i++)
        get_or_load_rig(i);
}

void gltf_viewmodel_shutdown()
{
    for(int i = 0; i < NUMGUNS; i++)
        destroy_rig(g_rigs[i]);
    g_hand_cache[0] = {};
    g_hand_cache[1] = {};
    if(g_white_tex) { glDeleteTextures(1, &g_white_tex); g_white_tex = 0; }
    if(g_shader)    { glDeleteProgram(g_shader); g_shader = 0; }
    g_shader_attempted = false;
    g_shader_ready = false;
}

bool gltf_viewmodel_has(int weapon_type)
{
    if(!gltfviewmodels) return false;
    if(!ensure_shader()) return false;
    return get_or_load_rig(weapon_type) != nullptr;
}

const char *gltf_viewmodel_active_clip_name()
{
    return g_active_clip_label.c_str();
}

int gltf_viewmodel_triangle_count(int weapon_type)
{
    GltfRig *r = get_or_load_rig(weapon_type);
    return r ? r->total_tris : 0;
}

int gltf_viewmodel_joint_count(int weapon_type)
{
    GltfRig *r = get_or_load_rig(weapon_type);
    return r ? int(r->joints.size()) : 0;
}

bool gltf_viewmodel_has_pbr_maps(int weapon_type)
{
    GltfRig *r = get_or_load_rig(weapon_type);
    if(!r) return false;
    for(const Material &m : r->materials)
        if(m.mr_texture_id || m.normal_texture_id) return true;
    return false;
}

bool gltf_viewmodel_render(const GltfViewmodelState &state)
{
    if(!gltfviewmodels || !ensure_shader()) return false;
    GltfRig *rig = get_or_load_rig(state.weapon_type);
    if(!rig || !rig->loaded) return false;

    const float time_sec = float(lastmillis) * 0.001f;

    // 1) Base stance: smooth blend between idle and true-center ADS clip
    std::vector<PoseTRS> pose_idle, pose_ads, pose_cur;
    init_rest_pose(*rig, pose_idle);
    if(rig->clip_idle >= 0)
    {
        const AnimClip &c = rig->clips[rig->clip_idle];
        float t = (c.duration > 1e-4f) ? std::fmod(time_sec, c.duration) : 0.0f;
        sample_clip_at(c, t, pose_idle);
    }

    if(rig->clip_ads >= 0 && state.ads_alpha > 0.001f)
    {
        init_rest_pose(*rig, pose_ads);
        const AnimClip &c = rig->clips[rig->clip_ads];
        float t = (c.duration > 1e-4f) ? std::fmod(time_sec, c.duration) : 0.0f;
        sample_clip_at(c, t, pose_ads);
        blend_poses(pose_idle, pose_ads, state.ads_alpha, pose_cur);
    }
    else
    {
        pose_cur = pose_idle;
    }

    g_active_clip_label = (state.ads_alpha > 0.5f) ? "ads" : "idle";

    // 2) Sprint carry override
    const bool grenade_busy = (state.weapon_type == GUN_GRENADE && (state.grenade_state == 1 || state.grenade_state == 2));
    if(rig->clip_sprint >= 0 && state.sprint_alpha > 0.001f && !state.reloading && !state.weapon_changing && !grenade_busy && !state.melee_active)
    {
        std::vector<PoseTRS> pose_sprint;
        init_rest_pose(*rig, pose_sprint);
        const AnimClip &c = rig->clips[rig->clip_sprint];
        float t = (c.duration > 1e-4f) ? std::fmod(time_sec, c.duration) : 0.0f;
        sample_clip_at(c, t, pose_sprint);
        blend_poses(pose_cur, pose_sprint, state.sprint_alpha, pose_cur);
        if(state.sprint_alpha > 0.35f) g_active_clip_label = "sprint";
    }

    // 3) Reload, grenade cook/throw/redraw, holster/draw, or inspect override
    AnimStance cur_stance = (state.sprint_alpha > 0.35f && rig->clip_sprint >= 0 && !grenade_busy && !state.melee_active)
        ? AnimStance::Sprint : AnimStance::IdleOrAds;
    if(state.reloading && rig->clip_reload >= 0)
    {
        std::vector<PoseTRS> pose_rel;
        init_rest_pose(*rig, pose_rel);
        const AnimClip &c = rig->clips[rig->clip_reload];
        float p = std::clamp(state.reload_progress, 0.0f, 1.0f);
        if(state.weapon_type == GUN_AKIMBO && !state.right_handed)
            p = std::clamp(p - 0.05f, 0.0f, 1.0f);
        sample_clip_at(c, p * c.duration, pose_rel);
        apply_reload_hand_choreography(*rig, state, pose_rel);
        float w = 1.0f;
        if(p < 0.08f) w = smooth01(p / 0.08f);
        else if(p > 0.90f) w = smooth01((1.0f - p) / 0.10f);
        blend_poses(pose_cur, pose_rel, w, pose_cur);
        g_active_clip_label = "reload";
        cur_stance = AnimStance::Reload;
    }
    else if(state.reloading)
    {
        apply_reload_hand_choreography(*rig, state, pose_cur);
        g_active_clip_label = "reload";
        cur_stance = AnimStance::Reload;
    }
    else if(grenade_busy)
    {
        apply_grenade_choreography(*rig, state, pose_cur);
        if(state.grenade_state == 1)
        {
            g_active_clip_label = (state.grenade_stage_sec < 0.42f) ? "pin_pull" : "cook";
            cur_stance = AnimStance::GrenadeCook;
        }
        else
        {
            g_active_clip_label = "throw";
            cur_stance = AnimStance::GrenadeThrow;
        }
    }
    else if(state.weapon_type == GUN_GRENADE && state.grenade_state == 3 && rig->clip_draw >= 0)
    {
        std::vector<PoseTRS> pose_draw;
        init_rest_pose(*rig, pose_draw);
        const AnimClip &c = rig->clips[rig->clip_draw];
        float p = std::clamp(state.grenade_redraw_progress, 0.0f, 1.0f);
        sample_clip_at(c, p * c.duration, pose_draw);
        blend_poses(pose_cur, pose_draw, 1.0f - smooth01(std::max(0.0f, (p - 0.84f) / 0.16f)), pose_cur);
        g_active_clip_label = "draw";
        cur_stance = AnimStance::Draw;
    }
    else if(state.weapon_changing && rig->clip_draw >= 0)
    {
        std::vector<PoseTRS> pose_draw;
        init_rest_pose(*rig, pose_draw);
        const AnimClip &c = rig->clips[rig->clip_draw];
        float ep = std::clamp(state.equip_progress, 0.0f, 1.0f);
        if(ep < 0.5f)
        {
            float hp = smooth01(ep * 2.0f);
            sample_clip_at(c, (1.0f - hp) * c.duration, pose_draw);
            float w = smooth_range(0.0f, 0.18f, ep);
            blend_poses(pose_cur, pose_draw, w, pose_cur);
            g_active_clip_label = "holster";
            cur_stance = AnimStance::Holster;
        }
        else
        {
            float dp = std::clamp((ep - 0.5f) * 2.0f, 0.0f, 1.0f);
            sample_clip_at(c, dp * c.duration, pose_draw);
            blend_poses(pose_cur, pose_draw, 1.0f - smooth01(std::max(0.0f, (dp - 0.84f) / 0.16f)), pose_cur);
            if(dp < 0.99f)
            {
                g_active_clip_label = "draw";
                cur_stance = AnimStance::Draw;
            }
        }
    }
    else if(state.inspecting && rig->clip_inspect >= 0)
    {
        std::vector<PoseTRS> pose_insp;
        init_rest_pose(*rig, pose_insp);
        const AnimClip &c = rig->clips[rig->clip_inspect];
        float p = std::clamp(state.inspect_progress, 0.0f, 1.0f);
        sample_clip_at(c, p * c.duration, pose_insp);
        float w = 1.0f;
        if(p < 0.10f) w = smooth01(p / 0.10f);
        else if(p > 0.88f) w = smooth01((1.0f - p) / 0.12f);
        blend_poses(pose_cur, pose_insp, w * (1.0f - state.ads_alpha) * (1.0f - state.sprint_alpha), pose_cur);
        g_active_clip_label = "inspect";
        cur_stance = AnimStance::Inspect;
    }

    // Smooth discrete stance transitions (e.g. cancelled reload/inspect, sprint -> reload)
    HandAnimCache &cache = g_hand_cache[state.right_handed ? 0 : 1];
    float dt = (state.dt_seconds > 0.0f)
        ? std::clamp(state.dt_seconds, 0.0f, 0.1f)
        : std::clamp(float(lastmillis - cache.last_render_millis) * 0.001f, 0.0f, 0.1f);
    if(cache.weapon_type != state.weapon_type ||
       cache.last_base_pose.size() != pose_cur.size() ||
       (lastmillis - cache.last_render_millis) > 250)
    {
        cache.weapon_type = state.weapon_type;
        cache.stance = cur_stance;
        cache.blend_timer = 0.0f;
        cache.blend_duration = 0.0f;
        cache.bolt_hand_blend = 0.0f;
        cache.last_bolt_hand_dt = {0.0f, 0.0f, 0.0f};
        cache.last_bolt_hand_dr = {0.0f, 0.0f, 0.0f, 1.0f};
    }
    else if(cur_stance != cache.stance)
    {
        // Fresh draw starts from lowered pose; cook->throw shares exact continuity at release.
        const bool skip_draw_blend = (cur_stance == AnimStance::Draw &&
            ((state.weapon_type == GUN_GRENADE && state.grenade_state == 3 && state.grenade_redraw_progress < 0.12f) ||
             (state.weapon_changing && state.equip_progress >= 0.5f && state.equip_progress < 0.54f)));
        const bool cook_to_throw = (cache.stance == AnimStance::GrenadeCook && cur_stance == AnimStance::GrenadeThrow);
        if(!skip_draw_blend && !cook_to_throw)
        {
            cache.blend_from_pose = cache.last_base_pose;
            cache.blend_duration = (cur_stance == AnimStance::Reload || cur_stance == AnimStance::GrenadeCook || cache.stance == AnimStance::Inspect) ? 0.10f : 0.14f;
            cache.blend_timer = cache.blend_duration;
        }
        cache.stance = cur_stance;
    }
    if(cache.blend_timer > 0.0f && cache.blend_from_pose.size() == pose_cur.size())
    {
        cache.blend_timer = std::max(0.0f, cache.blend_timer - dt);
        float alpha = (cache.blend_duration > 1e-5f) ? (1.0f - cache.blend_timer / cache.blend_duration) : 1.0f;
        blend_poses(cache.blend_from_pose, pose_cur, smooth01(alpha), pose_cur);
    }
    cache.last_base_pose = pose_cur;
    cache.last_render_millis = lastmillis;

    const bool is_bolt_action = weapon_variant_is_bolt_action(player1, state.weapon_type);

    // 4) Additive recoil/slide/bolt blowback from "fire" clip on top of idle or ADS!
    if(rig->clip_fire >= 0 && state.fire_age_sec >= 0.0f && !state.weapon_changing && state.weapon_type != GUN_GRENADE)
    {
        const AnimClip &cf = rig->clips[rig->clip_fire];
        if(state.fire_age_sec < cf.duration)
        {
            std::vector<PoseTRS> pose_fire_base, pose_fire_now;
            init_rest_pose(*rig, pose_fire_base);
            init_rest_pose(*rig, pose_fire_now);
            sample_clip_at(cf, 0.0f, pose_fire_base);
            sample_clip_at(cf, state.fire_age_sec, pose_fire_now);
            float ads_damp = 1.0f - 0.42f * state.ads_alpha;
            for(size_t i = 0; i < pose_cur.size(); i++)
            {
                // Bolt-action rifles use the manual post-shot bolt cycle rather than semi-auto bolt blowback
                if(is_bolt_action && rig->nodes[i].name == "bolt") continue;

                Vec3 dt = v3_sub(pose_fire_now[i].t, pose_fire_base[i].t);
                // Keep bolt/slide full travel even in ADS; damp whole-gun kick slightly
                bool is_mech = (rig->nodes[i].name == "bolt" || rig->nodes[i].name == "slide");
                float scale = is_mech ? 1.0f : ads_damp;
                pose_cur[i].t.x += dt.x * scale;
                pose_cur[i].t.y += dt.y * scale;
                pose_cur[i].t.z += dt.z * scale;

                Quat dr = q_mul(pose_fire_now[i].r, q_conj(pose_fire_base[i].r));
                Quat scaled_dr = q_slerp({0, 0, 0, 1}, dr, scale);
                pose_cur[i].r = q_normalize(q_mul(scaled_dr, pose_cur[i].r));
            }
            if(state.fire_age_sec < cf.duration * 0.6f) g_active_clip_label = "fire";
        }
    }

    // 4b) Procedural bolt-action ("ferrolho") cycle for bolt-action sniper/scout rifles
    float bolt_r = 0.0f, bolt_f = 0.0f, bolt_u = 0.0f;
    float bolt_yaw = 0.0f, bolt_pitch = 0.0f, bolt_roll = 0.0f;
    float bolt_pull = 0.0f, bolt_lift_deg = 0.0f;
    bool drove_bolt_hand = false;
    if(is_bolt_action && !state.weapon_changing)
    {
        const bool has_bolt_node = (rig->bolt_node >= 0 && rig->bolt_node < int(pose_cur.size()));
        if(gunplay_is_bolt_cycling())
        {
            gunplay_get_bolt_motion(bolt_r, bolt_f, bolt_u,
                                    bolt_yaw, bolt_pitch, bolt_roll,
                                    bolt_pull, bolt_lift_deg);
            if(has_bolt_node)
            {
                const Node &bn = rig->nodes[rig->bolt_node];
                float half_lift = bolt_lift_deg * 0.5f * kDegToRad;
                Quat lift_q = {0.0f, 0.0f, std::sin(half_lift), std::cos(half_lift)};
                pose_cur[rig->bolt_node].t = {bn.rest_t.x, bn.rest_t.y, bn.rest_t.z + bolt_pull};
                pose_cur[rig->bolt_node].r = q_normalize(q_mul(bn.rest_r, lift_q));

                if(rig->hand_r_node >= 0 && rig->hand_r_node < int(pose_cur.size()))
                {
                    Vec3 knob_local = (rig->bolt_knob_node >= 0 && rig->bolt_knob_node < int(rig->nodes.size()))
                        ? rig->nodes[rig->bolt_knob_node].rest_t
                        : Vec3{0.029f, -0.0055f, 0.018f};
                    Vec3 knob_in_weapon = transform_point_trs(pose_cur[rig->bolt_node], knob_local);
                    Vec3 hand_parent_t = (rig->hands_node >= 0 && rig->nodes[rig->hand_r_node].parent == rig->hands_node)
                        ? pose_cur[rig->hands_node].t
                        : Vec3{0.0f, 0.0f, 0.0f};
                    Vec3 target_palm = {
                        knob_in_weapon.x - hand_parent_t.x + 0.010f,
                        knob_in_weapon.y - hand_parent_t.y - 0.008f,
                        knob_in_weapon.z - hand_parent_t.z + 0.016f
                    };
                    Vec3 delta_t = v3_sub(target_palm, pose_cur[rig->hand_r_node].t);
                    Quat delta_r = q_from_euler_deg(14.0f, 20.0f - bolt_pull * 140.0f, -22.0f - bolt_lift_deg * 0.45f);
                    float hand_w = gunplay_bolt_hand_weight();

                    cache.bolt_hand_blend = hand_w;
                    cache.last_bolt_hand_dt = delta_t;
                    cache.last_bolt_hand_dr = delta_r;
                    apply_node_delta(pose_cur, rig->hand_r_node, delta_t, delta_r, hand_w);
                    drove_bolt_hand = true;
                }
            }
            if(!state.reloading) g_active_clip_label = "bolt";
        }
        else if(state.reloading && has_bolt_node)
        {
            // Keep manual bolt locked during mag swap before the reload bolt rack window starts
            const Node &bn = rig->nodes[rig->bolt_node];
            pose_cur[rig->bolt_node].t = bn.rest_t;
            pose_cur[rig->bolt_node].r = bn.rest_r;
        }
    }
    if(!drove_bolt_hand && cache.bolt_hand_blend > 0.001f)
    {
        cache.bolt_hand_blend = exp_lerp(cache.bolt_hand_blend, 0.0f, 18.0f, dt);
        if(cache.bolt_hand_blend < 0.002f)
            cache.bolt_hand_blend = 0.0f;
        else
            apply_node_delta(pose_cur, rig->hand_r_node, cache.last_bolt_hand_dt, cache.last_bolt_hand_dr, cache.bolt_hand_blend);
    }

    // 4c) Off-hand counter-motion for knife slash guard & quickmelee brace
    apply_action_offhand(*rig, state, pose_cur);

    // 5) Compute global node transforms & skin palette
    std::vector<Mat4> globals;
    compute_global_matrices(*rig, pose_cur, globals);

    std::array<Mat4, kMaxBones> bone_mats;
    const size_t num_joints = std::min<size_t>(rig->joints.size(), kMaxBones);
    for(size_t j = 0; j < num_joints; j++)
    {
        int ni = rig->joints[j];
        if(ni >= 0 && ni < int(globals.size()))
            bone_mats[j] = mat4_mul(globals[ni], rig->inv_bind_mats[j]);
    }

    // Procedural eye-space motion layer (gunplay_get_gltf_motion already handles ADS weighting & side symmetry)
    const float side = state.right_handed ? 1.0f : -1.0f;
    const float bolt_ads_damp = 1.0f - 0.30f * state.ads_alpha;
    Vec3 proc_t = {
        state.sway_right * 0.14f + bolt_r * 0.14f * bolt_ads_damp * side,
        state.sway_up    * 0.14f + bolt_u * 0.14f * bolt_ads_damp,
        -state.sway_forward * 0.14f - bolt_f * 0.14f * bolt_ads_damp
    };
    Quat proc_q = q_from_euler_deg(
        state.proc_yaw   + bolt_yaw   * 0.85f * bolt_ads_damp * side,
        state.proc_pitch + bolt_pitch * 0.85f * bolt_ads_damp,
        state.proc_roll  + bolt_roll  * 0.90f * bolt_ads_damp * side
    );
    Vec3 proc_s = {side, 1.0f, 1.0f};
    Mat4 model_mat = mat4_trs(proc_t, proc_q, proc_s);
    Mat4 proj_mat  = mat4_perspective(state.viewmodel_fov, state.aspect, 0.03f, 24.0f);

    Vec3 muzzle_eye = {0.08f * side + proc_t.x, -0.04f + proc_t.y, -0.55f + proc_t.z};
    if(rig->muzzle_node >= 0 && rig->muzzle_node < int(globals.size()))
    {
        const Mat4 &mm = globals[rig->muzzle_node];
        const float lx = mm.m[12], ly = mm.m[13], lz = mm.m[14];
        muzzle_eye = {
            model_mat.m[0] * lx + model_mat.m[4] * ly + model_mat.m[8]  * lz + model_mat.m[12],
            model_mat.m[1] * lx + model_mat.m[5] * ly + model_mat.m[9]  * lz + model_mat.m[13],
            model_mat.m[2] * lx + model_mat.m[6] * ly + model_mat.m[10] * lz + model_mat.m[14]
        };
    }

    // Preserve fixed-function GL state cleanly while rendering GLSL viewmodel
    glUseProgram(g_shader);
    glUniformMatrix4fv(u_proj, 1, GL_FALSE, proj_mat.m);
    glUniformMatrix4fv(u_model, 1, GL_FALSE, model_mat.m);
    if(u_bones >= 0)
    {
        if(num_joints > 0)
            glUniformMatrix4fv(u_bones, GLsizei(num_joints), GL_FALSE, bone_mats[0].m);
        else
            glUniformMatrix4fv(u_bones, 1, GL_FALSE, bone_mats[0].m);
    }

    glUniform3f(u_sector_light, state.sector_r, state.sector_g, state.sector_b);
    glUniform3f(u_muzzle_pos, muzzle_eye.x, muzzle_eye.y, muzzle_eye.z);
    glUniform1f(u_muzzle_light, state.muzzle_flash ? 1.0f : 0.0f);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthRange(0.0, 0.08);
    glDisable(GL_BLEND);
    glFrontFace(state.right_handed ? GL_CCW : GL_CW);
    glCullFace(GL_BACK);
    glEnable(GL_CULL_FACE);

    if(state.variant_index > 0 && state.variant_model_dir && state.variant_model_dir[0])
    {
        if(rig->variant_tex_dir != state.variant_model_dir)
        {
            if(rig->variant_weapon_tex)
            {
                glDeleteTextures(1, &rig->variant_weapon_tex);
                rig->variant_weapon_tex = 0;
            }
            string skin_path;
            formatstring(skin_path)("packages/models/weapons/%s/skin_weapon.jpg", state.variant_model_dir);
            rig->variant_weapon_tex = upload_image_path(skin_path);
            if(!rig->variant_weapon_tex)
            {
                formatstring(skin_path)("packages/models/weapons/%s/skin_weapon.png", state.variant_model_dir);
                rig->variant_weapon_tex = upload_image_path(skin_path);
            }
            rig->variant_tex_dir = state.variant_model_dir;
        }
    }

    if(u_tex >= 0) glUniform1i(u_tex, 0);
    if(u_mr_tex >= 0) glUniform1i(u_mr_tex, 1);
    if(u_norm_tex >= 0) glUniform1i(u_norm_tex, 2);

    for(const Primitive &p : rig->primitives)
    {
        Material mat;
        if(p.material_index >= 0 && p.material_index < int(rig->materials.size()))
            mat = rig->materials[p.material_index];

        if(mat.double_sided) glDisable(GL_CULL_FACE);
        else glEnable(GL_CULL_FACE);

        glUniform4fv(u_base_color, 1, mat.base_color);
        glUniform3fv(u_emissive, 1, mat.emissive);
        glUniform2f(u_pbr, mat.metallic, mat.roughness);

        GLuint albedo_tex = mat.texture_id;
        if(state.variant_index > 0 && rig->variant_weapon_tex && is_weapon_material_name(mat.name))
            albedo_tex = rig->variant_weapon_tex;

        glActiveTexture(GL_TEXTURE0);
        if(albedo_tex)
        {
            glBindTexture(GL_TEXTURE_2D, albedo_tex);
            glUniform1i(u_has_tex, 1);
        }
        else
        {
            glBindTexture(GL_TEXTURE_2D, g_white_tex);
            glUniform1i(u_has_tex, 0);
        }

        glActiveTexture(GL_TEXTURE1);
        if(mat.mr_texture_id)
        {
            glBindTexture(GL_TEXTURE_2D, mat.mr_texture_id);
            if(u_has_mr_tex >= 0) glUniform1i(u_has_mr_tex, 1);
        }
        else
        {
            glBindTexture(GL_TEXTURE_2D, 0);
            if(u_has_mr_tex >= 0) glUniform1i(u_has_mr_tex, 0);
        }

        glActiveTexture(GL_TEXTURE2);
        if(mat.normal_texture_id)
        {
            glBindTexture(GL_TEXTURE_2D, mat.normal_texture_id);
            if(u_has_norm_tex >= 0) glUniform1i(u_has_norm_tex, 1);
            if(u_norm_scale >= 0) glUniform1f(u_norm_scale, mat.normal_scale);
        }
        else
        {
            glBindTexture(GL_TEXTURE_2D, 0);
            if(u_has_norm_tex >= 0) glUniform1i(u_has_norm_tex, 0);
        }

        glBindVertexArray(p.vao);
        glDrawElements(GL_TRIANGLES, p.index_count, GL_UNSIGNED_INT, nullptr);
    }

    // Restore AssaultCube fixed-function culling, texture units & shader bindings
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glFrontFace(GL_CCW);
    glCullFace(GL_FRONT);
    glEnable(GL_CULL_FACE);
    glDepthRange(0.0, 1.0);
    glDepthFunc(GL_LESS);

    return true;
}
