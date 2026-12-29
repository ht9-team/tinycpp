struct View {
    int &value;
    const int &limit;
};
struct Link { int &&value; };
struct Connect {
    int &&value;
    Connect(int &n) : value(static_cast<int &&>(n)) {}
};
int order;
struct Trace {
    int n;
    Trace(int v) : n(v) {}
    Trace(const Trace &) = delete;
    ~Trace() { order = order * 10 + n; }
};
struct Pair { Trace &&first; const Trace &second; };
int trace_lifetime() {
#ifdef COPY_LIST_RESULT
    Pair p = Pair{{1}, Trace(2)};
#else
    Pair p{{1}, Trace(2)};
#endif
    if (order) return 10;
    if (p.first.n != 1 || p.second.n != 2) return 11;
    p.first.n = 3;
    return order;
}
struct Handle {
    int &data;
    Handle(int &x) : data(x) {}
    int &get() const { return data; }
};
View make_view(int &x, const int &y) { return {x, y}; }
int modify(View v) { return ++v.value; }
int local(int &target) {
    struct Item { int &x; };
    const Item item{target};
    auto [name] = item;
    ++name;
    return item.x;
}
int main() {
    int x = 37, y = 42;
    View a{x, y};
    const View copy = a;
    if (modify(copy) != 38 || &copy.value != &x || &copy.limit != &y) return 1;
    const auto &[v, cap] = copy;
    ++v;
    if (x != 39 || cap != y || &v != &x) return 2;
    decltype(copy.value) link = x;
    decltype(v) second = link;
    ++second;
    if (x != 40 || local(x) != 41) return 3;
    Handle h{x};
    h.get() += 1;
    if (a.value != 42 || &h.get() != &x) return 4;
    auto [first, last] = make_view(x, y);
    first += 2;
    if (x != 44 || last != y) return 5;
    View rows[] = {{x, y}, {y, x}};
    for (auto [item, limit] : rows) item += limit;
    if (x != 86 || y != 128) return 6;
    struct Item { long z; };
    Item other{1000};
    if (other.z != 1000) return 7;
    Link selected{static_cast<int &&>(x)};
    Link moved = static_cast<Link &&>(selected);
    auto &[alias] = moved;
    decltype(alias) a1 = 7;
    decltype(moved.value) a2 = 8;
    decltype((moved.value)) a3 = x;
    ++alias;
    if (x != 87 || &a3 != &x || &moved.value != &x || a1 + a2 != 15) return 8;
    Connect c(x);
    ++c.value;
    Link temporary{42};
    if (x != 88 || temporary.value != 42) return 9;
    int status = trace_lifetime();
    if (status) return status;
    if (order != 23) return 12;
    return 0;
}
