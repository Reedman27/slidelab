#ifndef SLIDELAB_INPUT_H
#define SLIDELAB_INPUT_H
#include <SDL.h>
#include "app.h"
#include "ui.h"

void input_handle_event(App *app, const SDL_Event *e);
void input_update(App *app, double dt);   /* held keys: continuous slide motion */
#endif
