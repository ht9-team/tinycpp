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

struct Point { int x, y; };
constexpr Point point(int n) { return {n, n + 2}; }
constexpr int point_sum(Point p) { return p.x + p.y; }
constexpr Point origin = point(20);
static_assert(point_sum(origin) == 42 && point(12).y == 14);

constexpr Scale scale(int n) { return Scale(n); }
struct Frame {
    int tag;
    Scale left;
    Point center;
    Scale right;
    long end;
    constexpr Frame(int n) : tag(7), left(scale(n)), center(point(n + 1)),
                             right(n + 2), end(left.sum() + right.sum()) {}
    constexpr Scale next(int n) const { return Scale(right.left + n); }
};
constexpr Frame make_frame(int n) { return Frame(n); }
constexpr Frame relay(int k, int n) {
    if (k) return relay(k - 1, n + 1);
    return make_frame(n);
}
constexpr long inspect(const Frame &v) { return v.tag + v.center.y + v.end; }
constexpr auto nested = relay(2, 17);
static_assert(nested.tag == 7 && nested.left.right == 22 && nested.center.x == 20);
static_assert(nested.right.left == 21 && nested.end == 90);
static_assert(inspect(nested) == 119 && inspect(make_frame(19)) == 119);
static_assert(nested.next(1).sum() == 49);
constexpr long local_result(int n) {
    Frame inner(n);
    return inner.left.sum() + inner.right.sum();
}
static_assert(local_result(19) == 90);
struct Row { int prefix; Scale part; int suffix; };
constexpr Row row{7, Scale{19}, 11};
static_assert(row.prefix == 7 && row.part.sum() == 43 && row.suffix == 11);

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
    if (compute(argc + 18) != 43) return 5;
    constexpr auto saved = relay(1, 18);
    static_assert(saved.end == 90 && saved.center.y == 22);
    Frame actual = relay(argc, 18);
    if (inspect(actual) != 119 || inspect(saved) != 119 || inspect(nested) != 119) return 6;
    if (actual.next(1).sum() != 49 || local_result(argc + 18) != 90) return 7;
    if (read_scale(row.part) != 43 || row.suffix != 11 || point_sum(origin) != 42) return 8;
    return 0;
}
