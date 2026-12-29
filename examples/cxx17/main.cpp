#include "wide.h"
extern "C" int puts(const char *);
static_assert(0b101'010 == 052);
static_assert(0xffff'ffffU + 1U == 0);
static_assert(0xffff'ffff'ffff'ffffULL / 3 == 0x5555'5555'5555'5555ULL);
static_assert(1ULL << 63 == 0x8000000000000000ULL);
struct Layout {
    static_assert(sizeof(4'294'967'296) == 8);
    unsigned long long bits;
};
long long limit = -9'223'372'036'854'775'807LL - 1;
unsigned long long all = 18446744073709551615ull;
long long fallback(long long n = 0x1'2345'6789LL) { return n; }
int main() {
    static_assert(__cplusplus == 201703L);
    Layout v = {combine(0x89abcdef, -2LL)};
    if (v.bits != 0x89ab'cdef'ffff'fffeULL) return 1;
    if ((all >> 32) != 0xffffffffU || limit / 2 != -4611686018427387904LL) return 2;
    if (fallback() != 0x123456789LL || (all & 0777) != 511) return 3;
    if (0xffff'ffffU < 1 || (0xffffffffU + 1LL) != 4294967296LL) return 4;
    static_assert(sizeof(sum_words()) == 8);
    if (library_sum(20, 22) != 42 || sum_words(20U, 22U) != 42) return 5;
    if (sum_words(0xffffffffU, 1U, 5ULL) != 0x100000005ULL) return 6;
    puts("C++17 integers OK");
}
