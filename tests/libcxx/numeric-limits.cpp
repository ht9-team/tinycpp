#include <limits>

struct Token {};
static_assert(!std::numeric_limits<Token>::is_specialized);
static_assert(std::numeric_limits<bool>::digits == 1 && !std::numeric_limits<bool>::is_modulo);
static_assert(!std::numeric_limits<bool>::min() && std::numeric_limits<bool>::max());
static_assert(std::numeric_limits<char>::is_signed && std::numeric_limits<char>::min() == -128);
static_assert(std::numeric_limits<signed char>::max() == 127);
static_assert(std::numeric_limits<unsigned char>::max() == 255);
static_assert(std::numeric_limits<short>::lowest() == -32768);
static_assert(std::numeric_limits<unsigned short>::max() == 65535);
static_assert(std::numeric_limits<char16_t>::max() == 65535);
static_assert(std::numeric_limits<char32_t>::max() == 4294967295U);
static_assert(std::numeric_limits<wchar_t>::digits == 31);
static_assert(std::numeric_limits<int>::min() == -2147483647 - 1);
static_assert(std::numeric_limits<const int>::max() == 2147483647);
static_assert(std::numeric_limits<volatile unsigned>::max() == 4294967295U);
static_assert(std::numeric_limits<const volatile long>::lowest() == -9223372036854775807L - 1L);
static_assert(std::numeric_limits<unsigned long>::max() == 18446744073709551615UL);
static_assert(std::numeric_limits<long long>::digits10 == 18);
static_assert(std::numeric_limits<unsigned long long>::digits == 64);
static_assert(std::numeric_limits<unsigned long long>::digits10 == 19);
static_assert(std::numeric_limits<unsigned>::is_modulo && !std::numeric_limits<int>::is_modulo);
static_assert(std::numeric_limits<int>::is_exact && std::numeric_limits<int>::is_integer);
static_assert(std::numeric_limits<int>::is_bounded && std::numeric_limits<int>::epsilon() == 0);
static_assert(std::numeric_limits<float>::is_iec559 && !std::numeric_limits<double>::is_integer);
static_assert(std::numeric_limits<float>::digits == 24 && std::numeric_limits<double>::digits == 53);
static_assert(std::numeric_limits<float>::min() == 0x1p-126f);
static_assert(std::numeric_limits<float>::denorm_min() == 0x1p-149f);
static_assert(std::numeric_limits<float>::lowest() == -0x1.fffffep127f);
static_assert(std::numeric_limits<float>::epsilon() == 0x1p-23f);
static_assert(std::numeric_limits<double>::min() == 0x1p-1022);
static_assert(std::numeric_limits<double>::denorm_min() == 0x1p-1074);
static_assert(std::numeric_limits<double>::max() == 0x1.fffffffffffffp1023);
static_assert(std::numeric_limits<double>::epsilon() == 0x1p-52);
static_assert(std::numeric_limits<const double>::max_digits10 == 17);

// Match the dependent lookup used by graph algorithms with default capacities.
template<class Cap> struct Capacity {
    Cap remaining(Cap used) const { return std::numeric_limits<Cap>::max() - used; }
};
int main() {
    Capacity<int> small;
    Capacity<long long> large;
    Capacity<unsigned long long> wide;
    if (small.remaining(7) != 2147483640) return 1;
    if (large.remaining(7) != 9223372036854775800LL) return 2;
    if (wide.remaining(7) != 18446744073709551608ULL) return 3;
    if (std::numeric_limits<double>::lowest() != -std::numeric_limits<double>::max()) return 4;
    if (std::numeric_limits<float>::max() != -std::numeric_limits<float>::lowest()) return 5;
    return 0;
}
