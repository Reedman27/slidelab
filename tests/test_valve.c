#include "test_common.h"
#include "valve.h"

int main(void)
{
    InstrumentProfile t, tf, b, bd;
    ValveState v;
    int i;
    if (!load_profile("tenor_bb.json", &t) || !load_profile("tenor_f.json", &tf) ||
        !load_profile("bass_independent.json", &b) || !load_profile("bass_dependent.json", &bd)) return 1;

    CHECK(t.valve_count == 0 && tf.valve_count == 1 && b.valve_count == 2);
    CHECK_NEAR(valve_extra_length_m(&t, 0), 0, 0);
    CHECK_NEAR(valve_extra_length_m(&t, 3), 0, 0);
    CHECK_NEAR(valve_extra_length_m(&tf, 1), tf.valve_extra_m[0], 0);
    CHECK_NEAR(valve_extra_length_m(&tf, 2), 0, 0);        /* no second valve */

    CHECK(valve_extra_length_m(&b, 1) > valve_extra_length_m(&b, 2));     /* F tubing longer than Gb */
    CHECK_NEAR(valve_extra_length_m(&b, 3), valve_extra_length_m(&b, 1) + valve_extra_length_m(&b, 2), 1e-12);
    CHECK(valve_extra_length_m(&bd, 3) < valve_extra_length_m(&b, 3));    /* dependent D is exact, independent sum is longer */
    /* Dependent: the second lever alone does nothing; it only works on top of the first. */
    CHECK_NEAR(valve_extra_length_m(&bd, 2), 0.0, 0.0);
    CHECK(valve_effective_mask(&bd, 2) == 0 && valve_effective_mask(&bd, 3) == 3 && valve_effective_mask(&bd, 1) == 1);
    CHECK(strcmp(valve_config_label(&bd, 2), "Bb") == 0);
    CHECK(strcmp(valve_config_label(&bd, 3), "D") == 0);
    CHECK(valve_effective_mask(&b, 2) == 2);               /* independent: second valve alone is a real Gb */

    CHECK(strcmp(valve_config_label(&b, 0), "Bb") == 0);
    CHECK(strcmp(valve_config_label(&b, 1), "F") == 0);
    CHECK(strcmp(valve_config_label(&b, 2), "Gb") == 0);
    CHECK(strcmp(valve_config_label(&b, 3), "D") == 0);
    CHECK(strcmp(valve_config_label(&tf, 3), "F") == 0);   /* masked to valve 1 only */

    valve_state_init(&v);
    valve_toggle(&v, &tf, 0); CHECK(v.mask == 1);
    valve_toggle(&v, &tf, 1); CHECK(v.mask == 1);          /* tenor F has no valve 2 */
    valve_toggle(&v, &tf, 0); CHECK(v.mask == 0);
    valve_set(&v, &b, 0, 1); valve_set(&v, &b, 1, 1); CHECK(v.mask == 3);   /* both bass triggers at once */
    valve_set(&v, &b, 0, 0); CHECK(v.mask == 2);

    for (i = 0; i < 100; i++) valve_animate(&v, 0.01);
    CHECK_NEAR(v.travel[1], 1.0, 0); CHECK_NEAR(v.travel[0], 0.0, 0);
    valve_animate(&v, 0.001); CHECK(v.travel[1] <= 1.0);
    TEST_DONE();
}
