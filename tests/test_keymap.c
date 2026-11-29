/* Key bindings: defaults, file format, validation. */
#include "test_common.h"
#include "keymap.h"
#include <SDL.h>
#include <stdlib.h>

#define DIR "keymap_test_tmp/cfg"

static void write_text(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (f) { fputs(text, f); fclose(f); }
}

int main(void)
{
    Keymap km, def, loaded;
    char path[256], err[160];
    int i, j;

    keymap_default(&def);
    km = def;

    /* the defaults are internally consistent: no key twice, none reserved */
    for (i = 0; i < ACT_COUNT; i++) {
        CHECK(km.key[i] != SDLK_UNKNOWN);
        CHECK(!(km.key[i] >= SDLK_1 && km.key[i] <= SDLK_9));
        for (j = i + 1; j < ACT_COUNT; j++) CHECK(km.key[i] != km.key[j]);
        CHECK(action_from_name(action_name(i)) == i);
        CHECK(keymap_lookup(&km, km.key[i]) == i);
    }
    CHECK(action_from_name("nonsense") == -1);
    CHECK(keymap_lookup(&km, SDLK_F12) == -1);
    CHECK(keymap_lookup(&km, SDLK_KP_ENTER) == ACT_SOUND_HOLD);                /* keypad Enter works like Enter */
    CHECK(strcmp(keymap_key_name(&km, ACT_SOUND_TOGGLE), "Space") == 0);
    CHECK(strcmp(keymap_key_name(&km, ACT_BREATH_UP), "A") == 0);

    /* every action's name stays valid while all of them are held at once, as the help bar
       does in one snprintf (0.4.0 had an 8-slot ring and garbled names 9 and up) */
    {
        const char *held[ACT_COUNT];
        char want[32];
        CHECK(ACT_COUNT <= KEYMAP_NAME_RING);
        for (i = 0; i < ACT_COUNT; i++) held[i] = keymap_key_name(&km, i);
        for (i = 0; i < ACT_COUNT; i++) {
            snprintf(want, sizeof want, "%s", SDL_GetKeyName(km.key[i]));
            CHECK(strcmp(held[i], want) == 0);
        }
    }

    /* what we write is exactly what we read back, for every default key name SDL produces */
    CHECK(keymap_path(DIR, path, sizeof path) == 0);
    remove(path);
    CHECK(keymap_load(&km, path, err, sizeof err) == 1);                        /* no file */
    CHECK(keymap_save(&def, path, err, sizeof err) == 0);
    memset(&loaded, 0, sizeof loaded);
    keymap_default(&loaded);
    for (i = 0; i < ACT_COUNT; i++) loaded.key[i] = SDLK_F1 + i;                /* scrambled: must be fully overwritten */
    CHECK(keymap_load(&loaded, path, err, sizeof err) == 0);
    CHECK(memcmp(&loaded, &def, sizeof def) == 0);

    /* partial file: only listed actions change */
    write_text(path, "# my keys\nbreath_up = W   # up\n  breath_down=S\nsound_toggle = Left Shift\n");
    km = def;
    km.key[ACT_VIBRATO] = SDLK_v;
    CHECK(keymap_load(&km, path, err, sizeof err) == 0);
    CHECK(km.key[ACT_BREATH_UP] == SDLK_w && km.key[ACT_BREATH_DOWN] == SDLK_s && km.key[ACT_SOUND_TOGGLE] == SDLK_LSHIFT);
    CHECK(km.key[ACT_VIBRATO] == SDLK_v && km.key[ACT_QUIT] == SDLK_ESCAPE);

    /* errors name the problem and leave the map untouched */
    write_text(path, "breath_up = W\nbogus_action = X\n");
    km = def;
    CHECK(keymap_load(&km, path, err, sizeof err) == -1);
    CHECK(strstr(err, "line 2") && strstr(err, "bogus_action"));
    CHECK(memcmp(&km, &def, sizeof def) == 0);

    write_text(path, "breath_up = NotAKey\n");
    CHECK(keymap_load(&km, path, err, sizeof err) == -1);
    CHECK(strstr(err, "line 1") && strstr(err, "NotAKey"));

    write_text(path, "tone_up = 5\n");
    CHECK(keymap_load(&km, path, err, sizeof err) == -1);
    CHECK(strstr(err, "reserved"));

    write_text(path, "this line has no equals sign\n");
    CHECK(keymap_load(&km, path, err, sizeof err) == -1);
    CHECK(strstr(err, "line 1"));

    write_text(path, "breath_up = Z\n");                                           /* collides with default breath_down */
    CHECK(keymap_load(&km, path, err, sizeof err) == -1);
    CHECK(strstr(err, "bound to both") && strstr(err, "breath_up") && strstr(err, "breath_down"));
    CHECK(memcmp(&km, &def, sizeof def) == 0);

    write_text(path, "breath_up = Z\nbreath_down = A\n");                          /* a swap resolves the collision */
    CHECK(keymap_load(&km, path, err, sizeof err) == 0);
    CHECK(km.key[ACT_BREATH_UP] == SDLK_z && km.key[ACT_BREATH_DOWN] == SDLK_a);

    remove(path);
    TEST_DONE();
}
