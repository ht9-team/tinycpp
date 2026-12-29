#include <stdio.h>
#include <stdint.h>
#include <string.h>

int main() {
    uint64_t bits = 0x7ff8000000000042ULL;
    double nan;
    memcpy(&nan, &bits, sizeof nan);
    bits = 0x7ff0000000000000ULL;
    double inf;
    memcpy(&inf, &bits, sizeof inf);
    int n = printf("%.0f %.0f %.2f %.2f %#.0f %lf\n", 2.5, 3.5, 9.999, -0.0, .5, .125);
    if (n < 0) return 1;
    n += fprintf(stdout, "%+.17g %.17g %.17g %.5E %.0e\n",
                 0x1p-1074, 0x1.fffffffffffffp1023, 0x1.0000000000001p0, 1.25e100, 9.99);
    n += printf("%#g %.0g %g %.3g %.3g %.3g %.3g\n", 0., .25, 12.5, .00009999, .00000999, 999.9, 999.4);
    n += printf("[%+09.2f][%-*.3f][%.*g][% *.*F][%.*f]\n", -1.25, 12, .125, 4, 10000., -10, 2, 1., -1, .75);
    n += printf("[%+08f][%G][%F][%e]\n", inf, -inf, nan, nan);
    n += printf("%d %d %d %d %d %d %.1f %.1f %.1f %.1f %.1f %.1f %.1f %.1f %d %.1f %d\n",
                1, 2, 3, 4, 5, 6, 1., 2., 3., 4., 5., 6., 7., 8., 9, 10., 11);
    n += printf("%.1024f\n", 0x1.fffffffffffffp1023);
    if (printf("length=%d\n", n) < 0) return 2;
#ifdef TCPP_FREESTANDING
    if (printf("%.*f", 1025, 1.) != -1 || printf("%*f", 4097, 1.) != -1) return 3;
#endif
    return 0;
}
