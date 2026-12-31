struct Count {
    int value;
    constexpr Count next() { ++value; return *this; }
    constexpr int add(int amount) { value += amount; return value; }
};
constexpr int increment(Count c) { return c.add(2); }
constexpr Count original{40};
static_assert(increment(original) == 42 && original.value == 40);
static_assert(Count{41}.add(1) == 42);
struct First { int guard; };
struct Pair : First, Count {};
constexpr Pair pair{{17}, {41}};
constexpr Count snapshot(Pair p) { return p.next(); }
static_assert(snapshot(pair).value == 42 && pair.value == 41);
template<class T> struct Update {
    int value;
    constexpr T &put(int n) {
        value = n;
        return static_cast<T &>(*this);
    }
};
struct Record : First, Update<Record> {
    Record() = default;
};
constexpr auto made = Record{}.put(40).put(42);
static_assert(made.guard == 0 && made.value == 42);
constexpr int local() {
    Record r{};
    r.guard = 17;
    r.put(24);
    ++r.value;
    return r.guard + r.value;
}
static_assert(local() == 42);
int main() {
    Record r{};
    r.guard = 12;
    Record &ref = r.put(30);
    return &ref != &r || ref.guard + ref.value != 42 || made.value != 42;
}
