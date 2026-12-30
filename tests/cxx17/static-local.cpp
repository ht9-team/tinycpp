int calls;
int prepare(int n) { ++calls; return n; }
int *counter(int n) {
    static int value = prepare(n);
    return &value;
}
int next() {
    static int number;
    return [] { return ++number; }();
}
auto reader(int n) {
    static auto value = n;
    return [](auto offset) { return value + offset; };
}
int shadow(bool left) {
    if (left) { static int x{10}; return ++x; }
    static int x(20);
    return ++x;
}
template<class T> int per_type(T n) {
    static int first = n;
    return ++first;
}
struct Padding { unsigned char : 4; };
struct Header : Padding {
    int code : 6;
    unsigned enabled : 1;
    constexpr Header(int value) : code(value), enabled(1) {}
};
struct Packet : Header {
    unsigned char : 5;
    constexpr Packet() : Header(-17) {}
};
struct Dimensions { int x, y; };
const Packet *packet() {
    static constexpr Packet data;
    const auto &[code, enabled] = data;
    static_assert(code == -17 && enabled == 1);
    return code == -17 && enabled ? &data : nullptr;
}
struct Tracker {
    int first;
    int last;
    Tracker *self;
    Tracker(int n) : first(prepare(n)), last(n + 1), self(this) {}
};
Tracker &once(int n) {
    static Tracker value(n);
    return value;
}
Dimensions &shape(int n) {
    static Dimensions result{prepare(n), n + 1};
    return result;
}
struct Base {
    virtual int read() { return 0; }
};
struct Derived : Base {
    int n = 42;
    int read() override { return n; }
};
Base &instance() {
    static Derived object;
    return object;
}
int *static_array() {
    alignas(128) static int values[] = {19, 23};
    return values;
}

int main() {
    static constexpr int grid[][2] = {{1,2},{19,23}};
    static constexpr const int *last = grid[1] + 1;
    static_assert(last[-1] + *last == 42);
    static constexpr char text[] = "test";
    static_assert(text[3] == 't' && text[4] == 0);
    static int untouched[2];
    if (untouched[0] || untouched[1] || *last != 23 || text[0] != 't') return 14;
    int *values = static_array();
    if (reinterpret_cast<unsigned long>(values) % 128 || values[0] + values[1] != 42) return 15;
    ++values[0];
    if (static_array() != values || static_array()[0] != 20) return 16;
    static constexpr Dimensions size{6, 7};
    const auto &[width, height] = size;
    static_assert(width * height == 42);
    const Packet *p1 = packet();
    if (!p1 || p1 != packet() || p1->code != -17 || !p1->enabled) return 8;
    if (width != 6 || height != 7 || &width != &size.x) return 9;
    static constexpr int answer = 6 * 7;
    static_assert(answer == 42);
    if (calls || next() != 1 || next() != 2) return 1;
    int *a = counter(40);
    if (calls != 1 || *a != 40) return 2;
    *a += 2;
    if (a != counter(10) || *counter(0) != 42 || calls != 1) return 3;
    if (shadow(true) != 11 || shadow(false) != 21 || shadow(true) != 12) return 4;
    auto add = reader(40);
    if (add(2) != 42 || reader(0)(1) != 41) return 5;
    static auto *p = a;
    if ([&] { return *p; }() != 42 || [p = 5] { return p; }() != 5) return 6;
    if (per_type(10) != 11 || per_type(20L) != 21 || per_type(3) != 12) return 7;
    Tracker &t = once(20);
    if (calls != 2 || t.self != &t || t.first != 20 || t.last != 21) return 10;
    ++t.last;
    if (&once(5) != &t || once(0).last != 22 || calls != 2) return 11;
    if (shape(6).x != 6 || shape(1).y != 7 || calls != 3) return 12;
    if (&instance() != &instance() || instance().read() != 42) return 13;
    static double real = 20.5;
    static int *empty{};
    return real + 21.5 != 42.0 || empty != nullptr;
}
