constexpr auto square = [](auto x) { return x * x; };
constexpr int (*callback)(int) = square;
static_assert(square(6) == 36 && callback(7) == 49);
static_assert([](int n) constexpr noexcept { return n + 2; }(40) == 42);
static_assert([](int n) { return [&n] { return ++n; }(); }(41) == 42);
auto apply = [](int (*fp)(int), auto value) { return fp(value); };
static_assert(apply(square, 5) == 25);
auto plus_one = [](auto n) { return n + 1; };
auto twice = [](auto f, int n) { return f(f(n)); };
static_assert(twice(plus_one, 40) == 42);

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

constexpr auto make_identity(int &calls) {
    ++calls;
    return [](auto i) { return i; };
}
constexpr int ordered() {
    int calls = 0;
    int result = make_identity(calls)(41);
    return result + calls;
}
static_assert(ordered() == 42);
constexpr auto combine = [](int a, int b) {
    auto left = [a] { return a; };
    auto right = [b] { return b; };
    return [left, right] { return left() + right(); };
};
static_assert(combine(20, 22)() == 42);
static_assert([](int n) { return [n](int v) { return n + v; }; }(40)(2) == 42);
constexpr int copy_parameter(int n) {
    auto counter = [n]() mutable { return ++n; };
    auto advance = [](auto cb) { return cb(); };
    int copy = advance(counter);
    return copy + counter();
}
static_assert(copy_parameter(20) == 42);
struct Pair { int a, b; };
constexpr auto pair = [](int n) { return Pair{n, n + 1}; };
static_assert(pair(41).b == 42);

template<long N> struct Number { static constexpr long value = N; };
struct Index {
    int value;
    constexpr operator int() const { return value; }
};
struct Fixed {
    constexpr operator int() const { return 42; }
};
constexpr Index index_value{42};
static_assert(Number<index_value>::value == 42);
constexpr auto read_index = [](auto i) { return Number<i>::value; };
static_assert(read_index(Fixed{}) == 42);

template<class T> struct Operator {
    static constexpr auto plus_two = [](T x) { return x + 2; };
};
static_assert(Operator<int>::plus_two(40) == 42);
struct Init {
    int n;
    int original = [this] { int prior = this->n; n = 40; return prior; }();
    int answer = [=] { return n + 2; }();
};
constexpr Init first{7};
static_assert(first.n == 40 && first.original == 7 && first.answer == 42);
struct PlainInit { int n = [this] { return 42; }(); };
PlainInit make_plain() { return {}; }

constexpr auto first_or_default = [](auto... args) {
    auto first = [](auto x, auto... rest) { return x; };
    if constexpr (sizeof...(args) == 0) return 42;
    else return first(args...);
};
static_assert(first_or_default() == 42 && first_or_default(17, 21) == 17);

template<int N> struct Span {
    constexpr int size() const { return N; }
};
constexpr int use_bound() {
    constexpr auto bounds = Span<7>{};
    int measured = 0;
    [&] {
        Span<bounds.size()> local = {};
        measured = local.size();
        return local;
    }();
    return measured;
}
static_assert(use_bound() == 7);

struct Buffer { int prefix; char data[8] = ""; };
constexpr int edit_buffer(int index) {
    Buffer buffer{1};
    auto put = [&](const char *s) { *buffer.data = *s; };
    put("!");
    buffer.data[index] += 8;
    return buffer.prefix + buffer.data[0] + buffer.data[index];
}
static_assert(edit_buffer(2) == 42 && edit_buffer(7) == 42);
constexpr int fill_values(int n) {
    int rows[2][2] = {{n}, {2, 3}};
    auto inc = [&] { ++rows[0][1]; rows[1][0] += rows[0][1]; };
    inc();
    inc();
    return rows[0][0] + rows[0][1] + rows[1][0] + rows[1][1];
}
static_assert(fill_values(32) == 42 && fill_values(10) == 20);

int main() {
    if (use_bound() != 7 || edit_buffer(7) != 42 || fill_values(32) != 42) return 31;
    if (twice(plus_one, 40) != 42) return 30;
    if (first_or_default() != 42 || first_or_default(42) != 42) return 8;
    (void)Operator<int>::plus_two;
    Init a{8};
    Init b{9};
    if (a.n != 40 || b.n != 40 || a.original != 8 || b.original != 9) return 5;
    if (a.answer != 42 || b.answer != 42 || make_plain().n != 42) return 6;
    if (Operator<int>::plus_two(40) != 42 || Operator<long>::plus_two(40L) != 42) return 7;
    constexpr auto base = [](auto self, int n) -> int {
        if (n == 0) return 0;
        return n + self(self, n - 1);
    };
    constexpr auto twice = [base](int n) { return 2 * base(base, n); };
    static_assert(twice(6) == 42);
    if (ordered() != 42 || twice(6) != 42 || combine(20, 22)() != 42 || copy_parameter(20) != 42) return 3;
    if (pair(41).b != 42 || [](int n){ return [n]{return n;}; }(42)() != 42) return 4;
    constexpr auto offset = [x = 7](int y) { return x + y; };
    static_assert(offset(35) == 42);
    auto runtime = [](int n) { static int total; return total += n; };
    if (runtime(10) != 10 || runtime(32) != 42) return 1;
    if (compute(12) != 42 || read_copy(41) != 42) return 2;
    return offset(35) != 42 || apply(square, 7) != 49;
}
