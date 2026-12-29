struct Point {
    int x;
    long y;
    constexpr auto sum() const noexcept { return x + y; }
    constexpr int scale(int n) const { return x * n; }
    constexpr long offset(int n) const { return scale(n) + y; }
    constexpr bool fixed() { return true; }
};
constexpr Point global{20, 22};
static_assert(global.x == 20 && global.y == 22);
static_assert(global.sum() == 42 && global.offset(2) == 62);
static_assert(Point{21}.scale(2) == 42);
static_assert(Point{42}.y == 0 && Point().sum() == 0);
static_assert(sizeof(Point{1,2}.sum()) == 8);
static_assert(noexcept(global.sum()));
constexpr long weighted(int n) { return Point{n, 2}.offset(2); }
static_assert(weighted(20) == 42);
template<class T> int known(T p) {
    if constexpr (p.fixed()) return 42;
    return 0;
}
int main(int argc, char **argv) {
    constexpr Point local = {21, 21};
    static_assert(local.sum() == 42 && local.x == 21);
    Point runtime{argc + 19, 22};
    if (runtime.sum() != 42 || runtime.offset(2) != 62) return 1;
    if (global.sum() != local.sum() || weighted(argc + 19) != 42) return 2;
    return known(runtime) != 42;
}
