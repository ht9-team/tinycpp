constexpr int first_argument(int n, ...) { return n; }
constexpr int ignore_all(...) { return 40; }
constexpr int count_effects() {
    int calls = 0;
    int n = first_argument(40, ++calls, 1.5f, "tail");
    ignore_all(++calls);
    return n + calls;
}
static_assert(first_argument(42) == 42 && count_effects() == 42);
static_assert(ignore_all(1, 2, 3, 4, 5, 6, 7, 8) == 40);
struct Extra {
    int n;
    constexpr Extra(int initial, ...) : n(initial) {}
};
static_assert(Extra(42, 3, 4.0).n == 42);
struct Snapshot {
    int left, right;
    constexpr Snapshot(int n) : left(n), right(2) {
        auto old = [*this] { return left + right; };
        left = 0;
        right = old();
    }
};
static_assert(Snapshot(40).right == 42);

struct Delegated {
    int value;
    int step = 2;
    constexpr explicit Delegated(int start) : value(start) {}
    constexpr Delegated(int start, int extra) : Delegated{start} { value += extra; }
    constexpr Delegated() : Delegated(19, 21) { value += step; }
};
constexpr Delegated delegated{};
static_assert(delegated.value == 42 && delegated.step == 2);
struct DefaultTarget {
    int value = 0;
    int extra = 2;
    DefaultTarget() = default;
    constexpr explicit DefaultTarget(int n) : DefaultTarget() { value += n + extra; }
};
constexpr DefaultTarget zero_then_add(40);
static_assert(zero_then_add.value == 42 && zero_then_add.extra == 2);
struct Element {
    int n;
    constexpr Element(int start) : n(start) {}
    constexpr Element() : Element(11) {}
};
struct Elements {
    Element items[3];
    constexpr Elements(int first) : items{{first}} {}
};
constexpr Elements populated(20);
static_assert(populated.items[0].n + populated.items[1].n + populated.items[2].n == 42);
int order;
int record_step(int digit) { order = 10 * order + digit; return digit; }
struct Chain {
    int marker = record_step(1);
    int value;
    Chain(int v) : value(v) { record_step(2); }
    Chain();
    ~Chain() { record_step(4); }
};
Chain::Chain() : Chain{40} { value += 2; record_step(3); }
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

constexpr int cells[][2] = {{5, 7}, {19, 23}};
struct View {
    const int *data;
    const char *name = "tiny";
    constexpr View(const int *start) : data(start) {}
    constexpr View() : View(cells[0]) { data = cells[1] + 1; }
};
constexpr View last_cell{};
constexpr View row_start(cells[1]);
static_assert(*last_cell.data + *row_start.data == 42 && last_cell.name[3] == 'y');
static_assert(last_cell.data - row_start.data == 1);
struct Text { const char *message = "ok"; };
struct NestedText { Text texts[2]; };
constexpr NestedText rows[3] = {NestedText{}};
static_assert(rows[0].texts[1].message[0] == 'o' && rows[2].texts[0].message[1] == 'k');
struct Anchor { const int *at; };
constexpr Anchor blank{nullptr};
static_assert(blank.at == nullptr);
constexpr Anchor anchor{cells[1] + 1};
constexpr Anchor copied = anchor;
static_assert(copied.at[-1] == 19);

template<int... Values> struct Series {
    static constexpr int data[sizeof...(Values)] = {Values...};
};
template<int... Entries> constexpr int Series<Entries...>::data[];
struct SeriesView {
    const int *const values;
    template<unsigned Count> constexpr SeriesView(const int (&values)[Count]) : values(values) {}
    template<int... Entries> constexpr SeriesView(Series<Entries...>) : SeriesView(Series<Entries...>::data) {}
};
constexpr SeriesView from_array = Series<7, 19, 23>::data;
constexpr SeriesView from_series = Series<7, 19, 23>();
constexpr SeriesView shorter = Series<42>();
static_assert(from_series.values == from_array.values);
static_assert(from_series.values[1] + from_array.values[2] == shorter.values[0]);

long read_scale(const Scale &s) { return s.left + s.right + s.step; }
int main(int argc, char **argv) {
    if (count_effects() != 42 || Extra(argc + 41, 3.0).n != 42) return 17;
    if (Snapshot(argc + 39).right != 42 || ignore_all(argc, argv) != 40) return 18;
    if (from_series.values[argc] != 19 || from_array.values != from_series.values ||
        shorter.values[argc - 1] != 42) return 16;
    if (last_cell.data != &cells[1][1] || last_cell.name[1] != 'i' || *copied.at != 23) return 14;
    if (rows[argc].texts[1].message[0] != 'o' || blank.at != nullptr) return 15;
    DefaultTarget runtime_zero(argc + 39);
    if (runtime_zero.value != 42 || runtime_zero.extra != 2) return 13;
    Delegated direct;
    Delegated other(argc + 18, 23);
    if (direct.value != 42 || other.value != 42 || delegated.value != 42) return 9;
    Elements items(argc + 19);
    if (items.items[0].n + items.items[1].n + items.items[2].n != 42) return 10;
    { Chain once; if (order != 123 || once.value != 42 || once.marker != 1) return 11; }
    if (order != 1234) return 12;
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
