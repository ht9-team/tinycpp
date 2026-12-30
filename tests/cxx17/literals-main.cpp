#include "literals.h"

static_assert(sizeof(int unsigned short) == 2 && sizeof(long int unsigned long) == 8);
static_assert((char unsigned)-1 > 0 && (short int signed)-1 < 0);
constexpr unsigned long long operator"" _keep(long long unsigned n) { return n; }
constexpr unsigned long operator"" _length(const char *s, unsigned long n) { return n; }
constexpr char operator"" _first(const char *s) { return s[0]; }
static_assert(18446744073709551615_keep == 0xffffffffffffffffULL);
static_assert(0b10'10_keep == 10 && 052_keep == 42);
static_assert(123456789012345678901234567890_first == '1');
static_assert(.25e+1_first == '.' && 0x1.fp3_first == '0');
static_assert("a"_length "b" "c"_length == 3);
static_assert(R"tag(a\
b)tag"_length == 4);
static_assert(operator"" _keep(42) == 42);
namespace units {
    constexpr int operator"" _days(unsigned long long n) { return n * 24; }
    static_assert(2_days == 48);
}
namespace ticks {
    constexpr int operator"" _ticks(unsigned long long n) { return n + 2; }
}
using namespace units;
static_assert(3_days == 72);

#define _length 99
#define JOIN(a, b) a ## b
static_assert("abc"_length == 3 && JOIN(42, _keep) == 42);
int main() {
    using ticks::operator"" _ticks;
    if (40_ticks != 42) return 5;
    auto twice = &operator"" _twice;
    if (twice(21) != 42 || 21_twice != 42) return 1;
    if ('x'_kind != 'x' + 1 || L'x'_kind != 'x' + 2) return 2;
    if (u'中'_kind != 0x4e30 || U'🙂'_kind != 0x1f646) return 3;
    if (!0xF'a_w || !"a\0b"_w) return 4;
    return !uR"(🙂)" "中"_units;
}
