/* Exercise 3 (a function that does not change what you expect). Build and run:
 *     cc -std=c99 -Wall -Wextra ex3_pointer.c -o ex3 && ./ex3
 * It prints "slide is now 1.400" but should print "slide is now 1.000".
 * 1. Why does clamp_slide() not change `s` in main()?
 * 2. Fix it the way SlideLab does in instrument_set_slide() (src/instrument.c):
 *    which is better here, returning the value or passing a pointer? Why?
 * 3. Write the other version too, and change main() to use it. */
#include <stdio.h>

static void clamp_slide(double s)
{
    if (s < 0.0) s = 0.0;
    if (s > 1.0) s = 1.0;
}

int main(void)
{
    double s = 1.4;          /* past the 7th position */
    clamp_slide(s);
    printf("slide is now %.3f\n", s);
    return 0;
}
