struct Number {
    int value;
    constexpr operator int() const noexcept { return value; }
};
struct Flag {
    bool enabled;
    explicit constexpr operator bool() const { return enabled; }
};
struct Always {
    constexpr operator bool() { return true; }
};
struct Trace {
    int *visits;
    operator bool() { ++*visits; return true; }
};
static_assert(Number{21} * 2 == 42);
static_assert(Flag{true});
static_assert(!Flag{false});
static_assert(static_cast<int>(Number{42}) == 42);
constexpr Number answer{42};
constexpr int converted = answer;
static_assert(converted == 42);
int read(Number n) { return n; }
int twice(int n) { return n * 2; }
template<class T> int classify(T value) {
    if constexpr (value) return 42;
    return 0;
}
int main() {
    Number n{21};
    int x = n;
    x = Number{42};
    if (x != 42 || twice(n) != 42 || read(answer) != 42) return 1;
    Flag yes{true}, no{false};
    if (!yes || no || !static_cast<bool>(yes) || bool(no)) return 2;
    bool test(yes);
    if (!test || (no ? 1 : 42) != 42) return 3;
    int visits = 0;
    Trace trace{&visits};
    if (no && trace) return 4;
    if (visits || !(trace && yes) || visits != 1) return 5;
    auto get = [](auto item) { return item + 1; };
    if (get(Number{41}) != 42 || classify(Always{}) != 42) return 6;
    switch (n) {
        case 21: return 0;
        default: return 7;
    }
}
