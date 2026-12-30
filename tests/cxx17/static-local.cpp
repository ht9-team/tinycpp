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
int main() {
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
    static double real = 20.5;
    static int *empty{};
    return real + 21.5 != 42.0 || empty != nullptr;
}
