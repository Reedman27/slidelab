#ifndef SLIDELAB_UI_H
#define SLIDELAB_UI_H
#include <stddef.h>
#include <SDL_ttf.h>   /* TTF_Font: use the library's own declaration; its hidden struct tag
                          changed between SDL2_ttf versions (_TTF_Font -> TTF_Font), so a
                          hand-written forward declaration breaks the build on newer systems. */
#include "app.h"

struct SDL_Window; struct SDL_Renderer;

enum { UI_FONT_SMALL, UI_FONT_NORMAL, UI_FONT_LARGE, UI_FONT_HUGE, UI_FONT_COUNT };

typedef struct UI {
    struct SDL_Window   *win;
    struct SDL_Renderer *r;
    TTF_Font            *font[UI_FONT_COUNT];
    int                  has_flat;   /* font has U+266D */
    int                  w, h;
} UI;

int  ui_init(UI *ui, int software, char *err, size_t errcap);
void ui_shutdown(UI *ui);
void ui_draw(UI *ui, const App *app);
int  ui_save_screenshot(UI *ui, const char *path);

/* hit tests / coordinate mapping used by input.c */
int    ui_hit_tab(const App *app, int x, int y);        /* -> profile index or -1 */
int    ui_hit_trigger(const Instrument *inst, int x, int y); /* -> valve index or -1 */
int    ui_in_slide_zone(int x, int y);
double ui_slide_from_x(int x);
#endif
