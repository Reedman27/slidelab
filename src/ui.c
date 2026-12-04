#include "ui.h"
#include "slide.h"
#include "audio.h"
#include "analysis.h"

#include <SDL.h>
#include <SDL_ttf.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PANEL_Y   70
#define PANEL_H   250
#define YC        185          /* slide axis */
#define TRACK_X0  340
#define TRACK_W   600
#define BOW_W     8

static const SDL_Color C_BG     = {22, 24, 29, 255};
static const SDL_Color C_PANEL  = {33, 36, 43, 255};
static const SDL_Color C_TEXT   = {232, 232, 238, 255};
static const SDL_Color C_DIM    = {135, 141, 153, 255};
static const SDL_Color C_LINE   = {70, 75, 86, 255};
static const SDL_Color C_BRASS  = {214, 170, 72, 255};
static const SDL_Color C_BRASSD = {140, 108, 40, 255};
static const SDL_Color C_BRASSL = {244, 212, 128, 255};
static const SDL_Color C_GOOD   = {90, 200, 120, 255};
static const SDL_Color C_WARN   = {235, 200, 80, 255};
static const SDL_Color C_BAD    = {230, 95, 85, 255};
static const SDL_Color C_DARK   = {20, 20, 24, 255};

/* ---------- small drawing helpers ---------- */

static void set_col(UI *u, SDL_Color c) { SDL_SetRenderDrawColor(u->r, c.r, c.g, c.b, c.a); }

static void fill(UI *u, int x, int y, int w, int h, SDL_Color c)
{
    SDL_Rect r;
    r.x = x; r.y = y; r.w = w; r.h = h;
    set_col(u, c);
    SDL_RenderFillRect(u->r, &r);
}

static void outline(UI *u, int x, int y, int w, int h, SDL_Color c)
{
    SDL_Rect r;
    r.x = x; r.y = y; r.w = w; r.h = h;
    set_col(u, c);
    SDL_RenderDrawRect(u->r, &r);
}

/* Source strings use ASCII "Bb"/"Eb"/"Gb". Swap in U+266D when the font has it. */
static void prettify(const UI *u, const char *src, char *dst, size_t cap)
{
    size_t i = 0, o = 0;
    while (src[i] && o + 4 < cap) {
        if (u->has_flat && src[i] == 'b' && i > 0 && strchr("ABCDEFG", src[i - 1]) &&
            !(src[i + 1] >= 'a' && src[i + 1] <= 'z') && !(i > 1 && src[i - 2] >= 'a' && src[i - 2] <= 'z')) {
            dst[o++] = (char)0xE2; dst[o++] = (char)0x99; dst[o++] = (char)0xAD;
        } else {
            dst[o++] = src[i];
        }
        i++;
    }
    dst[o] = '\0';
}

/* FNV-1a hash of what a cached text texture depends on: font, colour and the string. */
static unsigned long text_hash(int font, SDL_Color c, const char *str)
{
    unsigned long h = 2166136261u;
    unsigned char key[5];
    int i;
    key[0] = (unsigned char)font; key[1] = c.r; key[2] = c.g; key[3] = c.b; key[4] = c.a;
    for (i = 0; i < 5; i++) h = (h ^ key[i]) * 16777619u;
    for (; *str; str++) h = (h ^ (unsigned char)*str) * 16777619u;
    return h;
}

/* Returns the cached texture for this text, rendering it (and evicting the least recently used entry) on a
 * miss. NULL if it cannot be rendered. Rasterising text with FreeType and uploading it to the GPU is by far
 * the most expensive part of a frame, and almost every string is the same as in the previous frame. */
static UITextEntry *text_lookup(UI *u, int font, SDL_Color c, const char *str)
{
    unsigned long h = text_hash(font, c, str);
    UITextEntry *e, *victim = &u->text_cache[0];
    SDL_Surface *s;
    int i;
    for (i = 0; i < UI_TEXT_CACHE; i++) {
        e = &u->text_cache[i];
        if (e->tex && e->hash == h && e->font == font && e->color.r == c.r && e->color.g == c.g &&
            e->color.b == c.b && e->color.a == c.a && strcmp(e->str, str) == 0) {
            e->last_used = u->frame;
            return e;
        }
        if (!e->tex) victim = e;                                   /* prefer a free slot */
        else if (victim->tex && e->last_used < victim->last_used) victim = e;
    }
    s = TTF_RenderUTF8_Blended(u->font[font], str, c);
    if (!s) return NULL;
    if (victim->tex) SDL_DestroyTexture(victim->tex);
    victim->tex = SDL_CreateTextureFromSurface(u->r, s);
    victim->w = s->w; victim->h = s->h;
    SDL_FreeSurface(s);
    if (!victim->tex) return NULL;
    victim->hash = h; victim->font = font; victim->color = c; victim->last_used = u->frame;
    snprintf(victim->str, sizeof victim->str, "%s", str);
    return victim;
}

/* align: 0 left, 1 centre, 2 right */
static void text(UI *u, int font, int x, int y, SDL_Color c, int align, const char *fmt, ...)
{
    char raw[256], buf[320];
    va_list ap;
    SDL_Surface *s;
    SDL_Texture *t;
    SDL_Rect d;
    UITextEntry *e;
    if (!u->font[font]) return;
    va_start(ap, fmt);
    vsnprintf(raw, sizeof raw, fmt, ap);
    va_end(ap);
    prettify(u, raw, buf, sizeof buf);
    d.x = x; d.y = y;
    if (strlen(buf) < UI_TEXT_CACHE_LEN) {
        e = text_lookup(u, font, c, buf);
        if (!e) return;
        d.w = e->w; d.h = e->h;
        if (align == 1) d.x -= d.w / 2;
        else if (align == 2) d.x -= d.w;
        SDL_RenderCopy(u->r, e->tex, NULL, &d);
        return;
    }
    s = TTF_RenderUTF8_Blended(u->font[font], buf, c);    /* too long to cache: render, draw, free */
    if (!s) return;
    t = SDL_CreateTextureFromSurface(u->r, s);
    d.w = s->w; d.h = s->h;
    if (align == 1) d.x -= s->w / 2;
    else if (align == 2) d.x -= s->w;
    if (t) { SDL_RenderCopy(u->r, t, NULL, &d); SDL_DestroyTexture(t); }
    SDL_FreeSurface(s);
}

static SDL_Color cents_color(double cents)
{
    double a = fabs(cents);
    return a <= 10.0 ? C_GOOD : (a <= 25.0 ? C_WARN : C_BAD);
}

/* ---------- layout shared with input ---------- */

static void trigger_rect(int i, SDL_Rect *r)
{
    r->x = 60 + i * 96; r->y = YC + 92; r->w = 86; r->h = 26;
}

int ui_hit_trigger(const Instrument *inst, int x, int y)
{
    int i;
    for (i = 0; i < inst->profile->valve_count; i++) {
        SDL_Rect r;
        SDL_Point p;
        trigger_rect(i, &r);
        p.x = x; p.y = y;
        if (SDL_PointInRect(&p, &r)) return i;
    }
    return -1;
}

int ui_hit_tab(const App *app, int x, int y)
{
    int i;
    for (i = 0; i < app->profile_count; i++) {
        int tx = 300 + i * 156;
        if (x >= tx && x < tx + 150 && y >= 16 && y < 50) return i;
    }
    return -1;
}

int ui_in_slide_zone(int x, int y)
{
    return x >= TRACK_X0 - 30 && x <= TRACK_X0 + TRACK_W + 50 && y >= YC - 45 && y <= YC + 75;
}

double ui_slide_from_x(int x)
{
    return slide_clamp((x - TRACK_X0 - BOW_W / 2.0) / (double)TRACK_W);
}

/* ---------- init / shutdown ---------- */

static const char *k_fonts[] = {
    "assets/fonts/DejaVuSans.ttf",
    "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",          /* Fedora */
    "/usr/share/fonts/google-noto/NotoSans-Regular.ttf",          /* Fedora */
    "/usr/share/fonts/liberation-sans/LiberationSans-Regular.ttf", /* Fedora */
    "/usr/share/fonts/liberation-sans-fonts/LiberationSans-Regular.ttf",
    "/usr/share/fonts/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/TTF/DejaVuSans.ttf",
    "/usr/share/fonts/noto/NotoSans-Regular.ttf",
    "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
    "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
    "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
    NULL
};

int ui_init(UI *ui, int software, char *err, size_t errcap)
{
    static const int sizes[UI_FONT_COUNT] = {13, 17, 26, 88};
    const char *font_path = getenv("SLIDELAB_FONT");
    int i;

    memset(ui, 0, sizeof *ui);
    ui->w = 1100; ui->h = 920;
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { snprintf(err, errcap, "SDL_Init: %s", SDL_GetError()); return 1; }
    if (TTF_Init() != 0) { snprintf(err, errcap, "TTF_Init: %s", TTF_GetError()); return 1; }

    ui->win = SDL_CreateWindow("SlideLab " SLIDELAB_VERSION, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ui->w, ui->h, SDL_WINDOW_SHOWN);
    if (!ui->win) { snprintf(err, errcap, "SDL_CreateWindow: %s", SDL_GetError()); return 1; }
    ui->r = SDL_CreateRenderer(ui->win, -1, software ? SDL_RENDERER_SOFTWARE : (SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC));
    if (!ui->r && !software) ui->r = SDL_CreateRenderer(ui->win, -1, SDL_RENDERER_SOFTWARE);
    if (!ui->r) { snprintf(err, errcap, "SDL_CreateRenderer: %s", SDL_GetError()); return 1; }
    SDL_SetRenderDrawBlendMode(ui->r, SDL_BLENDMODE_BLEND);

    for (i = -1; ; i++) {
        const char *cand = i < 0 ? font_path : k_fonts[i];
        if (i >= 0 && !cand) break;
        if (!cand) continue;
        ui->font[0] = TTF_OpenFont(cand, sizes[0]);
        if (ui->font[0]) { font_path = cand; break; }
    }
    if (!ui->font[0]) {
        snprintf(err, errcap, "no usable TTF font found (set SLIDELAB_FONT=/path/to/font.ttf)");
        return 1;
    }
    for (i = 1; i < UI_FONT_COUNT; i++) ui->font[i] = TTF_OpenFont(font_path, sizes[i]);
    ui->has_flat = TTF_GlyphIsProvided(ui->font[UI_FONT_NORMAL], 0x266D) != 0;
    return 0;
}

void ui_shutdown(UI *ui)
{
    int i;
    for (i = 0; i < UI_TEXT_CACHE; i++)              /* textures belong to the renderer: free them first */
        if (ui->text_cache[i].tex) { SDL_DestroyTexture(ui->text_cache[i].tex); ui->text_cache[i].tex = NULL; }
    for (i = 0; i < UI_FONT_COUNT; i++) if (ui->font[i]) TTF_CloseFont(ui->font[i]);
    if (ui->r) SDL_DestroyRenderer(ui->r);
    if (ui->win) SDL_DestroyWindow(ui->win);
    TTF_Quit();
    SDL_Quit();
}

int ui_save_screenshot(UI *ui, const char *path)
{
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, ui->w, ui->h, 32, SDL_PIXELFORMAT_ARGB8888);
    int rc;
    if (!s) return 1;
    rc = SDL_RenderReadPixels(ui->r, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch);
    if (rc == 0) rc = SDL_SaveBMP(s, path);
    SDL_FreeSurface(s);
    return rc;
}

/* ---------- drawing ---------- */

static void draw_header(UI *u, const App *app)
{
    int i;
    text(u, UI_FONT_LARGE, 20, 14, C_BRASS, 0, "SlideLab");
    text(u, UI_FONT_SMALL, 138, 28, C_DIM, 0, "v" SLIDELAB_VERSION);
    for (i = 0; i < app->profile_count; i++) {
        int tx = 300 + i * 156;
        int sel = (i == app->current);
        fill(u, tx, 16, 150, 34, sel ? C_BRASS : C_PANEL);
        outline(u, tx, 16, 150, 34, sel ? C_BRASSL : C_LINE);
        text(u, UI_FONT_NORMAL, tx + 75, 22, sel ? C_DARK : C_TEXT, 1, "%d  %s", i + 1, app->profiles[i].short_name);
    }
}

static void draw_bell(UI *u)
{
    int x;
    for (x = 40; x <= 180; x++) {
        double t = (180.0 - x) / 140.0;
        int hh = 9 + (int)(72.0 * t * t * t);
        fill(u, x, YC - hh, 1, 3, C_BRASSL);
        fill(u, x, YC + hh - 2, 1, 3, C_BRASSD);
        fill(u, x, YC - hh + 3, 1, 2 * hh - 5, (SDL_Color){28, 30, 36, 255});
    }
    text(u, UI_FONT_SMALL, 60, YC - 102, C_DIM, 1, "bell");
}

static void draw_trombone(UI *u, const App *app)
{
    const Instrument *in = &app->inst;
    const InstrumentProfile *p = in->profile;
    int bow_x = TRACK_X0 + (int)lround(in->s * TRACK_W);
    int i;

    draw_bell(u);
    /* bell tube + main tuning slide */
    fill(u, 180, YC - 5, 56, 10, C_BRASS);
    fill(u, 196, YC - 9, 40, 18, C_BRASSD);
    outline(u, 196, YC - 9, 40, 18, C_BRASSL);
    text(u, UI_FONT_SMALL, 216, YC + 14, C_DIM, 1, "tuning slide");

    /* mouthpiece + leadpipe */
    fill(u, 150, YC - 82, 16, 9, C_BRASSL);
    fill(u, 166, YC - 80, 78, 5, C_BRASS);
    fill(u, 240, YC - 80, 5, 62, C_BRASS);
    text(u, UI_FONT_SMALL, 158, YC - 100, C_DIM, 1, "mouthpiece");

    /* outer slide (fixed) */
    fill(u, 236, YC - 18, 100, 8, C_BRASSD);
    fill(u, 236, YC + 10, 100, 8, C_BRASSD);
    fill(u, 236, YC - 18, 8, 36, C_BRASSD);
    /* inner slide (moves) */
    fill(u, 300, YC - 16, bow_x - 300, 4, C_BRASSL);
    fill(u, 300, YC + 12, bow_x - 300, 4, C_BRASSL);
    fill(u, bow_x, YC - 18, BOW_W, 38, C_BRASS);
    outline(u, bow_x, YC - 18, BOW_W, 38, C_BRASSL);
    fill(u, bow_x + 1, YC + 20, 6, 5, C_BRASSD);           /* water key */

    /* position track + seven reference markers */
    fill(u, TRACK_X0, YC + 34, TRACK_W + BOW_W, 2, C_LINE);
    for (i = 0; i < SL_NUM_POSITIONS; i++) {
        int mx = TRACK_X0 + (int)lround(slide_marker_s(p, i) * TRACK_W) + BOW_W / 2;
        fill(u, mx - 1, YC + 28, 2, 14, C_DIM);
        text(u, UI_FONT_SMALL, mx, YC + 44, C_DIM, 1, "%d", i + 1);
    }
    /* with a valve engaged: gold ticks where that combination's positions are in tune (they are further
       apart than the Bb ones, and fewer of them fit on the slide) */
    if (valve_effective_mask(p, in->valves.mask) != 0) {
        for (i = 0; i < SL_NUM_POSITIONS; i++) {
            double vs = pitch_valve_position_s(p, in->valves.mask, i);
            int mx;
            if (vs < 0.0) break;
            mx = TRACK_X0 + (int)lround(vs * TRACK_W) + BOW_W / 2;
            fill(u, mx - 1, YC + 36, 3, 8, C_BRASSL);
        }
    }
    fill(u, bow_x, YC + 30, BOW_W, 10, C_BRASS);
    if (valve_effective_mask(p, in->valves.mask) != 0)
        text(u, UI_FONT_SMALL, TRACK_X0, YC + 66, C_DIM, 0, "positions: grey = %s side, gold = in tune with %s",
             p->config_name[0], valve_config_label(p, in->valves.mask));
    else
        text(u, UI_FONT_SMALL, TRACK_X0, YC + 66, C_DIM, 0, "positions (calibrated reference markers)");

    /* triggers */
    if (p->valve_count == 0) {
        text(u, UI_FONT_SMALL, 60, YC + 98, C_DIM, 0, "no attachment");
    }
    for (i = 0; i < p->valve_count; i++) {
        SDL_Rect r;
        int down = (int)lround(in->valves.travel[i] * 5.0);
        int pressed = (in->valves.mask >> i) & 1u;
        trigger_rect(i, &r);
        fill(u, r.x, r.y + down, r.w, r.h, pressed ? C_BRASS : C_PANEL);
        outline(u, r.x, r.y + down, r.w, r.h, pressed ? C_BRASSL : C_LINE);
        text(u, UI_FONT_NORMAL, r.x + r.w / 2, r.y + 3 + down, pressed ? C_DARK : C_TEXT, 1, "%s [%c]", p->valve_name[i], i == 0 ? 'F' : 'G');
    }
}

static void draw_pitch_panel(UI *u, const App *app)
{
    const Instrument *in = &app->inst;
    const InstrumentProfile *p = in->profile;
    PitchResult r;
    int i, cx = 270, mid;
    SDL_Color cc;
    double cl;

    instrument_pitch(in, &r);
    cc = cents_color(r.cents);
    fill(u, 20, 340, 520, 310, C_PANEL);
    text(u, UI_FONT_SMALL, 40, 348, C_DIM, 0, "PITCH");
    text(u, UI_FONT_HUGE, 40, 360, C_TEXT, 0, "%s%d", r.name, r.octave);
    text(u, UI_FONT_LARGE, 500, 372, C_TEXT, 2, "%.2f Hz", r.freq_hz);
    text(u, UI_FONT_LARGE, 500, 410, cc, 2, "%+.1f cents", r.cents);
    text(u, UI_FONT_SMALL, 500, 448, C_DIM, 2, "ET reference %.2f Hz (A4 = %.0f)", r.et_freq_hz, SL_A4_HZ);

    /* cents meter */
    fill(u, 40, 548, 460, 10, C_BG);
    for (i = -50; i <= 50; i += 25) {
        int tx = cx + (int)lround(i / 50.0 * 230.0);
        fill(u, tx - 1, 540, 2, 26, i == 0 ? C_TEXT : C_LINE);
    }
    text(u, UI_FONT_SMALL, 40, 568, C_DIM, 0, "-50");
    text(u, UI_FONT_SMALL, 500, 568, C_DIM, 2, "+50");
    cl = r.cents < -50 ? -50 : (r.cents > 50 ? 50 : r.cents);
    mid = cx + (int)lround(cl / 50.0 * 230.0);
    fill(u, mid - 3, 536, 6, 34, cc);

    /* The positions for the current valves and partial. No valve: the seven reference markers. With a valve:
       that combination's own in-tune positions (e.g. "F 1".."F 5"); ones past the 7th marker are marked. */
    if (valve_effective_mask(p, in->valves.mask) == 0) {
        for (i = 0; i < SL_NUM_POSITIONS; i++) {
            PitchResult pr;
            int x = 40 + i * 66;
            pitch_compute(p, slide_marker_s(p, i), in->valves.mask, in->partial, &pr);
            text(u, UI_FONT_SMALL, x, 590, C_DIM, 0, "pos %d", i + 1);
            text(u, UI_FONT_NORMAL, x, 604, C_TEXT, 0, "%s%d", pr.name, pr.octave);
            text(u, UI_FONT_SMALL, x, 626, cents_color(pr.cents), 0, "%+.0f", pr.cents);
        }
    } else {
        const char *cfg = valve_config_label(p, in->valves.mask);
        PitchResult open;
        pitch_compute(p, 0.0, in->valves.mask, in->partial, &open);
        for (i = 0; i < SL_NUM_POSITIONS; i++) {
            PitchResult pr;
            int x = 40 + i * 66;
            double vs = pitch_valve_position_s(p, in->valves.mask, i);
            text(u, UI_FONT_SMALL, x, 590, C_BRASS, 0, "%s %d", cfg, i + 1);
            if (vs >= 0.0) {
                pitch_compute(p, vs, in->valves.mask, in->partial, &pr);
                text(u, UI_FONT_NORMAL, x, 604, C_TEXT, 0, "%s%d", pr.name, pr.octave);
                text(u, UI_FONT_SMALL, x, 626, cents_color(pr.cents), 0, "%+.0f", pr.cents);
            } else {
                pitch_describe(open.freq_hz * exp2(-i / 12.0), &pr);   /* the note that would be there */
                text(u, UI_FONT_NORMAL, x, 604, C_DIM, 0, "%s%d", pr.name, pr.octave);
                text(u, UI_FONT_SMALL, x, 626, C_DIM, 0, "past 7");
            }
        }
    }
}

/* Calibration list (replaces the partial table while calibration mode is on). */
static void draw_cal_rows(UI *u, const App *app)
{
    const InstrumentProfile *p = app->inst.profile;
    int i, n = cal_param_count(p);
    int dirty = app->cal_dirty[app->current];

    text(u, UI_FONT_SMALL, 580, 492, C_BRASS, 0, "CALIBRATION");
    text(u, UI_FONT_SMALL, 1060, 492, dirty ? C_WARN : C_DIM, 2, "%s", dirty ? "unsaved changes" : (cal_all_zero(p) ? "nominal" : "saved"));
    for (i = 0; i < n; i++) {
        char name[32];
        int y = 510 + i * 17, sel = i == app->cal_sel;
        double c = cal_param_get(p, i);
        cal_param_name(p, i, name, sizeof name);
        if (sel) fill(u, 574, y - 1, 492, 17, C_BRASSD);
        text(u, UI_FONT_SMALL, 580, y, sel ? C_TEXT : C_DIM, 0, "%s", name);
        text(u, UI_FONT_SMALL, 720, y, c == 0.0 ? (sel ? C_TEXT : C_DIM) : C_BRASS, 2, "%+.1f c", c);
        text(u, UI_FONT_SMALL, 740, y, sel ? C_TEXT : C_DIM, 0, cal_param_is_position(i) ? "marker at %.1f cm" : "tubing %.1f cm", cal_param_physical_cm(p, i));
    }
    if (app->cal_msg[0]) text(u, UI_FONT_SMALL, 580, 640, C_DIM, 0, "%.80s", app->cal_msg);
}

static void draw_info_panel(UI *u, const App *app)
{
    const Instrument *in = &app->inst;
    const InstrumentProfile *p = in->profile;
    PitchResult r;
    int n, y = 368;
    double phys_cm;

    instrument_pitch(in, &r);
    phys_cm = slide_physical_m(p, in->s) * 100.0;
    fill(u, 560, 340, 520, 310, C_PANEL);
    text(u, UI_FONT_SMALL, 580, 348, C_DIM, 0, "INSTRUMENT STATE%s", cal_all_zero(p) ? "" : "  (calibrated)");
    text(u, UI_FONT_NORMAL, 580, y, C_BRASS, 0, "%s", p->name);                       y += 26;
    if (p->valve_count > 0) {
        char flags[48];
        int i, o = 0;
        flags[0] = '\0';
        for (i = 0; i < p->valve_count; i++)
            o += snprintf(flags + o, sizeof flags - (size_t)o, "%s%s %s", i ? "   " : "", p->valve_name[i], ((in->valves.mask >> i) & 1u) ? "down" : "up");
        text(u, UI_FONT_NORMAL, 580, y, C_TEXT, 0, "Valves: %s   (%s)%s", valve_config_label(p, in->valves.mask), flags,
             (in->valves.mask & ~valve_effective_mask(p, in->valves.mask)) ? "  no effect without F" : "");
    } else {
        text(u, UI_FONT_NORMAL, 580, y, C_TEXT, 0, "Valves: none   (%s instrument)", p->key_name);
    }
    y += 24;
    text(u, UI_FONT_NORMAL, 580, y, C_TEXT, 0, "Partial: %d of %d", in->partial, p->max_partial);                       y += 24;
    text(u, UI_FONT_NORMAL, 580, y, C_TEXT, 0, "Tube length: %.3f m", r.length_m);                                       y += 24;
    text(u, UI_FONT_NORMAL, 580, y, C_TEXT, 0, "Slide: s = %.3f   %.1f cm   about position %.2f", in->s, phys_cm, slide_position_equiv(p, in->s));

    if (app->cal_mode) { draw_cal_rows(u, app); return; }
    text(u, UI_FONT_SMALL, 580, 494, C_DIM, 0, "PARTIALS AT CURRENT SLIDE + VALVES");
    for (n = 1; n <= p->max_partial; n++) {
        PitchResult pr;
        int col = (n - 1) / 6, row = (n - 1) % 6;
        int x = 580 + col * 250, yy = 512 + row * 22;
        pitch_compute(p, in->s, in->valves.mask, n, &pr);
        if (n == in->partial) fill(u, x - 6, yy - 1, 240, 21, C_BRASSD);
        text(u, UI_FONT_NORMAL, x, yy, n == in->partial ? C_TEXT : C_DIM, 0, "%2d  %s%d", n, pr.name, pr.octave);
        text(u, UI_FONT_NORMAL, x + 104, yy, n == in->partial ? C_TEXT : C_DIM, 0, "%.1f Hz", pr.freq_hz);
        text(u, UI_FONT_SMALL, x + 236, yy + 3, cents_color(pr.cents), 2, "%+.0f", pr.cents);
    }
}

/* ---------- playing controls + audio visualisation ---------- */

#define ROW3_Y 664
#define ROW3_H 214

static void bar(UI *u, int x, int y, int w, int h, double frac, SDL_Color c)
{
    if (frac < 0.0) frac = 0.0;
    if (frac > 1.0) frac = 1.0;
    fill(u, x, y, w, h, C_BG);
    fill(u, x, y, (int)lround(frac * w), h, c);
    outline(u, x, y, w, h, C_LINE);
}

static void pill(UI *u, int x, int y, int w, SDL_Color on_col, int on, const char *fmt, const char *arg)
{
    fill(u, x, y, w, 26, on ? on_col : C_BG);
    outline(u, x, y, w, 26, on ? C_BRASSL : C_LINE);
    text(u, UI_FONT_NORMAL, x + w / 2, y + 3, on ? C_DARK : C_DIM, 1, fmt, arg);
}

static void draw_play_panel(UI *u, const App *app)
{
    const SynthParams *p = &app->play;
    int sounding = app_sounding(app), y = ROW3_Y + 30;
    char keys[5][40];
    static const char *names[5] = {"Breath", "Tone", "Volume", "Attack", "Release"};
    double frac[5];
    char val[5][16];
    int i;

    snprintf(keys[0], sizeof keys[0], "%s / %s, wheel", keymap_key_name(&app->keys, ACT_BREATH_UP), keymap_key_name(&app->keys, ACT_BREATH_DOWN));
    snprintf(keys[1], sizeof keys[1], "%s / %s", keymap_key_name(&app->keys, ACT_TONE_UP), keymap_key_name(&app->keys, ACT_TONE_DOWN));
    snprintf(keys[2], sizeof keys[2], "%s / %s", keymap_key_name(&app->keys, ACT_VOLUME_UP), keymap_key_name(&app->keys, ACT_VOLUME_DOWN));
    snprintf(keys[3], sizeof keys[3], "%s / %s", keymap_key_name(&app->keys, ACT_ATTACK_UP), keymap_key_name(&app->keys, ACT_ATTACK_DOWN));
    snprintf(keys[4], sizeof keys[4], "%s / %s", keymap_key_name(&app->keys, ACT_RELEASE_UP), keymap_key_name(&app->keys, ACT_RELEASE_DOWN));
    frac[0] = p->breath;
    frac[1] = p->tone;
    frac[2] = p->volume;
    frac[3] = log(p->attack_ms / 3.0) / log(500.0 / 3.0);
    frac[4] = log(p->release_ms / 10.0) / log(1500.0 / 10.0);
    snprintf(val[0], sizeof val[0], "%.0f%%", p->breath * 100.0);
    snprintf(val[1], sizeof val[1], "%.0f%%", p->tone * 100.0);
    snprintf(val[2], sizeof val[2], "%.0f%%", p->volume * 100.0);
    snprintf(val[3], sizeof val[3], "%.0f ms", p->attack_ms);
    snprintf(val[4], sizeof val[4], "%.0f ms", p->release_ms);

    fill(u, 20, ROW3_Y, 520, ROW3_H, C_PANEL);
    text(u, UI_FONT_SMALL, 40, ROW3_Y + 8, C_DIM, 0, "PLAYING");
    text(u, UI_FONT_NORMAL, 500, ROW3_Y + 4, sounding ? C_GOOD : C_DIM, 2, "%s", sounding ? "SOUNDING" : "silent");
    for (i = 0; i < 5; i++, y += 26) {
        SDL_Color c = i == 0 ? (p->breath > 0.03 ? C_BRASS : C_BAD) : C_BRASSD;
        text(u, UI_FONT_NORMAL, 40, y - 3, C_TEXT, 0, "%s", names[i]);
        bar(u, 130, y, 190, 12, frac[i], c);
        text(u, UI_FONT_NORMAL, 332, y - 3, C_TEXT, 0, "%s", val[i]);
        text(u, UI_FONT_SMALL, 500, y, C_DIM, 2, "%s", keys[i]);
    }
    y += 4;
    {
        char l1[48], l2[48], l3[48];
        snprintf(l1, sizeof l1, "Vibrato %s [%s]", p->vibrato ? "on" : "off", keymap_key_name(&app->keys, ACT_VIBRATO));
        snprintf(l2, sizeof l2, "%s [%s]", p->tongued ? "Tongued" : "Legato (slur)", keymap_key_name(&app->keys, ACT_ARTICULATION));
        snprintf(l3, sizeof l3, "Sound [%s]", keymap_key_name(&app->keys, ACT_SOUND_TOGGLE));
        pill(u, 40, y, 140, C_BRASS, p->vibrato, "%s", l1);
        pill(u, 190, y, 170, C_BRASS, p->tongued, "%s", l2);
        pill(u, 370, y, 150, C_GOOD, sounding, "%s", l3);
    }
}

static void draw_scope_and_spectrum(UI *u, const App *app)
{
    enum { BX = 580, BW = 480, SY = ROW3_Y + 28, SH = 62, FY = SY + SH + 24, FH = 82, NS = 4096 };
    static float samp[NS];
    static double mag[NS / 2];
    AudioDiag d;
    PitchResult pr;
    SDL_Point pts[BW + 1];
    int i, have = app->audio != NULL;
    double sr = have ? (double)audio_sample_rate(app->audio) : 48000.0;

    fill(u, 560, ROW3_Y, 520, ROW3_H, C_PANEL);
    text(u, UI_FONT_SMALL, 580, ROW3_Y + 8, C_DIM, 0, "WAVEFORM");
    fill(u, BX, SY, BW, SH, C_BG);
    outline(u, BX, SY, BW, SH, C_LINE);
    if (have) fill(u, BX, SY + SH / 2, BW, 1, C_LINE);   /* zero line; not under the silent-mode message */
    text(u, UI_FONT_SMALL, 580, FY - 18, C_DIM, 0, "SPECTRUM  40 Hz - 8 kHz, -90..0 dBFS   (green ticks: partials)");
    fill(u, BX, FY, BW, FH, C_BG);
    outline(u, BX, FY, BW, FH, C_LINE);

    instrument_pitch(&app->inst, &pr);
    if (!have) {
        text(u, UI_FONT_NORMAL, BX + BW / 2, SY + 20, C_DIM, 1, "no audio output (silent mode)");
        return;
    }

    audio_copy_scope(app->audio, samp, NS);
    {   /* scope: trigger on a rising zero crossing, show ~3 periods */
        int W = (int)(3.0 * sr / pr.freq_hz), start = 0, n = BW;
        double peak = 0.0, scale;
        if (W < 256) W = 256;
        if (W > NS / 2) W = NS / 2;
        for (i = NS - W - 1; i > 0; i--) if (samp[i - 1] < 0.0f && samp[i] >= 0.0f) { start = i; break; }
        for (i = 0; i < W; i++) if (fabs(samp[start + i]) > peak) peak = fabs(samp[start + i]);
        scale = 0.9 * (SH / 2) / (peak > 0.05 ? peak : 0.05);
        for (i = 0; i < n; i++) {
            pts[i].x = BX + i;
            pts[i].y = SY + SH / 2 - (int)lround(samp[start + (int)((double)i * W / n)] * scale);
        }
        set_col(u, C_BRASSL);
        SDL_RenderDrawLines(u->r, pts, n);
    }

    if (analysis_magnitude(samp, NS, mag) == 0) {
        const double f_lo = 40.0, f_hi = 8000.0, binw = sr / NS;
        int x;
        for (x = 0; x < BW; x++) {
            double f0 = f_lo * pow(f_hi / f_lo, (double)x / BW), f1 = f_lo * pow(f_hi / f_lo, (double)(x + 1) / BW);
            int b0 = (int)floor(f0 / binw), b1 = (int)ceil(f1 / binw), b;
            double m = 0.0, db;
            if (b1 <= b0) b1 = b0 + 1;
            for (b = b0; b < b1 && b < NS / 2; b++) if (mag[b] > m) m = mag[b];
            db = m > 1e-9 ? 20.0 * log10(m) : -90.0;
            if (db > -90.0) {
                int h = (int)lround((db + 90.0) / 90.0 * (FH - 2));
                fill(u, BX + x, FY + FH - 1 - h, 1, h, C_BRASS);
            }
        }
        for (i = 1; i <= 30; i++) {                      /* where the harmonic series says the partials are */
            double f = i * pr.freq_hz;
            int x;
            if (f < f_lo || f > f_hi) continue;
            x = (int)lround(log(f / f_lo) / log(f_hi / f_lo) * BW);
            fill(u, BX + x, FY + FH - 5, 1, 5, C_GOOD);
        }
    }

    audio_get_diag(app->audio, &d);
    {
        SDL_Color lc = d.overruns ? C_BAD : (d.load_peak > 0.5 ? C_WARN : C_DIM);
        text(u, UI_FONT_SMALL, 580, FY + FH + 8, lc, 0, "%s  %d Hz  %d frames (%.1f ms)   load %.1f%% (peak %.1f%%)   overruns %lu",
             d.driver, d.sample_rate, d.buffer_frames, d.buffer_ms, d.load_avg * 100.0, d.load_peak * 100.0, d.overruns);
    }
}

void ui_draw(UI *u, const App *app)
{
    u->frame++;
    fill(u, 0, 0, u->w, u->h, C_BG);
    draw_header(u, app);
    fill(u, 20, PANEL_Y, 1060, PANEL_H, C_PANEL);
    draw_trombone(u, app);
    draw_pitch_panel(u, app);
    draw_info_panel(u, app);
    draw_play_panel(u, app);
    draw_scope_and_spectrum(u, app);
    {
        const Keymap *k = &app->keys;
        char l1[256], l2[256];
        #define KN(act) keymap_key_name(k, act)
        snprintf(l1, sizeof l1, "Drag slide / %s,%s (Shift = fine)    %s,%s partial    %s, %s triggers    1-9 or %s instrument    %s reset    %s calibrate    %s quit",
                 KN(ACT_SLIDE_LEFT), KN(ACT_SLIDE_RIGHT), KN(ACT_PARTIAL_UP), KN(ACT_PARTIAL_DOWN), KN(ACT_TRIGGER_F), KN(ACT_TRIGGER_G),
                 KN(ACT_NEXT_INSTRUMENT), KN(ACT_SLIDE_RESET), KN(ACT_CALIBRATE), KN(ACT_QUIT));
        snprintf(l2, sizeof l2, "%s latch sound    %s hold-to-play    %s/%s or wheel breath    %s/%s tone    %s/%s volume    %s/%s attack    %s/%s release    %s vibrato    %s tongued/legato",
                 KN(ACT_SOUND_TOGGLE), KN(ACT_SOUND_HOLD), KN(ACT_BREATH_UP), KN(ACT_BREATH_DOWN), KN(ACT_TONE_UP), KN(ACT_TONE_DOWN),
                 KN(ACT_VOLUME_UP), KN(ACT_VOLUME_DOWN), KN(ACT_ATTACK_UP), KN(ACT_ATTACK_DOWN), KN(ACT_RELEASE_UP), KN(ACT_RELEASE_DOWN),
                 KN(ACT_VIBRATO), KN(ACT_ARTICULATION));
        #undef KN
        text(u, UI_FONT_SMALL, 20, 888, app->cal_mode ? C_BRASS : C_DIM, 0, "%s",
             app->cal_mode ? "CALIBRATION   PgUp/PgDn select    , .  trim 1 cent (Shift 0.1)    Backspace reset one    Delete reset all    S save    C leave" : l1);
        text(u, UI_FONT_SMALL, 20, 904, C_DIM, 0, "%s", l2);
    }
    SDL_RenderPresent(u->r);
}
