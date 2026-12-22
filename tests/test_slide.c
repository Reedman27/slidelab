#include "test_common.h"
#include "pitch.h"
#include "slide.h"

int main(void)
{
    InstrumentProfile t, a;
    int k;
    if (!load_profile("tenor_bb.json", &t) || !load_profile("alto_eb.json", &a)) return 1;

    CHECK_NEAR(slide_clamp(-3), 0, 0); CHECK_NEAR(slide_clamp(7), 1, 0); CHECK_NEAR(slide_clamp(0.3), 0.3, 0);
    CHECK(slide_clamp(NAN) == 0.0);
    CHECK_NEAR(slide_physical_m(&t, 0), 0, 1e-12);
    CHECK_NEAR(slide_physical_m(&t, 1), t.slide_travel_m, 1e-12);
    /* plausible real-world 7th position distance for a tenor: 55..65 cm */
    CHECK(t.slide_travel_m > 0.55 && t.slide_travel_m < 0.65);
    CHECK(a.slide_travel_m > 0.40 && a.slide_travel_m < 0.50);

    for (k = 0; k < 7; k++) {
        CHECK_NEAR(slide_position_equiv(&t, slide_marker_s(&t, k)), k + 1.0, 1e-9);
        if (k > 0) CHECK(slide_marker_s(&t, k) > slide_marker_s(&t, k - 1));
    }
    CHECK_NEAR(slide_marker_s(&t, 6), 1.0, 1e-12);
    /* position spacing widens toward the far end */
    CHECK(t.marker_ext_m[1] - t.marker_ext_m[0] < t.marker_ext_m[6] - t.marker_ext_m[5]);

    /* calibration: trimming 4th position 20 cents "far" moves its marker out but keeps its pitch */
    {
        InstrumentProfile c = t; PitchResult before, after; char err[64];
        double s_old = slide_marker_s(&t, 3), s_new;
        c.position_trim_cents[3] = 20.0;
        CHECK(profile_derive(&c, err, sizeof err) == 0);
        s_new = slide_marker_s(&c, 3);
        CHECK(c.marker_ext_m[3] > t.marker_ext_m[3]);
        pitch_compute(&t, s_old, 0, 2, &before);
        pitch_compute(&c, s_new, 0, 2, &after);
        CHECK_NEAR(before.freq_hz, after.freq_hz, 1e-6);
        CHECK_NEAR(slide_position_equiv(&c, s_new), 4.0, 1e-9);
        /* bad trims are rejected */
        c = t; c.position_trim_cents[2] = 400.0;
        CHECK(profile_derive(&c, err, sizeof err) != 0);
    }
    TEST_DONE();
}
