template <class T> T transform(T n) {
    auto add = [](auto x, auto y) {
        if constexpr (sizeof(x) == 8) return x + y + 100;
        else return x + y;
    };
    return add(n, 2);
}
int main() {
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
}
