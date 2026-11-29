/* Saved sound settings. No SDL. */
#define NO_LOAD_PROFILE
#include "test_common.h"
#include "settings.h"
#include "configfile.h"
#include <stdlib.h>

#define DIR "settings_test_tmp/cfg"

static void write_text(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (f) { fputs(text, f); fclose(f); }
}

int main(void)
{
    char path[256], err[128], inst[32];
    SynthParams a, b, def;

    CHECK(settings_path(DIR, path, sizeof path) == 0);
    CHECK(strcmp(path, DIR "/settings.json") == 0);
    remove(path);

    synth_params_default(&def);
    b = def;
    CHECK(settings_load(&b, inst, sizeof inst, path, err, sizeof err) == 1);      /* no file: not an error */
    CHECK(!settings_differ(&b, &def) && inst[0] == '\0');

    /* round trip */
    a = def;
    a.breath = 0.4; a.tone = 0.8; a.volume = 0.55; a.attack_ms = 60.0; a.release_ms = 250.0;
    a.vibrato = 1; a.tongued = 0; a.vibrato_depth_cents = 31.0; a.vibrato_rate_hz = 6.1; a.noise = 0.2;
    CHECK(settings_save(&a, "Tenor", path, err, sizeof err) == 0);
    b = def;
    CHECK(settings_load(&b, inst, sizeof inst, path, err, sizeof err) == 0);
    CHECK(!settings_differ(&a, &b));
    CHECK(strcmp(inst, "Tenor") == 0);
    CHECK(settings_differ(&a, &def));

    /* out-of-range values are clamped to what the UI allows, not rejected */
    write_text(path, "{ \"breath\": 7, \"tone\": -3, \"attack_ms\": 0.001, \"release_ms\": 99999, \"vibrato\": 1 }");
    b = def;
    CHECK(settings_load(&b, NULL, 0, path, err, sizeof err) == 0);
    CHECK_NEAR(b.breath, 1.0, 0.0);
    CHECK_NEAR(b.tone, 0.0, 0.0);
    CHECK_NEAR(b.attack_ms, 3.0, 0.0);
    CHECK_NEAR(b.release_ms, 1500.0, 0.0);
    CHECK(b.vibrato == 1);
    CHECK_NEAR(b.volume, def.volume, 0.0);                                         /* unlisted fields keep their value */

    /* garbage and non-finite never apply */
    write_text(path, "hello");
    b = def;
    CHECK(settings_load(&b, inst, sizeof inst, path, err, sizeof err) == -1);
    CHECK(!settings_differ(&b, &def));
    write_text(path, "{ \"breath\": nan, \"tone\": inf }");
    CHECK(settings_load(&b, inst, sizeof inst, path, err, sizeof err) == -1);
    CHECK(!settings_differ(&b, &def));

    /* a hostile instrument name cannot break the JSON we write */
    CHECK(settings_save(&def, "Te\"nor\\x", path, err, sizeof err) == 0);
    b = def;
    CHECK(settings_load(&b, inst, sizeof inst, path, err, sizeof err) == 0);
    CHECK(strcmp(inst, "Tenorx") == 0);

    /* unwritable location is an error */
    CHECK(settings_save(&def, "x", "/proc/nope/settings.json", err, sizeof err) == -1);

    remove(path);
    TEST_DONE();
}
