#include "input.h"
#include "slide.h"

static double clamp(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* Calibration mode keys. Returns 1 if the key was consumed. */
static int cal_key(App *a, const SDL_Event *e)
{
    int fine = (SDL_GetModState() & KMOD_SHIFT) != 0;
    switch (e->key.keysym.sym) {
    case SDLK_PAGEUP:   app_cal_select(a, -1); return 1;
    case SDLK_PAGEDOWN: app_cal_select(a, +1); return 1;
    case SDLK_COMMA:    app_cal_adjust(a, fine ? -0.1 : -1.0); return 1;
    case SDLK_PERIOD:   app_cal_adjust(a, fine ? +0.1 : +1.0); return 1;
    case SDLK_BACKSPACE: app_cal_reset(a, 0); return 1;
    case SDLK_DELETE:   app_cal_reset(a, 1); return 1;
    case SDLK_s:        if (!e->key.repeat) app_cal_save(a); return 1;
    default:            return 0;
    }
}

static void do_action(App *a, int act, int repeat)
{
    Instrument *in = &a->inst;
    SynthParams *pl = &a->play;
    switch (act) {
    case ACT_QUIT:           a->running = 0; break;
    case ACT_CALIBRATE:      if (!repeat) app_cal_toggle(a); break;
    case ACT_PARTIAL_UP:     app_change_partial(a, +1); break;
    case ACT_PARTIAL_DOWN:   app_change_partial(a, -1); break;
    case ACT_SLIDE_RESET:    instrument_set_slide(in, 0.0); break;
    case ACT_TRIGGER_F:      if (!repeat) valve_toggle(&in->valves, in->profile, 0); break;
    case ACT_TRIGGER_G:      if (!repeat) valve_toggle(&in->valves, in->profile, 1); break;
    case ACT_NEXT_INSTRUMENT: if (!repeat) app_select(a, (a->current + 1) % a->profile_count); break;
    case ACT_SOUND_TOGGLE:   if (!repeat) a->sound_latched = !a->sound_latched; break;
    case ACT_SOUND_HOLD:     if (!repeat) a->sound_held = 1; break;
    case ACT_BREATH_UP:      pl->breath = clamp(pl->breath + 0.03, 0.0, 1.0); break;
    case ACT_BREATH_DOWN:    pl->breath = clamp(pl->breath - 0.03, 0.0, 1.0); break;
    case ACT_TONE_UP:        pl->tone = clamp(pl->tone + 0.05, 0.0, 1.0); break;
    case ACT_TONE_DOWN:      pl->tone = clamp(pl->tone - 0.05, 0.0, 1.0); break;
    case ACT_VOLUME_UP:      pl->volume = clamp(pl->volume + 0.05, 0.0, 1.0); break;
    case ACT_VOLUME_DOWN:    pl->volume = clamp(pl->volume - 0.05, 0.0, 1.0); break;
    case ACT_ATTACK_UP:      pl->attack_ms = clamp(pl->attack_ms * 1.2, 3.0, 500.0); break;
    case ACT_ATTACK_DOWN:    pl->attack_ms = clamp(pl->attack_ms / 1.2, 3.0, 500.0); break;
    case ACT_RELEASE_UP:     pl->release_ms = clamp(pl->release_ms * 1.2, 10.0, 1500.0); break;
    case ACT_RELEASE_DOWN:   pl->release_ms = clamp(pl->release_ms / 1.2, 10.0, 1500.0); break;
    case ACT_VIBRATO:        if (!repeat) pl->vibrato = !pl->vibrato; break;
    case ACT_ARTICULATION:   if (!repeat) pl->tongued = !pl->tongued; break;
    default: break;          /* slide left/right are polled in input_update */
    }
}

void input_handle_event(App *a, const SDL_Event *e)
{
    Instrument *in = &a->inst;
    SynthParams *pl = &a->play;
    switch (e->type) {
    case SDL_QUIT:
        a->running = 0;
        break;
    case SDL_KEYDOWN: {
        SDL_Keycode sym = e->key.keysym.sym;
        int act;
        if (a->cal_mode && cal_key(a, e)) break;
        act = keymap_lookup(&a->keys, sym);
        if (act >= 0) do_action(a, act, e->key.repeat);
        else if (sym >= SDLK_1 && sym <= SDLK_9) app_select(a, (int)(sym - SDLK_1));
        break;
    }
    case SDL_KEYUP:
        if (keymap_lookup(&a->keys, e->key.keysym.sym) == ACT_SOUND_HOLD) a->sound_held = 0;
        break;
    case SDL_MOUSEWHEEL:
        pl->breath = clamp(pl->breath + 0.03 * e->wheel.y * (e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1), 0.0, 1.0);
        break;
    case SDL_MOUSEBUTTONDOWN:
        if (e->button.button == SDL_BUTTON_LEFT) {
            int x = e->button.x, y = e->button.y, t;
            if ((t = ui_hit_tab(a, x, y)) >= 0) app_select(a, t);
            else if ((t = ui_hit_trigger(in, x, y)) >= 0) valve_toggle(&in->valves, in->profile, t);
            else if (ui_in_slide_zone(x, y)) { a->dragging = 1; instrument_set_slide(in, ui_slide_from_x(x)); }
        }
        break;
    case SDL_MOUSEMOTION:
        if (a->dragging) instrument_set_slide(in, ui_slide_from_x(e->motion.x));
        break;
    case SDL_MOUSEBUTTONUP:
        if (e->button.button == SDL_BUTTON_LEFT) a->dragging = 0;
        break;
    case SDL_WINDOWEVENT:
        if (e->window.event == SDL_WINDOWEVENT_FOCUS_LOST) a->sound_held = 0;   /* no stuck notes */
        break;
    default:
        break;
    }
}

void input_update(App *a, double dt)
{
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    SDL_Keymod mod = SDL_GetModState();
    double speed = (mod & KMOD_SHIFT) ? 0.05 : 0.6;   /* slide units per second */
    double dir = 0.0;
    SDL_Scancode sr = SDL_GetScancodeFromKey(a->keys.key[ACT_SLIDE_RIGHT]);
    SDL_Scancode sl = SDL_GetScancodeFromKey(a->keys.key[ACT_SLIDE_LEFT]);
    if (sr != SDL_SCANCODE_UNKNOWN && k[sr]) dir += 1.0;
    if (sl != SDL_SCANCODE_UNKNOWN && k[sl]) dir -= 1.0;
    if (dir != 0.0) instrument_set_slide(&a->inst, a->inst.s + dir * speed * dt);
}
