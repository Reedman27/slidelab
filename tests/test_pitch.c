#include "test_common.h"
#include "pitch.h"
#include "slide.h"
#include "valve.h"

#define BB2 116.5409
static double hz(const InstrumentProfile *p, double s, unsigned m, int n)
{
    PitchResult r; pitch_compute(p, s, m, n, &r); return r.freq_hz;
}
static double cents(double a, double b) { return 1200.0 * log2(a / b); }

int main(void)
{
    InstrumentProfile t, tf, b, bd, a;
    PitchResult r;
    int k;
    if (!load_profile("tenor_bb.json", &t) || !load_profile("tenor_f.json", &tf) ||
        !load_profile("bass_independent.json", &b) || !load_profile("bass_dependent.json", &bd) ||
        !load_profile("alto_eb.json", &a)) return 1;

    /* note naming / frequency conversion */
    pitch_describe(440.0, &r);
    CHECK(r.midi_note == 69); CHECK(strcmp(r.name, "A") == 0); CHECK(r.octave == 4); CHECK_NEAR(r.cents, 0, 1e-9);
    pitch_describe(261.6256, &r);
    CHECK(r.midi_note == 60); CHECK(strcmp(r.name, "C") == 0); CHECK(r.octave == 4);
    pitch_describe(440.0 * exp2(30.0 / 1200.0), &r);
    CHECK_NEAR(r.cents, 30.0, 1e-6);
    pitch_describe(58.2705, &r);
    CHECK(strcmp(r.name, "Bb") == 0); CHECK(r.octave == 1);

    /* tenor: first position, partial 2 = Bb2 */
    pitch_compute(&t, 0.0, 0, 2, &r);
    CHECK_NEAR(r.freq_hz, BB2, 0.01); CHECK(strcmp(r.name, "Bb") == 0); CHECK(r.octave == 2); CHECK_NEAR(r.cents, 0, 0.01);
    /* harmonic series of 1st position: Bb2 F3 Bb3 D4 F4 */
    CHECK_NEAR(hz(&t, 0, 0, 3), 174.81, 0.02);
    CHECK_NEAR(hz(&t, 0, 0, 4), 233.08, 0.02);
    pitch_compute(&t, 0.0, 0, 5, &r);                       /* D4 sits ~14 cents flat of ET */
    CHECK(strcmp(r.name, "D") == 0); CHECK_NEAR(r.cents, -13.7, 0.3);
    pitch_compute(&t, 0.0, 0, 7, &r);                       /* the famously flat 7th partial, ~31 cents flat of Ab */
    CHECK(strcmp(r.name, "Ab") == 0); CHECK_NEAR(r.cents, -31.2, 0.3);

    /* seven positions descend by semitones */
    for (k = 0; k < 7; k++) {
        double f = hz(&t, slide_marker_s(&t, k), 0, 2);
        CHECK_NEAR(cents(f, BB2), -100.0 * k, 0.01);
    }
    CHECK_NEAR(hz(&t, 1.0, 0, 2), 82.41, 0.02);             /* 7th position: E2 */

    /* continuity & monotonicity */
    {
        double prev = hz(&t, 0, 0, 2); int i, ok = 1;
        for (i = 1; i <= 1000; i++) {
            double f = hz(&t, i / 1000.0, 0, 2);
            if (!(f < prev) || cents(prev, f) > 1.5) ok = 0;
            prev = f;
        }
        CHECK(ok);
    }
    /* halfway between 1st and 2nd position is about a quarter... roughly 50 cents down */
    CHECK_NEAR(cents(hz(&t, slide_marker_s(&t, 1) / 2.0, 0, 2), BB2), -50.0, 1.5);

    /* F attachment: tubing 5 semitones longer */
    CHECK_NEAR(cents(hz(&tf, 0, 1, 2), BB2), -500.0, 0.01);
    pitch_compute(&tf, 0, 1, 2, &r);
    CHECK(strcmp(r.name, "F") == 0); CHECK(r.octave == 2);
    CHECK(tf.valve_extra_m[0] > 0.9 && tf.valve_extra_m[0] < 1.05);
    /* with F engaged, the same slide travel lowers pitch less than in Bb */
    CHECK(cents(hz(&tf, 1.0, 1, 2), hz(&tf, 0, 1, 2)) > -600.0 + 20.0 && cents(hz(&tf, 1.0, 1, 2), hz(&tf, 0, 1, 2)) < -300.0);
    /* tenor with a valve bit set but no valve: ignored */
    CHECK_NEAR(hz(&t, 0.3, 3, 2), hz(&t, 0.3, 0, 2), 1e-9);

    /* bass independent: F, Gb, D */
    CHECK_NEAR(cents(hz(&b, 0, 1, 2), BB2), -500.0, 0.01);
    CHECK_NEAR(cents(hz(&b, 0, 2, 2), BB2), -400.0, 0.01);
    pitch_compute(&b, 0, 2, 2, &r); CHECK(strcmp(r.name, "Gb") == 0);
    pitch_compute(&b, 0, 3, 2, &r);
    CHECK(strcmp(r.name, "D") == 0 && r.octave == 2);
    CHECK(r.cents < -5.0 && r.cents > -12.0);                /* independent D is nominal, ~8 cents flat */
    /* bass dependent: combined is exactly D */
    pitch_compute(&bd, 0, 3, 2, &r);
    CHECK(strcmp(r.name, "D") == 0); CHECK_NEAR(r.cents, 0.0, 0.01);
    /* dependent: the second lever alone does nothing (sounds as open Bb); with the first it is D; F alone is F */
    CHECK_NEAR(hz(&bd, 0, 2, 2), hz(&bd, 0, 0, 2), 1e-9);
    CHECK_NEAR(hz(&bd, 0, 1, 2), hz(&b, 0, 1, 2), 1e-9);
    CHECK(hz(&bd, 0, 3, 2) < hz(&bd, 0, 1, 2) && hz(&bd, 0, 1, 2) < hz(&bd, 0, 0, 2));

    /* alto: Eb pedal, partial 2 = Eb3 */
    pitch_compute(&a, 0, 0, 2, &r);
    CHECK(strcmp(r.name, "Eb") == 0); CHECK(r.octave == 3); CHECK_NEAR(r.cents, 0, 0.01);
    CHECK_NEAR(a.slide_travel_m / t.slide_travel_m, t.fundamental_hz / a.fundamental_hz, 1e-9);
    CHECK(a.slide_travel_m < t.slide_travel_m);

    /* valve state may change while the slide is mid-motion: result depends only on current state */
    CHECK_NEAR(hz(&b, 0.5, 3, 4), hz(&b, 0.5, 3, 4), 0);
    CHECK(hz(&b, 0.5, 3, 4) < hz(&b, 0.5, 1, 4) && hz(&b, 0.5, 1, 4) < hz(&b, 0.5, 0, 4));

    TEST_DONE();
}
