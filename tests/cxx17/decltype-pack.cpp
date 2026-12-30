int left = 20;
constexpr int base = 21;
template<decltype(auto)... V> int exact_sum() { return (0 + ... + V); }
int main() {
    ++left;
    if (exact_sum<(left), base, 1>() != 43) return 1;
    --left;
    return exact_sum<(left), base, 1>() != 42;
}
