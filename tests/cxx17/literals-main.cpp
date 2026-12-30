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
template<char... C> constexpr int operator"" _digits() { return sizeof...(C); }
template<char... C> constexpr int operator"" _sum() { return (0 + ... + C); }
template<char... C> constexpr int operator"" _chosen() { return -1; }
constexpr int operator"" _chosen(unsigned long long n) { return n; }
static_assert(0x1f_digits == 4 && 1'234_digits == 5 && 1.0e+3_digits == 6);
static_assert(61_chosen == 61 && 1.2_chosen == -1);
static_assert(123_sum == '1' + '2' + '3' && 123_sum == operator"" _sum<'1','2','3'>());
static_assert(operator"" _digits<>() == 0);
static_assert(1e9999_digits == 6);
static_assert(123456789012345678901234567890123456789012345678901234567890_digits == 60);
template<char... C> constexpr int operator"" _grade() { return sizeof...(C); }
template<> constexpr int operator"" _grade<'4','2'>() { return 100; }
template<> constexpr int operator"" _grade<>() { return -1; }
static_assert(42_grade == 100 && 24_grade == 2 && operator"" _grade<>() == -1);
template<class T> int offset(T n) { return n + 1; }
template<> constexpr int offset<int>(int n) { return n + 2; }
static_assert(offset(40) == 42 && offset<int>(0) == 2);
template<int N> int code() { return N; }
template<> int code<3>();
int run_code() { return code<3>() + code<4>(); }
template<> int code<3>() { return 38; }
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
    auto grade = &operator"" _grade<'4','2'>;
    auto add = &offset<int>;
    if (grade() != 100 || run_code() != 42 || add(40) != 42 || offset(41L) != 42) return 7;
    auto digits = &operator"" _digits<'7','8'>;
    if (digits() != 78_digits || 456_sum != '4' + '5' + '6') return 6;
    auto twice = &operator"" _twice;
    if (twice(21) != 42 || 21_twice != 42) return 1;
    if ('x'_kind != 'x' + 1 || L'x'_kind != 'x' + 2) return 2;
    if (u'中'_kind != 0x4e30 || U'🙂'_kind != 0x1f646) return 3;
    if (!0xF'a_w || !"a\0b"_w) return 4;
    return !uR"(🙂)" "中"_units;
}
