#pragma once
inline int shared_value = 4;
inline constexpr int factor = 3;
constexpr int scale(int n) { return n * factor; }
[[nodiscard]] inline int increment() { return ++shared_value; }
struct Reader {
    static constexpr int limits[4] = {19, 23, 42};
    int read() const { return shared_value; }
};
struct LimitPair { int low, high; };
inline constexpr LimitPair bounds{1, 42};
inline constexpr const int *upper = &bounds.high;
const int *other_upper();
const int *other_limits();
inline constexpr const int *third_limit = Reader::limits + 2;
const int *other_third();
int *other_address();
int other_increment();
