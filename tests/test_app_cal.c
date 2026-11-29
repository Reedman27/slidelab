/* The calibration workflow as the player drives it: toggle, select, nudge, save, restart, restore. */
#include "test_common.h"
#include "app.h"
#include "slide.h"
#include <stdlib.h>

#define DIR "cal_app_tmp/cfg"

static App app;   /* large: keep off the stack */

static void load_app(App *a)
{
    const char *files[] = {"alto_eb.json", "tenor_bb.json", "bass_independent.json"};
    int i;
    memset(a, 0, sizeof *a);
    for (i = 0; i < 3; i++) if (load_profile(files[i], &a->profiles[i])) a->profile_count++;
    app_init_play(a);
}

int main(void)
{
    char path[256];
    InstrumentProfile *tenor;
    double marker_before;

    load_app(&app);
    CHECK(app.profile_count == 3);
    app_cal_load_all(&app, DIR);                       /* nothing saved yet: silently nominal */
    app_select(&app, 1);
    tenor = &app.profiles[1];
    calibration_path(tenor, DIR, path, sizeof path);
    remove(path);
    CHECK(cal_all_zero(tenor));

    app_cal_toggle(&app);
    CHECK(app.cal_mode == 1);
    app_cal_select(&app, +2);                          /* Position 4 */
    CHECK(app.cal_sel == 2);
    CHECK_NEAR(app.inst.s, slide_marker_s(tenor, 3), 1e-12);     /* slide snapped onto the marker */
    marker_before = tenor->marker_ext_m[3];

    app_cal_adjust(&app, +10.0);
    CHECK_NEAR(cal_param_get(tenor, 2), 10.0, 1e-9);
    CHECK(app.cal_dirty[1] == 1);
    CHECK(tenor->marker_ext_m[3] > marker_before);
    CHECK_NEAR(app.inst.s, slide_marker_s(tenor, 3), 1e-12);     /* and stays on it as it moves */
    app_cal_adjust(&app, -0.1);                                  /* fine step (what Shift does) */
    CHECK_NEAR(cal_param_get(tenor, 2), 9.9, 1e-9);

    app_cal_select(&app, -3);                          /* wraps around past the first parameter */
    CHECK(app.cal_sel == cal_param_count(tenor) - 1);

    app_cal_select(&app, +1);                          /* back to Position 2 */
    app_cal_adjust(&app, -1000.0);                     /* hit the limit: clamped with a message, not corrupted */
    CHECK_NEAR(cal_param_get(tenor, 0), -CAL_MAX_POSITION_TRIM, 1e-9);
    CHECK(strstr(app.cal_msg, "limit") != NULL);

    app_cal_save(&app);
    CHECK(app.cal_dirty[1] == 0);
    CHECK(strncmp(app.cal_msg, "saved", 5) == 0);

    /* "restart": a brand-new App picks the calibration up; other instruments are untouched. */
    load_app(&app);
    app_cal_load_all(&app, DIR);
    CHECK_NEAR(cal_param_get(&app.profiles[1], 2), 9.9, 1e-6);
    CHECK(cal_all_zero(&app.profiles[0]) && cal_all_zero(&app.profiles[2]));
    CHECK(app.cal_dirty[1] == 0);

    /* switching to an instrument with fewer parameters keeps the selection valid */
    app_select(&app, 2);                               /* bass: 8 parameters */
    app.cal_mode = 1;
    app.cal_sel = 7;
    app_select(&app, 0);                               /* alto: 6 parameters */
    CHECK(app.cal_sel == 5);

    /* reset one / reset all */
    app_select(&app, 1);
    app.cal_sel = 2;
    app_cal_reset(&app, 0);
    CHECK_NEAR(cal_param_get(&app.profiles[1], 2), 0.0, 1e-12);
    CHECK(app.cal_dirty[1] == 1);
    app_cal_adjust(&app, 5.0);
    app_cal_reset(&app, 1);
    CHECK(cal_all_zero(&app.profiles[1]));

    /* an unwritable location is reported, never crashes, never claims success */
    app.cal_dir = "/proc/definitely/not/writable";
    app_cal_save(&app);
    CHECK(strncmp(app.cal_msg, "error", 5) == 0);
    CHECK(app.cal_dirty[1] == 1);

    calibration_path(&app.profiles[1], DIR, path, sizeof path);
    remove(path);
    TEST_DONE();
}
