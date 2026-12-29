// C++17 special members and closure storage. Check observable side effects
// instead of relying on a compiler's choice of closure field layout.
int copies, moves, assignments, drops, reads;
struct Item {
    int value = 7;
    Item() = default;
    Item(const Item &other) : value(other.value + 1) { ++copies; }
    Item(Item &&other) : value(other.value) { other.value = 0; ++moves; }
    Item &operator=(const Item &other) {
        value = other.value;
        ++assignments;
        return *this;
    }
    ~Item() { ++drops; }
};
struct Pair {
    Item items[2];
    int marker = 42;
    Pair() = default;
    Pair(const Pair &) = default;
    Pair(Pair &&) = default;
    Pair &operator=(const Pair &) = default;
    Pair &operator=(Pair &&) = default;
    ~Pair() = default;
};
struct Plain {
    int value;
    Plain() = default;
    Plain(const Plain &) = default;
    ~Plain() = default;
};
static_assert(__is_trivial(Plain));
static_assert(!__is_trivial(Pair));
struct Late {
    int value = 12;
    Late();
    ~Late();
};
Late::Late() = default;
Late::~Late() = default;
int pick(int) = delete;
int pick(long n) { return n + 1; }
void unavailable() = delete;
struct Locked {
    Locked() = default;
    Locked(const Locked &) = delete;
    int n = 4;
};
struct Outer { Item member; int other; };
Outer &observe(Outer &x) { ++reads; return x; }
int main() {
    Late late;
    if (late.value != 12 || pick(41L) != 42) return 1;
    Locked lock;
    auto ref = [&lock] { return ++lock.n; };
    if (ref() != 5) return 2;
    {
        Pair a;
        a.marker = 17;
        a.items[0].value = 13;
        Pair b(a);
        if (copies != 2 || b.items[0].value != 14 || b.items[1].value != 8 || b.marker != 17) return 3;
        Pair c(static_cast<Pair &&>(b));
        if (moves != 2 || b.items[0].value != 0 || c.items[0].value != 14) return 4;
        if (&(b = a) != &b || assignments != 2 || b.items[0].value != 13) return 5;
        c = static_cast<Pair &&>(b);
        if (assignments != 4 || c.items[0].value != 13) return 6;
    }
    if (drops != 6) return 7;
    copies = drops = 0;
    {
        Item x;
        auto f = [x] { return x.value; };
        auto g = f;
        if (f() != 8 || g() != 9 || copies != 2 || drops) return 8;
        int n = [y = x] { return y.value; }();
        if (n != 8 || copies != 3 || drops != 1) return 9;
        const auto &saved = [x] { return x.value; };
        if (saved() != 8 || copies != 4 || drops != 1) return 10;
    }
    if (drops != 5) return 11;
    {
        Outer obj;
        obj.other = 23;
        auto read = [s = observe(obj)] { return s.member.value + s.other; };
        if (reads != 1 || read() != 31 || copies != 5) return 12;
    }
    return drops != 7;
}
