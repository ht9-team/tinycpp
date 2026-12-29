struct Scale {
    int left;
    long right;
    int step = 2;
    constexpr explicit Scale(int n) : right(left + 1), left(n) {
        if (left > 0) right += step;
    }
    constexpr long sum() const { return left + right + step; }
};
constexpr Scale global(19);
constexpr Scale second{20};
constexpr Scale third = Scale(21);
static_assert(global.left == 19 && global.right == 22 && global.step == 2);
static_assert(global.sum() == 43 && second.sum() == 45 && third.sum() == 47);
static_assert(Scale{-2}.sum() == -1 && Scale(5).right == 8);
constexpr long compute(int n) { return Scale(n).sum(); }
static_assert(compute(19) == 43);

struct Counter {
    int count;
    constexpr Counter() : count(0) {
        for (int i = 0; i < 6; ++i) count += 7;
    }
};
constexpr Counter answer{};
static_assert(answer.count == 42);

struct External {
    int n;
    constexpr External(int);
};
constexpr External::External(int value) : n(value) {}
static_assert(External{42}.n == 42);

long read_scale(const Scale &s) { return s.left + s.right + s.step; }
int main(int argc, char **argv) {
    constexpr Scale local{20};
    static_assert(local.right == 23 && local.sum() == 45);
    if (read_scale(global) != 43 || read_scale(second) != 45 || read_scale(third) != 47) return 1;
    Scale runtime(argc + 18);
    if (read_scale(runtime) != 43 || runtime.sum() != global.sum()) return 2;
    if (local.sum() != 45 || answer.count != 42) return 3;
    runtime = Scale(20);
    if (read_scale(runtime) != 45) return 4;
    return compute(argc + 18) != 43;
}
