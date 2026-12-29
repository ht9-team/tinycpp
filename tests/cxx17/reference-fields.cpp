struct View {
    int &value;
    const int &limit;
};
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
    return other.z != 1000;
}
