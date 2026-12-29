#pragma once
#if __cplusplus != 201703L
#error Select C++17
#endif
static_assert(sizeof(long long) == 8, "requires a 64-bit long long");
unsigned long long combine(unsigned long long prefix, long long suffix);
template<class... Parts> constexpr auto sum_words(Parts... parts) {
    return (0ULL + ... + parts);
}
unsigned long long library_sum(unsigned a, unsigned b);
