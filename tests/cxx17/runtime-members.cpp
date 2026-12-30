int serial;
int next_number() { return ++serial; }
struct Row {
    int first = next_number();
    int twice = first * 2;
    int *address = &first;
};
Row global;

struct Reading {
    virtual int read() const { return 11; }
    int base = read();
    virtual void consume() = 0;
};
struct Meter : Reading {
    int read() const override { return 22; }
    void consume() override {}
    int derived = this->read();
    int selected = next_number();
    Meter() : Reading(), selected(42) {}
    Meter(int n) : Reading{}, derived(n) {}
};
int choose() { return -1; }
struct Deferred {
    int n = 20;
    int a = choose(), b{this->choose()};
    int low = n < 42, high = n > 42;
    int &alias = last;
    int *address = &last;
    int size = sizeof(Deferred);
    int last = 42;
    int choose() { return n++; }
};
Deferred later;
template<class A, class B> struct PairSize {
    static constexpr int bytes = sizeof(A) + sizeof(B);
};
struct Commas {
    int pair = PairSize<int, int>::bytes, next = pair + 1;
    int combined = add(next, pair);
    static int add(int a, int b) { return a + b; }
};
int active, order;
struct Item {
    int id;
    explicit Item(int n) : id(n) { ++active; }
    ~Item() { --active; order = order * 10 + id; }
};
struct Inner {
    int n;
    int *p = &n;
};
struct Bundle {
    int base = 40;
    int data[3] = {base, 2};
    int grid[2][2]{{1}, {2, 3}};
    char label[4] = "ok";
    Inner link{base + data[1]};
    Item first{1};
    Item second{2};
    Bundle() {}
    Bundle(int n) : data{n}, link{n}, second{3} {}
};
struct Value {
    int n;
    constexpr Value(int v) : n(v) {}
};
struct Three {
    Value a = 11;
    Value b{14};
    Value c = {17};
};
constexpr Three three;
static_assert(three.a.n + three.b.n + three.c.n == 42);
struct Packet { int data[3]{20, 22}; Inner link{data[0] + data[1]}; };
Packet packet;
int bindings;
struct RefBase { int n = 20; };
struct Aliases : RefBase {
    int slots[2]{11, 22};
    int &base = n;
    int &alias = base;
    int &entry{slots[1]};
    int &selected = select();
    int &external = shared;
    static int shared;
    int &select() { ++bindings; return slots[0]; }
};
int Aliases::shared = 1;
struct Enclosing {
    struct Nested { int const n = 42; };
    int read(Nested const &v = Nested{21}) { return v.n; }
};
int read_const(int const *p) { return *p; }
struct Plain { int n; };
template<class T> struct Dependent {
    T item = T(42);
    Dependent() {}
    Dependent(T other) : item(other) {}
};
struct Point { int x, y; };
int main() {
    if (serial != 1 || global.first != 1 || global.twice != 2 || global.address != &global.first) return 1;
    Row rows[2];
    if (serial != 3 || rows[0].twice != 4 || rows[1].twice != 6 || rows[1].address != &rows[1].first) return 2;
    Row explicit_value{42};
    if (serial != 3 || explicit_value.twice != 84 || explicit_value.address != &explicit_value.first) return 3;
    Row copy = rows[1];
    if (serial != 3 || copy.address != &rows[1].first) return 4;
    Meter first;
    if (first.base != 11 || first.derived != 22 || first.selected != 42 || serial != 3) return 5;
    Meter second(21);
    if (second.base != 11 || second.derived != 21 || second.selected != 4 || serial != 4) return 6;
    Row *dynamic = new Row[2];
    if (serial != 6 || dynamic[1].twice != 12 || dynamic[1].address != &dynamic[1].first) return 7;
    delete[] dynamic;
    if (later.a != 20 || later.b != 21 || later.n != 22 || later.size != sizeof(Deferred)) return 8;
    if (later.low != 1 || later.high || &later.alias != &later.last || later.address != &later.last) return 9;
    Deferred local{};
    local.alias = 7;
    if (local.last != 7 || *local.address != 7 || later.last != 42) return 10;
    Commas values;
    if (values.pair != 8 || values.next != 9 || values.combined != 17) return 11;
    if (packet.data[2] || packet.link.n != 42 || packet.link.p != &packet.link.n) return 12;
    {
        Bundle b;
        if (b.data[0] != 40 || b.data[1] != 2 || b.data[2] || b.grid[0][1] || b.grid[1][1] != 3) return 13;
        if (b.label[1] != 'k' || b.label[2] || b.label[3]) return 14;
        if (active != 2 || b.link.p != &b.link.n || *b.link.p != 42) return 15;
        Bundle other(7);
        if (active != 4 || other.data[0] != 7 || other.data[1] || *other.link.p != 7) return 16;
    }
    if (active || order != 3121) return 17;
    Packet *many = new Packet[2];
    if (many[1].link.p != &many[1].link.n || *many[1].link.p != 42) return 18;
    delete[] many;
    order = 0;
    Bundle *group = new Bundle[2];
    if (active != 4 || group[1].link.p != &group[1].link.n) return 19;
    group[1].first.id = 3;
    group[1].second.id = 4;
    delete[] group;
    if (active || order != 4321) return 20;
    Aliases a;
    Aliases b;
    a.base += a.entry;
    ++a.selected;
    b.external = 7;
    if (bindings != 2 || a.alias != 42 || b.alias != 20 || a.slots[0] != 12 || a.external != 7) return 21;
    Aliases copied_aliases = a;
    if (bindings != 2 || &copied_aliases.selected != &a.slots[0] || &copied_aliases.base != &a.n) return 22;
    Enclosing outer;
    Enclosing::Nested const nested{};
    if (outer.read() != 21 || read_const(&nested.n) != 42) return 23;
    Dependent<Plain> passed{Plain{21}};
    Dependent<Value> defaulted;
    Dependent<Value> repeated;
    if (passed.item.n != 21 || defaulted.item.n != 42 || repeated.item.n != 42) return 24;
    Point local_point({20, 22});
    Point *heap_point = new Point({19, 23});
    int sum = heap_point->x + heap_point->y;
    delete heap_point;
    if (sum != 42 || local_point.y != 22 || Point({17, 25}).x != 17) return 25;
    return 0;
}
