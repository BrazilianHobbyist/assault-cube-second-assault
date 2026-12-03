#pragma once

// Collects up to max_lights active dynamic point lights from worldlight.cpp.
// out_pos_rad4 stores (x, y, z, radius), out_col_int4 stores (r, g, b, intensity).
int worldlight_collect_active(float *out_pos_rad4, float *out_col_int4, int max_lights);

void world_shader_shutdown();

// Syncs active dynamic lights to eye-space using the current world ModelView matrix and updates fog state.
void world_shader_begin_frame(const float *mv_mat16, float fog_start, float fog_end, float fog_r, float fog_g, float fog_b);

// Binds the GLSL 330 world shader for renderstrips(). Returns true if bound (caller must call world_shader_end()).
bool world_shader_begin_world();

// Binds the GLSL 330 model/character shader for textured model batches. Returns true if bound.
bool world_shader_begin_model(bool is_character, bool is_translucent);

void world_shader_end();

void world_shader_set_character_pass(bool enabled);
bool world_shader_in_character_pass();

bool world_shader_is_supported();
bool world_shader_is_active();
int  world_shader_active_dlights();
