constexpr auto square = [](auto x) { return x * x; };
constexpr int (*callback)(int) = square;
static_assert(square(6) == 36 && callback(7) == 49);
static_assert([](int n) constexpr noexcept { return n + 2; }(40) == 42);
static_assert([](int n) { return [&n] { return ++n; }(); }(41) == 42);
auto apply = [](int (*fp)(int), auto value) { return fp(value); };
static_assert(apply(square, 5) == 25);

constexpr int compute(int n) {
    auto next = [n]() mutable constexpr { return ++n; };
    int x = next();
    int y = next();
    auto write = [&n](int add) { n += add; };
    write(3);
    return x + y + n;
}
static_assert(compute(12) == 42);
constexpr int read_copy(int n) {
    return [n] { return n + 1; }();
}
static_assert(read_copy(41) == 42);
static_assert([x = 40] () constexpr mutable { return x += 2; }() == 42);

int main() {
    constexpr auto offset = [x = 7](int y) { return x + y; };
    static_assert(offset(35) == 42);
    auto runtime = [](int n) { static int total; return total += n; };
    if (runtime(10) != 10 || runtime(32) != 42) return 1;
    if (compute(12) != 42 || read_copy(41) != 42) return 2;
    return offset(35) != 42 || apply(square, 7) != 49;
}
