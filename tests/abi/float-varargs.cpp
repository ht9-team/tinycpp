#include <stdio.h>
#include <stdarg.h>

int report(double first, const char *fmt, ...) {
    if (first != 1.25) return -1;
    va_list ap;
    va_start(ap, fmt);
    int result = vfprintf(stdout, fmt, ap);
    va_end(ap);
    return result;
}
int main() {
    int n = report(1.25, "%d %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %d\n",
                   42, .5f, 1.5, 2.5f, 3.5, 4.5f, 5.5, 6.5f, 7.5, 8.5f, 17);
    if (n < 0) return 1;
    return printf("%.1f %d %.1f\n", 1.5f, 42, 2.5) < 0;
}
