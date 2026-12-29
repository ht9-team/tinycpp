template <class T> T transform(T n) {
    auto add = [](auto x, auto y) {
        if constexpr (sizeof(x) == 8) return x + y + 100;
        else return x + y;
    };
    return add(n, 2);
}
struct Constant { static constexpr int value = 42; };
int visits;
Constant object;
Constant &visit() { ++visits; return object; }

template<class... T> auto cast_sum(int i) {
    return (0 + ... + [i] { return T(i); }());
}
template<int... V> auto constant_sum() {
    return (0 + ... + [](auto add) { return V + add; }(1));
}
template<class... T> int captured_sum(T... xs) {
    return (0 + ... + [xs] { return xs; }());
}
struct Coordinates { int x, y; };
template<class... T> int one(T... values) {
    return [only(values...)] { return only; }();
}
int main() {
    int original = 40;
    auto increment = [original = original + 1, &alias = original]() mutable {
        alias += 2;
        return ++original;
    };
    if (original != 40 || increment() != 42 || original != 42) return 18;
    auto independent = increment;
    if (increment() != 43 || independent() != 43 || original != 46) return 19;
    int made = 0;
    auto once = [value = ++made](auto n) { return value + n; };
    if (made != 1 || once(41) != 42 || once(41L) != 42 || made != 1) return 20;
    Coordinates pair{20, 22};
    auto project = [&, &left = pair.x, right = pair.y] { left += right; };
    project();
    if (pair.x != 42 || pair.y != 22) return 21;
    auto nested = [call = [base = 40](int i) { return base + i; }] { return call(2); };
    if (nested() != 42 || [a(20), b{22}] { return a + b; }() != 42) return 22;
    if ([=, original = 42] { return original; }() != 42 || one(42) != 42) return 23;
    const int fixed = 42;
    auto inspect = [x = fixed, &r = fixed]() mutable {
        using Value = int;
        using Value = decltype(x);
        using Ref = const int &;
        using Ref = decltype(r);
        return ++x == 43 && r == 42;
    };
    if (!inspect() || fixed != 42) return 24;
    auto ignore = [](int, long, const int &, auto, int n) { return n; };
    if (ignore(1, 2, 3, true, 42) != 42) return 12;
    if ([](void) { return 42; }() != 42) return 13;
    auto any = [](auto...) { return 42; };
    if (any() != 42 || any(1, 2L, 3.0) != 42) return 14;
    if (cast_sum<int, double>(21) != 42 || cast_sum<>(42) != 0) return 15;
    if (constant_sum<19, 21>() != 42 || constant_sum<>() != 0) return 16;
    if (captured_sum(10, 14L, 18) != 42) return 17;
    int a = 1, b = 4;
    auto by_value = [a, b](int n) { return a + b + n; };
    auto both = [=, &b](int n) -> int { b += n; return a + b; };
    ++a;
    if (by_value(3) != 8 || both(5) != 10 || b != 9) return 1;
    auto bump = [a]() mutable { return ++a; };
    auto other = bump;
    if (bump() != 3 || bump() != 4 || other() != 3 || a != 2) return 2;
    auto update = [&](int n) { a += n; b -= n; };
    update(1);
    if (a != 3 || b != 8) return 3;
    auto twice = [](auto x) { return x * 2; };
    if (twice(5) != 10 || twice(3000000000LL) != 6000000000LL) return 4;
    if (twice(7) != 14 || transform(1) != 3 || transform(1LL) != 103) return 5;
    if (int &alias = a; [=]{return alias;}() != 3) return 6;
    auto inc = [](auto &x) { ++x; };
    inc(a);
    if (a != 4 || [](int x){return x + 1;}(a) != 5) return 7;
    int arr[2] = {6, 7};
    auto sum = [&arr]{ return arr[0] + arr[1]; };
    if (sum() != 13) __builtin_abort();
    int count = 0;
    auto outer = [&](auto first) {
        [&](auto second) {
            if constexpr (first.value == 42 && second.value == 42)
                [&] { count += 42; }();
        }(Constant{});
    };
    outer(Constant{});
    if (count != 42) return 8;
    auto own = [count]() mutable {
        [&count] { ++count; }();
        return count;
    };
    if (own() != 43 || own() != 44 || count != 42) return 9;
    auto copy = [&count] {
        return [count]() mutable { return ++count; }();
    };
    if (copy() != 43 || count != 42) return 10;
    if (visit().value != 42 || visits != 1) return 11;
}
