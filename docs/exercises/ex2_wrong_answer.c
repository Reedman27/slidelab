/* Exercise 2 (runtime bug: it compiles cleanly and prints a wrong answer). Build and run:
 *     cc -std=c99 -Wall -Wextra ex2_wrong_answer.c -o ex2 -lm && ./ex2
 * Expected output (compare src/pitch.c, pitch_describe()):
 *     B-flat 2 = 116.54 Hz is MIDI note 46.00, 0.0 cents from the nearest note
 *     A4 = 440.00 Hz is MIDI note 69.00, 0.0 cents from the nearest note
 *     slightly sharp A4 = 442.00 Hz is MIDI note 69.08, 7.9 cents from the nearest note
 * Before changing anything, PREDICT which line is wrong by reading the numbers it prints.
 * Then find it, fix it, and explain why the original line gives that result. */
#include <math.h>
#include <stdio.h>

static double midi_from_hz(double f)
{
    return 69 + 12 * log2(f / 440);
}

static double cents_from_nearest(double midi)
{
    long nearest = lround(midi);
    return (midi - nearest) * 100;
}

static void show(const char *label, double f)
{
    double m = midi_from_hz(f);
    printf("%s = %.2f Hz is MIDI note %.2f, %.1f cents from the nearest note\n", label, f, m, cents_from_nearest(m));
}

int main(void)
{
    int semitones_below_a4 = 23;
    double ratio = pow(2, -semitones_below_a4 / 12);   /* B-flat 2 is 23 semitones below A4 */
    show("B-flat 2", 440.0 * ratio);
    show("A4", 440.0);
    show("slightly sharp A4", 442.0);
    return 0;
}
