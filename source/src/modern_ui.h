#pragma once

class playerent;

void modern_ui_init_fonts(int screen_h);
void modern_ui_shutdown();
void modern_ui_apply_theme();
void modern_ui_open_options(int tab_index = 0);

bool modern_ui_is_enabled();
bool modern_ui_hud_active();
bool modern_ui_handles_curmenu();
bool modern_ui_menu_interactive();
bool modern_ui_needs_imgui_frame();

void modern_ui_push_kill(const playerent *actor, const playerent *victim, int gun, bool headshot_or_gib);
void modern_ui_push_damage(const vec &attacker_pos, int damage, bool had_armour);
void modern_ui_render(int drawable_w, int drawable_h);

#ifdef IMGUI_VERSION
ImFont *modern_ui_font_body();
ImFont *modern_ui_font_display();
ImFont *modern_ui_font_mono();
ImFont *modern_ui_font_small();
float   modern_ui_get_scale();
float   modern_ui_font_base_scale();
bool    modern_ui_draw_action_button(const char *label, float width = 0.0f, bool primary = false);
void    modern_ui_draw_section_header(const char *label);
void    modern_ui_draw_frametime_sparkline(const char *id, const float *values, int count, float height, float max_ref_ms);
void    modern_ui_draw_keyvalue_row(const char *label, const char *value, bool highlight = false);
#endif
