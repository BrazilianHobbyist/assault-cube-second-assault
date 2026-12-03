#include <algorithm>
#include <cmath>
#include <cstring>

#include <glad/glad.h>

#include "cube.h"
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#ifdef clamp
#undef clamp
#endif

#include "world_shader.h"

VARP(modernshader, 0, 1, 1);
FVARP(world_dlights_hdr, 0.0f, 1.65f, 4.0f);
FVARP(world_microrelief, 0.0f, 0.55f, 1.5f);
FVARP(model_rimlight, 0.0f, 0.42f, 1.5f);

namespace
{
    constexpr int kMaxDynLights = 16;

    bool g_init_attempted = false;
    bool g_supported = false;
    bool g_char_pass = false;

    GLuint g_world_prog = 0;
    GLuint g_model_prog = 0;

    // Frame state synced once per frame in world_shader_begin_frame()
    float g_light_pos_eye[kMaxDynLights * 4] = {};
    float g_light_col_int[kMaxDynLights * 4] = {};
    int   g_num_lights = 0;
    float g_fog_start = 32.0f;
    float g_fog_end = 256.0f;
    float g_fog_col[3] = { 0.5f, 0.5f, 0.5f };

    // Cached uniforms: World
    GLint uw_diffuse = -1;
    GLint uw_fog_params = -1;
    GLint uw_fog_color = -1;
    GLint uw_num_lights = -1;
    GLint uw_dlight_hdr = -1;
    GLint uw_microrelief = -1;
    GLint uw_light_pos = -1;
    GLint uw_light_col = -1;

    // Cached uniforms: Model / Character
    GLint um_diffuse = -1;
    GLint um_fog_params = -1;
    GLint um_fog_color = -1;
    GLint um_num_lights = -1;
    GLint um_dlight_hdr = -1;
    GLint um_rim_strength = -1;
    GLint um_translucent = -1;
    GLint um_light_pos = -1;
    GLint um_light_col = -1;

    const char *kCompatVertexShader = R"GLSL(#version 330 compatibility
out vec3 v_eye;
out vec2 v_uv;
out vec4 v_color;

void main()
{
    vec4 eye = gl_ModelViewMatrix * gl_Vertex;
    v_eye = eye.xyz;
    v_uv = gl_MultiTexCoord0.xy;
    v_color = gl_Color;
    gl_Position = gl_ProjectionMatrix * eye;
}
)GLSL";

    const char *kWorldFragmentShader = R"GLSL(#version 330 compatibility
in vec3 v_eye;
in vec2 v_uv;
in vec4 v_color;
out vec4 frag_color;

uniform sampler2D u_diffuse;
uniform vec2  u_fog_params;    // x=fog_start, y=fog_end
uniform vec3  u_fog_color;
uniform int   u_num_lights;
uniform float u_dlight_hdr;
uniform float u_microrelief;
uniform vec4  u_light_pos[16]; // xyz=eye pos, w=radius
uniform vec4  u_light_col[16]; // rgb=color, a=intensity

vec3 compute_lights(vec3 P, vec3 N, vec3 V, float spec_mask)
{
    vec3 acc = vec3(0.0);
    for(int i = 0; i < 16; i++)
    {
        if(i >= u_num_lights) break;
        vec3 Lvec = u_light_pos[i].xyz - P;
        float dist = length(Lvec);
        float rad = max(u_light_pos[i].w, 1.5);
        if(dist >= rad) continue;

        vec3 L = Lvec / max(dist, 1e-4);
        float edge = clamp(1.0 - dist / rad, 0.0, 1.0);
        float att = (edge * edge) / (1.0 + 0.045 * dist * dist);

        float ndl = max(dot(N, L), 0.0);
        float wrap = 0.22 + 0.78 * ndl;

        vec3 H = normalize(L + V);
        float spec = pow(max(dot(N, H), 0.0), 28.0) * spec_mask * u_microrelief;

        vec3 lcol = u_light_col[i].rgb * (u_light_col[i].a * u_dlight_hdr * att);
        acc += lcol * (wrap + spec);
    }
    return acc;
}

void main()
{
    vec4 tex = texture(u_diffuse, v_uv);
    vec3 base = tex.rgb * v_color.rgb * 2.0;

    float dist = length(v_eye);
    vec3 V = (dist > 1e-4) ? (-v_eye / dist) : vec3(0.0, 0.0, 1.0);

    vec3 dpx = dFdx(v_eye);
    vec3 dpy = dFdy(v_eye);
    vec3 Ng = cross(dpx, dpy);
    float nl = length(Ng);
    vec3 N = (nl > 1e-6) ? (Ng / nl) : V;
    if(dot(N, V) < 0.0) N = -N;

    // Scale-invariant screen-space luminance micro-relief, faded near camera & far distances
    float luma_tex = dot(tex.rgb, vec3(0.299, 0.587, 0.114));
    vec3 Np = N;
    float near_smooth = smoothstep(1.25, 3.0, dist);
    float relief_fade = u_microrelief * near_smooth * (1.0 - smoothstep(16.0, 62.0, dist));
    float dpx_len = length(dpx);
    float dpy_len = length(dpy);
    if(relief_fade > 0.005 && dpx_len > 1e-5 && dpy_len > 1e-5)
    {
        vec3 T = dpx / dpx_len;
        vec3 B = dpy / dpy_len;
        float dHx = clamp(dFdx(luma_tex), -0.22, 0.22);
        float dHy = clamp(dFdy(luma_tex), -0.22, 0.22);
        Np = normalize(N - (T * dHx + B * dHy) * (relief_fade * 0.45));
    }

    // Subtle directional relief + smooth geometric Fresnel sheen (near-faded for clean wall corners)
    vec3 light_dir = normalize(vec3(0.28, 0.72, 0.63));
    float relief_mod = mix(1.0, 0.95 + 0.10 * clamp(dot(Np, light_dir) * 0.5 + 0.5, 0.0, 1.0), clamp(relief_fade, 0.0, 1.0));
    float fresnel = pow(1.0 - max(dot(N, V), 0.0), 4.0) * 0.055 * relief_fade * (0.25 + dot(v_color.rgb, vec3(0.333)));

    vec3 col = base * relief_mod + base * fresnel;

    if(u_num_lights > 0 && u_dlight_hdr > 0.001)
    {
        float spec_mask = 0.14 + 0.42 * luma_tex;
        vec3 dl = compute_lights(v_eye, Np, V, spec_mask);
        col += base * dl + dl * 0.12;
    }

    float fog_f = clamp((u_fog_params.y - dist) / max(u_fog_params.y - u_fog_params.x, 1.0), 0.0, 1.0);
    col = mix(u_fog_color, col, fog_f);

    frag_color = vec4(max(col, vec3(0.0)), tex.a * v_color.a);
}
)GLSL";

    const char *kModelFragmentShader = R"GLSL(#version 330 compatibility
in vec3 v_eye;
in vec2 v_uv;
in vec4 v_color;
out vec4 frag_color;

uniform sampler2D u_diffuse;
uniform vec2  u_fog_params;    // x=fog_start, y=fog_end
uniform vec3  u_fog_color;
uniform int   u_num_lights;
uniform float u_dlight_hdr;
uniform float u_rim_strength;
uniform float u_translucent;
uniform vec4  u_light_pos[16]; // xyz=eye pos, w=radius
uniform vec4  u_light_col[16]; // rgb=color, a=intensity

void main()
{
    vec4 tex = texture(u_diffuse, v_uv);
    float alpha = tex.a * v_color.a;
    if(u_translucent < 0.5 && tex.a < 0.02) discard;

    vec3 base = tex.rgb * v_color.rgb * 2.0;

    float dist = length(v_eye);
    vec3 V = (dist > 1e-4) ? (-v_eye / dist) : vec3(0.0, 0.0, 1.0);

    vec3 Ng = cross(dFdx(v_eye), dFdy(v_eye));
    float nl = length(Ng);
    vec3 N = (nl > 1e-6) ? (Ng / nl) : V;
    if(dot(N, V) < 0.0) N = -N;

    // Gentle hemisphere shading (does not darken base shadows, adds subtle depth cues)
    float hemi = 0.94 + 0.10 * clamp(N.y, -1.0, 1.0);
    vec3 col = base * hemi;

    // Per-pixel HDR dynamic point lights on props & characters
    if(u_num_lights > 0 && u_dlight_hdr > 0.001)
    {
        float luma_tex = dot(tex.rgb, vec3(0.299, 0.587, 0.114));
        for(int i = 0; i < 16; i++)
        {
            if(i >= u_num_lights) break;
            vec3 Lvec = u_light_pos[i].xyz - v_eye;
            float ldist = length(Lvec);
            float rad = max(u_light_pos[i].w, 1.5);
            if(ldist >= rad) continue;

            vec3 L = Lvec / max(ldist, 1e-4);
            float edge = clamp(1.0 - ldist / rad, 0.0, 1.0);
            float att = (edge * edge) / (1.0 + 0.045 * ldist * ldist);
            float wrap = 0.30 + 0.70 * max(dot(N, L), 0.0);
            vec3 H = normalize(L + V);
            float spec = pow(max(dot(N, H), 0.0), 22.0) * (0.18 + 0.35 * luma_tex);
            vec3 lcol = u_light_col[i].rgb * (u_light_col[i].a * u_dlight_hdr * att);
            col += base * lcol * wrap + lcol * spec * 0.25;
        }
    }

    // Subtle tactical rim-light on characters (improves silhouette separation in dark corridors)
    if(u_rim_strength > 0.001)
    {
        float rim = pow(1.0 - max(dot(N, V), 0.0), 3.0) * u_rim_strength;
        float lit = 0.35 + 0.65 * clamp(dot(v_color.rgb, vec3(0.333)), 0.0, 1.0);
        float rim_fade = 1.0 - smoothstep(40.0, 110.0, dist);
        col += vec3(0.76, 0.86, 1.0) * (rim * lit * rim_fade * 0.55);
    }

    float fog_f = clamp((u_fog_params.y - dist) / max(u_fog_params.y - u_fog_params.x, 1.0), 0.0, 1.0);
    col = mix(u_fog_color, col, fog_f);

    frag_color = vec4(max(col, vec3(0.0)), alpha);
}
)GLSL";

    GLuint compile_shader(GLenum type, const char *src, const char *label)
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
            clientlogf("WorldShader (%s) compile error: %s", label, logbuf);
            glDeleteShader(s);
            return 0;
        }
        return s;
    }

    GLuint link_program(GLuint vs, const char *fs_src, const char *label)
    {
        GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_src, label);
        if(!fs) return 0;
        GLuint p = glCreateProgram();
        glAttachShader(p, vs);
        glAttachShader(p, fs);
        glLinkProgram(p);
        glDeleteShader(fs);
        GLint ok = 0;
        glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if(!ok)
        {
            char logbuf[1024] = {};
            glGetProgramInfoLog(p, sizeof(logbuf) - 1, NULL, logbuf);
            clientlogf("WorldShader (%s) link error: %s", label, logbuf);
            glDeleteProgram(p);
            return 0;
        }
        return p;
    }

    bool init_shaders()
    {
        if(g_init_attempted) return g_supported;
        g_init_attempted = true;

        if(GLVersion.major < 3 || (GLVersion.major == 3 && GLVersion.minor < 3))
        {
            clientlogf("WorldShader disabled: requires OpenGL 3.3+, got %d.%d", GLVersion.major, GLVersion.minor);
            return false;
        }
        if(!glCreateProgram || !glUseProgram || !glUniform4fv)
        {
            clientlogf("WorldShader disabled: GL shader entrypoints missing");
            return false;
        }

        GLuint vs = compile_shader(GL_VERTEX_SHADER, kCompatVertexShader, "vs");
        if(!vs) return false;

        g_world_prog = link_program(vs, kWorldFragmentShader, "world_fs");
        g_model_prog = link_program(vs, kModelFragmentShader, "model_fs");
        glDeleteShader(vs);

        if(!g_world_prog || !g_model_prog)
        {
            world_shader_shutdown();
            g_init_attempted = true;
            return false;
        }

        uw_diffuse     = glGetUniformLocation(g_world_prog, "u_diffuse");
        uw_fog_params  = glGetUniformLocation(g_world_prog, "u_fog_params");
        uw_fog_color   = glGetUniformLocation(g_world_prog, "u_fog_color");
        uw_num_lights  = glGetUniformLocation(g_world_prog, "u_num_lights");
        uw_dlight_hdr  = glGetUniformLocation(g_world_prog, "u_dlight_hdr");
        uw_microrelief = glGetUniformLocation(g_world_prog, "u_microrelief");
        uw_light_pos   = glGetUniformLocation(g_world_prog, "u_light_pos[0]");
        uw_light_col   = glGetUniformLocation(g_world_prog, "u_light_col[0]");

        um_diffuse      = glGetUniformLocation(g_model_prog, "u_diffuse");
        um_fog_params   = glGetUniformLocation(g_model_prog, "u_fog_params");
        um_fog_color    = glGetUniformLocation(g_model_prog, "u_fog_color");
        um_num_lights   = glGetUniformLocation(g_model_prog, "u_num_lights");
        um_dlight_hdr   = glGetUniformLocation(g_model_prog, "u_dlight_hdr");
        um_rim_strength = glGetUniformLocation(g_model_prog, "u_rim_strength");
        um_translucent  = glGetUniformLocation(g_model_prog, "u_translucent");
        um_light_pos    = glGetUniformLocation(g_model_prog, "u_light_pos[0]");
        um_light_col    = glGetUniformLocation(g_model_prog, "u_light_col[0]");

        g_supported = true;
        clientlogf("WorldShader initialized: GLSL 330 compatibility (16 HDR dlights + micro-relief + character rim)");
        return true;
    }
}

void world_shader_shutdown()
{
    if(g_world_prog) { glDeleteProgram(g_world_prog); g_world_prog = 0; }
    if(g_model_prog) { glDeleteProgram(g_model_prog); g_model_prog = 0; }
    g_init_attempted = false;
    g_supported = false;
    g_char_pass = false;
    g_num_lights = 0;
}

void world_shader_begin_frame(const float *mv_mat16, float fog_start, float fog_end, float fog_r, float fog_g, float fog_b)
{
    g_fog_start = fog_start;
    g_fog_end = fog_end;
    g_fog_col[0] = fog_r;
    g_fog_col[1] = fog_g;
    g_fog_col[2] = fog_b;
    g_num_lights = 0;

    if(!modernshader || !mv_mat16) return;
    if(!init_shaders()) return;

    float w_pos_rad[kMaxDynLights * 4] = {};
    float w_col_int[kMaxDynLights * 4] = {};
    const int n = worldlight_collect_active(w_pos_rad, w_col_int, kMaxDynLights);
    g_num_lights = std::min(n, kMaxDynLights);

    for(int i = 0; i < g_num_lights; i++)
    {
        const float lx = w_pos_rad[i * 4 + 0];
        const float ly = w_pos_rad[i * 4 + 1];
        const float lz = w_pos_rad[i * 4 + 2];
        const float lr = w_pos_rad[i * 4 + 3];

        // OpenGL column-major mv_mat16 * (lx, ly, lz, 1)
        g_light_pos_eye[i * 4 + 0] = mv_mat16[0] * lx + mv_mat16[4] * ly + mv_mat16[8]  * lz + mv_mat16[12];
        g_light_pos_eye[i * 4 + 1] = mv_mat16[1] * lx + mv_mat16[5] * ly + mv_mat16[9]  * lz + mv_mat16[13];
        g_light_pos_eye[i * 4 + 2] = mv_mat16[2] * lx + mv_mat16[6] * ly + mv_mat16[10] * lz + mv_mat16[14];
        g_light_pos_eye[i * 4 + 3] = lr;

        g_light_col_int[i * 4 + 0] = w_col_int[i * 4 + 0];
        g_light_col_int[i * 4 + 1] = w_col_int[i * 4 + 1];
        g_light_col_int[i * 4 + 2] = w_col_int[i * 4 + 2];
        g_light_col_int[i * 4 + 3] = w_col_int[i * 4 + 3];
    }
}

bool world_shader_begin_world()
{
    if(!modernshader) return false;
    if(!init_shaders() || !g_world_prog) return false;

    glUseProgram(g_world_prog);
    if(uw_diffuse >= 0)     glUniform1i(uw_diffuse, 0);
    if(uw_fog_params >= 0)  glUniform2f(uw_fog_params, g_fog_start, g_fog_end);
    if(uw_fog_color >= 0)   glUniform3fv(uw_fog_color, 1, g_fog_col);
    if(uw_num_lights >= 0)  glUniform1i(uw_num_lights, g_num_lights);
    if(uw_dlight_hdr >= 0)  glUniform1f(uw_dlight_hdr, world_dlights_hdr);
    if(uw_microrelief >= 0) glUniform1f(uw_microrelief, world_microrelief);
    if(g_num_lights > 0)
    {
        if(uw_light_pos >= 0) glUniform4fv(uw_light_pos, g_num_lights, g_light_pos_eye);
        if(uw_light_col >= 0) glUniform4fv(uw_light_col, g_num_lights, g_light_col_int);
    }
    return true;
}

bool world_shader_begin_model(bool is_character, bool is_translucent)
{
    if(!modernshader) return false;
    if(!init_shaders() || !g_model_prog) return false;

    glUseProgram(g_model_prog);
    if(um_diffuse >= 0)      glUniform1i(um_diffuse, 0);
    if(um_fog_params >= 0)   glUniform2f(um_fog_params, g_fog_start, g_fog_end);
    if(um_fog_color >= 0)    glUniform3fv(um_fog_color, 1, g_fog_col);
    if(um_num_lights >= 0)   glUniform1i(um_num_lights, g_num_lights);
    if(um_dlight_hdr >= 0)   glUniform1f(um_dlight_hdr, world_dlights_hdr);
    if(um_rim_strength >= 0) glUniform1f(um_rim_strength, is_character ? model_rimlight : 0.0f);
    if(um_translucent >= 0)  glUniform1f(um_translucent, is_translucent ? 1.0f : 0.0f);
    if(g_num_lights > 0)
    {
        if(um_light_pos >= 0) glUniform4fv(um_light_pos, g_num_lights, g_light_pos_eye);
        if(um_light_col >= 0) glUniform4fv(um_light_col, g_num_lights, g_light_col_int);
    }
    return true;
}

void world_shader_end()
{
    if(glUseProgram) glUseProgram(0);
}

void world_shader_set_character_pass(bool enabled) { g_char_pass = enabled; }
bool world_shader_in_character_pass()              { return g_char_pass; }
bool world_shader_is_supported()                   { return g_supported; }
bool world_shader_is_active()                      { return modernshader != 0 && g_supported; }
int  world_shader_active_dlights()                 { return g_num_lights; }
