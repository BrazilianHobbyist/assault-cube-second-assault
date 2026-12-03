#ifndef __DEVUI_H__
#define __DEVUI_H__

struct SDL_Window;
union SDL_Event;
typedef void *SDL_GLContext;

extern int devoverlay;

void devui_init(SDL_Window *window, SDL_GLContext gl_context);
void devui_shutdown();
bool devui_is_open();
void devui_toggle();
bool devui_process_event(const SDL_Event *event);
bool devui_wants_mouse();
bool devui_wants_keyboard();
void devui_render(int drawable_w, int drawable_h);

#endif
