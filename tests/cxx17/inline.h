#pragma once
inline int shared_value = 4;
inline constexpr int factor = 3;
constexpr int scale(int n) { return n * factor; }
[[nodiscard]] inline int increment() { return ++shared_value; }
struct Reader { int read() const { return shared_value; } };
int *other_address();
int other_increment();
