// Deduced, partially written and fully written arguments identify the same
// function. A specialization has its own constexpr and inline specifiers.
template<class T> T adjust(T n) { return n + 1; }
template<> constexpr int adjust(int n) { return n + 2; }
template<> long adjust<>(long n) { return n + 3; }
static_assert(adjust(40) == 42 && adjust<int>(40) == 42);

template<class T, class U> int pair_value(T, U) { return -1; }
template<> int pair_value<int>(int a, long b) { return a + b; }

template<class T> int score(T) { return 1; }
template<class T> int score(T *) { return 2; }
template<> int score(int *p) { return *p + 1; }

template<class T> int read_value(T const &n) { return n; }
template<> int read_value(int const &n) { return n + 2; }

template<class T> int transform(T) noexcept;
template<> int transform(int n) noexcept;
int before_definition() { return transform(9); }
template<class T> int transform(T n) noexcept { return n; }
template<> int transform<int>(int n) noexcept { return n + 33; }

int main() {
    int x = 41;
    long y = 39;
    auto a = &adjust<long>;
    if (a(y) != 42 || adjust(y) != 42 || adjust(41u) != 42) return 1;
    if (pair_value(10, 32L) != 42 || pair_value(1, 2) != -1) return 2;
    if (score(&x) != 42 || score(&y) != 2 || score(x) != 1) return 3;
    if (score<int *>(&x) != 1 || score<int>(&x) != 42) return 4;
    if (read_value(40) != 42 || read_value(41L) != 41) return 5;
    return before_definition() != 42 || transform(y) != 39;
}
