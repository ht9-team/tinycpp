int count;
int safe(int x) noexcept {
    ++count;
    return x + 1;
}
int other() noexcept(false) { return 7; }
int plain() { return 8; }
int guarded(int) noexcept(true);
int guarded(int x) noexcept { return safe(x); }
template<class T> int check(T x) noexcept(sizeof(T) == 4) { return x; }
struct Box {
    int get() const noexcept { return 42; }
    int run() { return 8; }
};
static_assert(noexcept(guarded(3)));
static_assert(!noexcept(safe(other())));
static_assert(!noexcept(false && plain()));
static_assert(noexcept(noexcept(plain())));
static_assert(noexcept(check(1)));
static_assert(!noexcept(check(1LL)));
int main() {
    Box box = {};
    static_assert(noexcept(box.get()));
    static_assert(!noexcept(box.run()));
    int a = 1;
    static_assert(noexcept(++a));
    static_assert(noexcept(safe(a++)));
    static_assert(!noexcept(a ? safe(1) : plain()));
    if (a != 1 || count) return 1;
    auto add = [](int x) noexcept -> int { return x + 1; };
    static_assert(noexcept(add(41)));
    typedef int (*Safe)(int) noexcept;
    typedef int (*Maybe)(int);
    Safe f = safe;
    Maybe g = f;
    static_assert(noexcept(f(2)));
    static_assert(!noexcept(g(2)));
    if (add(41) != 42 || f(41) != 42 || g(41) != 42) return 2;
    return count != 2;
}
