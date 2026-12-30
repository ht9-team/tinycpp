constexpr int weights[5] = {7, 11, 24};
constexpr char label[] = "abc";
static_assert(weights[0] == 7 && weights[2] == 24 && weights[4] == 0);
static_assert(label[1] == 'b' && label[3] == 0);
static_assert((weights + 5) - weights == 5);
static_assert(*(weights + 5 - 3) == 24 && 1[weights] == 11);

constexpr int sum(const int *p, const int *end) {
    int total = 0;
    while (p != end) {
        total += *p;
        ++p;
    }
    return total;
}
static_assert(sum(weights, weights + 5) == 42);
constexpr int pick(const int (&items)[5], int i) { return items[i]; }
static_assert(pick(weights, 1) == 11);

constexpr int accumulate(int initial) {
    constexpr int data[] = {2, 4, 8, 16};
    static_assert(data[0] + data[3] == 18);
    int value = initial;
    for (int x : data) value += x;
    return value;
}
static_assert(accumulate(12) == 42);

template<class T> constexpr int captured() {
    constexpr T values[5] = {1, 2, 4, 8};
    int count = 0;
    int total = [&] {
        int running = 0;
        for (auto item : values) {
            running += item;
            ++count;
        }
        return running + values[2];
    }();
    return total + count;
}
static_assert(captured<int>() == 24 && captured<short>() == 24);

int main() {
    constexpr unsigned long wide[] = {4294967296UL, 3};
    static_assert(wide[0] + wide[1] == 4294967299UL);
    if (sum(weights, weights + 5) != 42 || pick(weights, 1) != 11) return 1;
    if (accumulate(12) != 42 || captured<int>() != 24 || captured<short>() != 24) return 2;
    return wide[0] != 4294967296UL || label[3] != 0;
}
