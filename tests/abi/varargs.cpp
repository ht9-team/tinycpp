#include <stdio.h>
#include <stdarg.h>
int show(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int result = vfprintf(stdout, fmt, ap);
    va_end(ap);
    return result;
}
int main() {
    return show("%s %d %d %d %d %d %d %zu\n", "numbers", 1, 2, 3, 4, 5, 6, (size_t)7) != 22;
}
