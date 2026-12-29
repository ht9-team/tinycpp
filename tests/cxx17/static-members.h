#pragma once
class Meter {
    static constexpr int unit = 3;
    static int offset;
public:
    static const long bias = -4294967297L;
    int value;
    static constexpr int scale(int x) noexcept { return x * unit; }
    static constexpr int limit = unit * 14;
    static_assert(limit == 42);
    static int add(int n);
    static int current() { return count + offset; }
    int read() const { return current() + value; }
    inline static int count = 1;
};
int *other_count();
const int *other_limit();
const long *other_bias();
