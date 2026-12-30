int left = 20;
constexpr int base = 21;
template<decltype(auto)... V> int exact_sum() { return (0 + ... + V); }
int read_sum() { return exact_sum<(left), base, 1>(); }
int main() {
    ++left;
    if (read_sum() != 43) return 1;
    --left;
    return read_sum() != 42;
}
