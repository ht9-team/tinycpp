constexpr int weights[5] = {7, 11, 24};
constexpr char label[] = "abc";
constexpr int sequence[4] = {10, sequence[0] + 2, sequence[1] + 8};
static_assert(sequence[0] + sequence[1] + sequence[2] + sequence[3] == 42);
template<class T> struct Table {
    static constexpr int values[3] = {1, 40, 1};
    static constexpr char name[5] = "data";
    enum { total = values[0] + values[1] + values[2] };
};
struct Derived : Table<int> {};
static_assert(Derived::total == 42 && Derived::name[4] == 0);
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
constexpr const int *offset(const int *p, int delta) { return p + delta; }
constexpr const int *select_item(bool last) {
    return last ? offset(weights, 5) : offset(weights, 1);
}
static_assert(select_item(true) - weights == 5 && *select_item(false) == 11);
static_assert(sum(offset(weights, 0), select_item(true)) == 42);
constexpr const int *middle = offset(weights, 1);
constexpr auto finish = middle + 4;
constexpr const char *tail = &label[2];
static_assert(*middle == 11 && finish[-3] == 24 && finish - middle == 4);
static_assert(tail[0] == 'c' && tail[-2] == 'a' && tail[1] == 0);

constexpr int search(int key) {
    constexpr int data[] = {7, 12, 23, 42};
    const int *p = offset(data, 0);
    while (p != offset(data, 4)) {
        if (*p == key) return p - data;
        p = offset(p, 1);
    }
    return -1;
}
static_assert(search(42) == 3 && search(5) == -1);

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

constexpr int cursor() {
    constexpr int data[] = {1, 2, 4, 8};
    const int *p = data;
    int value = *p++;
    value += *++p;
    value += *p--;
    value += *--p;
    for (const auto &x : data) value += x;
    return value;
}
static_assert(cursor() == 25);

constexpr int nested() {
    constexpr int outer[] = {10, 12};
    const int *p = outer;
    int total = 0;
    for (int i = 0; i < 3; ++i) {
        constexpr int inner[] = {10, 0};
        if (i == 1) continue;
        total += inner[0];
    }
    return total + *p + p[1];
}
static_assert(nested() == 42);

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
    constexpr auto local = finish - 3;
    static constexpr const int *saved = weights + 1;
    static_assert(local[0] == 24 && saved[0] == 11);
    if (local != weights + 2 || saved != middle || finish != weights + 5) return 6;
    if (tail != label + 2 || *tail != 'c' || *saved != 11) return 7;
    if (Derived::values[1] != 40 || Table<long>::name[0] != 'd' || sequence[2] != 20) return 5;
    if (search(42) != 3 || search(5) != -1 || select_item(true) != weights + 5) return 4;
    if (cursor() != 25 || nested() != 42) return 3;
    constexpr unsigned long wide[] = {4294967296UL, 3};
    static_assert(wide[0] + wide[1] == 4294967299UL);
    if (sum(weights, weights + 5) != 42 || pick(weights, 1) != 11) return 1;
    if (accumulate(12) != 42 || captured<int>() != 24 || captured<short>() != 24) return 2;
    return wide[0] != 4294967296UL || label[3] != 0;
}
