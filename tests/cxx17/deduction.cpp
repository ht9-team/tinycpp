constexpr auto prefix = 1ULL << 48;
const unsigned short small = 7;
constexpr int extent = small - 4;
static_assert(prefix + 1 == 0x1'0000'0000'0001ULL);
static_assert(sizeof(sizeof(int)) == sizeof(unsigned long));
static_assert(static_cast<unsigned char>(257) == 1);
static_assert(static_cast<bool>(1ULL << 40));
struct check { int value; };
int check(int x) { return x; }
int visits;
int ignored();
struct Point { int x; };
struct Guard {
    int code;
    ~Guard() { visits += code; }
};
int dispatch(unsigned long long value) {
    switch (auto key = value; key) {
        case 1: return 1;
        case prefix + 1: return 2;
        case 0xffff'ffff'ffff'ffffULL: return 3;
        default: return 4;
    }
}
int main() {
    struct check probe = {42};
    if (check(probe.value) != 42) return 6;
    constexpr auto n = extent + 1;
    const int length{n * 2};
    static_assert(length == 8);
    int values[length] = {2, 7};
    auto &array = values;
    auto data = array;
    auto *p = data + 1;
    static_assert(sizeof(array) == 32 && sizeof(data) == 8);
    auto &alias = *p;
    ++alias;
    int &first = values[0];
    first += 2;
    const auto &view = alias;
    auto copy = view;
    ++copy;
    if (values[0] != 4 || values[1] != 8 || copy != 9) return 1;
    const int &answer = 6 * 7;
    if (answer != 42 || &view != &alias) return 2;
    Point point = {10};
    auto &ref = point;
    ref.x += 2;
    auto ready = point.x == 12;
    static_assert(sizeof(ready) == sizeof(bool));
    if (auto k = static_cast<long long>(-1); k < 0 && ready) {
        if constexpr (length == 8) ++visits;
        else return ignored();
    } else return 3;
    if (Guard guard{3}; guard.code == 3) ++visits;
    if (visits != 5) return 4;
    if (dispatch(1) != 1 || dispatch(prefix + 1) != 2 ||
        dispatch(0xffff'ffff'ffff'ffffULL) != 3 || dispatch(8) != 4) return 5;
    for (auto i = 0; i < length; ++i) ++data[i];
    return data[0] != 5 || data[1] != 9 || data[7] != 1;
}
