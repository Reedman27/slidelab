/* Exercise 1 (compiler error). Build it:
 *     cc -std=c99 -Wall -Wextra ex1_missing_declaration.c -o ex1 -lm
 * It does not compile. Read the FIRST error message, find the line it names,
 * and explain in one sentence what the compiler does not know at that point.
 * Then fix it in two different ways (hint: SlideLab's .h files show one of them). */
#include <math.h>
#include <stdio.h>

int main(void)
{
    /* partial 2 of a Bb tenor (tube 2.945 m, speed of sound 343.2 m/s) */
    double f = partial_freq_hz(343.2, 2.945, 2);
    printf("%.2f Hz\n", f);
    return 0;
}

/* f = n * c / (2 L): the same formula as pitch_partial_freq_hz() in src/pitch.c */
double partial_freq_hz(double c, double length_m, int partial)
{
    return partial * c / (2.0 * length_m);
}
