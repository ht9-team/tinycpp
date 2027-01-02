#include <stdio.h>
#include <string.h>

int main() {
    long long low = -9223372036854775807LL - 1;
    unsigned long long high = 18446744073709551615ULL;
    int n = printf("%lld %lli %llu %ld %zu %d %i %u %lld\n", 6000000008LL, low, high,
                   -5000000000L, sizeof(low), -42, 0, 4294967295U, 4294967297LL);
    if (n < 0) return 1;
    n += printf("[%hhd][%hhu][%hd][%hu][%#llo][%#llx][%#llX]\n",
                (signed char)-128, (unsigned char)255, (short)-32768, (unsigned short)65535, high, high, high);
    n += printf("[%+06d][% 6i][%#010x][%-#12X][%*.*lld][%.*u][%#o]\n",
                -42, 42, 0xabu, 0x2au, -8, 5, -42LL, -1, 5u, 7u);
    n += printf("[%.0d][%+.0d][%#.0o][%#.0x][%#x][%#.5o][%08.5d]\n", 0, 0, 0u, 0u, 0u, 7u, -12);
    if (printf("length=%d\n", n) < 0) return 2;
    const char *expected = "0x000000000000002a/-9223372036854775808";
    for (int size = 0; size <= 42; ++size) {
        char buf[44];
        memset(buf, '!', sizeof(buf));
        int got = snprintf(buf + 1, size, "%#018llx/%lld", 42ULL, low);
        if (got != (int)strlen(expected) || buf[0] != '!' || buf[1 + size] != '!') return 3;
        int kept = size > got ? got : size - 1;
        if (size && (buf[1 + kept] || memcmp(buf + 1, expected, kept))) return 4;
    }
    if (snprintf(nullptr, 0, "%*.*llu", 4096, 1024, high) != 4096) return 5;
#ifdef TCPP_FREESTANDING
    char buf[4];
    if (snprintf(buf, sizeof(buf), "ok%.*d", 1025, 42) != -1 || strcmp(buf, "ok")) return 6;
#endif
    return 0;
}
