struct Counts {
    int total;
    int hits[16];
    constexpr int &operator[](int n) { return hits[n]; }
    constexpr const int &operator[](int n) const { return hits[n]; }
};
struct Keys {
    static constexpr int keys[4] = {3, 1, 3, 5};
    static constexpr Counts table = [] {
        Counts counts{};
        for (int i = 0; i != 4; ++i) {
            ++counts[keys[i]];
            ++counts.total;
        }
        return counts;
    }();
};
static_assert(Keys::table.total == 4);
static_assert(Keys::table[1] == 1 && Keys::table[3] == 2 && Keys::table[15] == 0);
int main() {
    Counts copy = Keys::table;
    ++copy[5];
    return copy[5] != 2 || Keys::table[5] != 1 || copy[3] != 2;
}
