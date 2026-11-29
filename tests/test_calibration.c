/* User calibration: file round trip, validation with rollback, parameter editing. No SDL. */
#include "test_common.h"
#include "calibration.h"
#include "slide.h"
#include "pitch.h"
#include <stdlib.h>

#define DIR "cal_test_tmp/nested"

static void write_text(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (f) { fputs(text, f); fclose(f); }
}

static void test_path(void)
{
    InstrumentProfile t, dep;
    char a[256], b[256];
    CHECK(load_profile("tenor_bb.json", &t) && load_profile("bass_dependent.json", &dep));
    CHECK(calibration_path(&t, DIR, a, sizeof a) == 0);
    CHECK(strcmp(a, DIR "/tenor.cal.json") == 0);
    CHECK(calibration_path(&dep, DIR, b, sizeof b) == 0);
    CHECK(strcmp(b, DIR "/bass_dep_.cal.json") == 0);         /* punctuation is made filename-safe */
    CHECK(calibration_path(&t, DIR, a, 8) != 0);              /* too small a buffer is an error, not a truncation */
}

static void test_roundtrip(void)
{
    InstrumentProfile bass, fresh, orig;
    char path[256], err[128];
    int i;
    CHECK(load_profile("bass_independent.json", &bass) && load_profile("bass_independent.json", &fresh));
    orig = bass;
    calibration_path(&bass, DIR, path, sizeof path);
    remove(path);

    CHECK(calibration_load(&fresh, path, err, sizeof err) == 1);   /* no file yet: not an error */
    CHECK(memcmp(&fresh, &orig, sizeof fresh) == 0);

    CHECK(cal_param_set(&bass, 2, 12.5, err, sizeof err) == 0);    /* position 4 */
    CHECK(cal_param_set(&bass, 5, -7.25, err, sizeof err) == 0);   /* position 7: also rescales slide travel */
    CHECK(cal_param_set(&bass, 6, 9.0, err, sizeof err) == 0);     /* F valve */
    CHECK(cal_param_set(&bass, 7, -4.0, err, sizeof err) == 0);    /* Gb valve */
    CHECK(calibration_save(&bass, path, err, sizeof err) == 0);

    CHECK(calibration_load(&fresh, path, err, sizeof err) == 0);
    for (i = 0; i < cal_param_count(&bass); i++) CHECK_NEAR(cal_param_get(&fresh, i), cal_param_get(&bass, i), 1e-6);
    for (i = 0; i < SL_NUM_POSITIONS; i++) CHECK_NEAR(fresh.marker_ext_m[i], bass.marker_ext_m[i], 1e-9);
    CHECK_NEAR(fresh.valve_extra_m[0], bass.valve_extra_m[0], 1e-9);
    CHECK_NEAR(fresh.combined_extra_m, bass.combined_extra_m, 1e-9);
    CHECK(fresh.valve_extra_m[0] != orig.valve_extra_m[0]);        /* and it really changed something */

    remove(path);
}

static void test_bad_files_leave_profile_untouched(void)
{
    InstrumentProfile t, orig;
    char path[256], err[128];
    CHECK(load_profile("tenor_bb.json", &t));
    orig = t;
    calibration_path(&t, DIR, path, sizeof path);

    write_text(path, "{ \"position_trim_cents\": [0, 1, 2] }");                       /* wrong length */
    CHECK(calibration_load(&t, path, err, sizeof err) == -1);
    CHECK(memcmp(&t, &orig, sizeof t) == 0);

    write_text(path, "{ \"position_trim_cents\": [0, 0, 0, 999, 0, 0, 0] }");         /* out of range */
    CHECK(calibration_load(&t, path, err, sizeof err) == -1);
    CHECK(memcmp(&t, &orig, sizeof t) == 0);

    write_text(path, "{ \"position_trim_cents\": [0, 0, 0, 0, 0, 0, -140] }");        /* beyond the allowed trim */
    CHECK(calibration_load(&t, path, err, sizeof err) == -1);
    CHECK(memcmp(&t, &orig, sizeof t) == 0);

    write_text(path, "{ \"position_trim_cents\": [0, 0, 0, 0, 0, 0, 0], \"valve1_trim_cents\": 900 }");
    {
        InstrumentProfile tf, tf0;
        load_profile("tenor_f.json", &tf);
        tf0 = tf;
        CHECK(calibration_load(&tf, path, err, sizeof err) == -1);                   /* valve trim out of range */
        CHECK(memcmp(&tf, &tf0, sizeof tf) == 0);
    }

    write_text(path, "this is not json");                                             /* garbage: reported, nothing applied */
    CHECK(calibration_load(&t, path, err, sizeof err) == -1);
    CHECK(strstr(err, "no calibration data") != NULL);
    CHECK(memcmp(&t, &orig, sizeof t) == 0);

    remove(path);
}

static void test_param_editing(void)
{
    InstrumentProfile t, tf, alto;
    char err[128], name[32];
    double before;
    CHECK(load_profile("tenor_bb.json", &t) && load_profile("tenor_f.json", &tf) && load_profile("alto_eb.json", &alto));
    CHECK(cal_param_count(&alto) == 6 && cal_param_count(&tf) == 7);
    cal_param_name(&t, 0, name, sizeof name);  CHECK(strcmp(name, "Position 2") == 0);
    cal_param_name(&t, 5, name, sizeof name);  CHECK(strcmp(name, "Position 7") == 0);
    cal_param_name(&tf, 6, name, sizeof name); CHECK(strcmp(name, "F valve") == 0);

    CHECK(cal_all_zero(&t));
    before = cal_param_physical_cm(&t, 2);                       /* position 4 */
    CHECK(cal_param_set(&t, 2, 10.0, err, sizeof err) == 0);
    CHECK(!cal_all_zero(&t));
    CHECK(cal_param_physical_cm(&t, 2) > before);                /* positive trim: marker sits further out */
    /* 10 cents of position is about 1 cm on a ~28 cm offset: 1 cent ~ 1 mm. Catches unit mix-ups. */
    CHECK(cal_param_physical_cm(&t, 2) / before > 1.02 && cal_param_physical_cm(&t, 2) / before < 1.06);

    CHECK(cal_param_set(&t, 2, 5000.0, err, sizeof err) == 0);   /* clamped, not rejected */
    CHECK_NEAR(cal_param_get(&t, 2), CAL_MAX_POSITION_TRIM, 1e-9);
    CHECK(cal_param_set(&t, 3, -5000.0, err, sizeof err) == 0);  /* worst case for neighbours: +45 then -45 */
    CHECK(slide_marker_s(&t, 4) > slide_marker_s(&t, 3));        /* markers still in order */

    CHECK(cal_param_set(&t, 99, 1.0, err, sizeof err) == -1);    /* nonsense index */

    CHECK(cal_param_set(&tf, 6, 6.0, err, sizeof err) == 0);     /* F valve trim changes its tubing length */
    {
        InstrumentProfile ref;
        load_profile("tenor_f.json", &ref);
        CHECK(tf.valve_extra_m[0] > ref.valve_extra_m[0]);
    }
    cal_reset_all(&t);
    CHECK(cal_all_zero(&t));
}

static void test_calibration_moves_the_marker_not_the_music(void)
{
    /* Position k's marker is where position k sits on the slide. Moving it must (a) move the marker's s,
     * (b) leave the pitch AT the marker exactly in tune, (c) leave position 1 alone. */
    InstrumentProfile t;
    char err[128];
    double s_before, s_after;
    PitchResult r;
    CHECK(load_profile("tenor_bb.json", &t));
    s_before = slide_marker_s(&t, 3);
    CHECK(cal_param_set(&t, 2, 25.0, err, sizeof err) == 0);      /* position 4 */
    s_after = slide_marker_s(&t, 3);
    CHECK(s_after != s_before);
    pitch_compute(&t, s_after, 0, 4, &r);                         /* 4th position, partial 4 = Gb3 */
    CHECK_NEAR(r.cents, 0.0, 0.01);
    CHECK_NEAR(slide_marker_s(&t, 0), 0.0, 0.0);
}

int main(void)
{
    test_path();
    test_roundtrip();
    test_bad_files_leave_profile_untouched();
    test_param_editing();
    test_calibration_moves_the_marker_not_the_music();
    remove("cal_test_tmp/nested");                                 /* best effort; files were removed above */
    TEST_DONE();
}
