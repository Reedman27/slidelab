#include "test_common.h"
#include <stdlib.h>

static int write_tmp(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb"); if (!f) return 0; fputs(text, f); fclose(f); return 1;
}

int main(void)
{
    static const char *files[] = {"alto_eb.json", "tenor_bb.json", "tenor_f.json", "bass_independent.json", "bass_dependent.json"};
    InstrumentProfile p;
    char err[128];
    size_t i;
    for (i = 0; i < sizeof files / sizeof files[0]; i++) {
        CHECK(load_profile(files[i], &p));
        CHECK(p.main_length_m > 2.0 && p.main_length_m < 3.5);
        CHECK(p.default_partial >= 1 && p.default_partial <= p.max_partial);
    }
    CHECK(load_profile("tenor_bb.json", &p));
    CHECK_NEAR(p.main_length_m, 343.2 / (2.0 * 58.2705), 1e-9);
    CHECK(strcmp(p.short_name, "Tenor") == 0);

    CHECK(load_profile("bass_dependent.json", &p));
    CHECK(p.valve_mode == SL_VALVES_DEPENDENT && p.valve_count == 2);

    CHECK(profile_load("/nonexistent/profile.json", &p, err, sizeof err) != 0);
    CHECK(write_tmp("bad1.json", "{ \"name\": \"x\", \"fundamental_hz\": 5000 }"));
    CHECK(profile_load("bad1.json", &p, err, sizeof err) != 0);
    CHECK(write_tmp("bad2.json", "{ \"name\": \"x\" }"));
    CHECK(profile_load("bad2.json", &p, err, sizeof err) != 0);
    CHECK(write_tmp("bad3.json", "{ \"name\": \"x\", \"fundamental_hz\": 58.27, \"position_trim_cents\": [0,0,0] }"));
    CHECK(profile_load("bad3.json", &p, err, sizeof err) != 0);
    CHECK(write_tmp("bad4.json", "{ \"name\": \"x\", \"fundamental_hz\": 58.27, \"valve_count\": 2, \"valve_mode\": \"dependent\", \"valve1_semitones\": 5, \"valve2_semitones\": 4 }"));
    CHECK(profile_load("bad4.json", &p, err, sizeof err) != 0);   /* dependent needs combined_semitones */
    remove("bad1.json"); remove("bad2.json"); remove("bad3.json"); remove("bad4.json");
    TEST_DONE();
}
