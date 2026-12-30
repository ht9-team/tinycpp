struct Reading {
    int n;
    constexpr int plus(int x) const { return n + x; }
    constexpr int minus(int x) const { return n - x; }
    int runtime(int x) const { return x; }
};
using Reader = int (Reading::*)(int) const;
constexpr Reader choose(bool add) { return add ? &Reading::plus : &Reading::minus; }
constexpr Reader forward_reader(Reader p) { return p; }
constexpr Reader add = forward_reader(choose(true));
constexpr Reading data{40};
constexpr int apply(const Reading &r, Reader fn) { return (r.*fn)(2); }
constexpr int read_pointer(const Reading *r, Reader fn) { return (r->*fn)(2); }
constexpr int local(Reader fn) {
    Reader other = fn;
    if (other == nullptr) other = &Reading::plus;
    return (data.*other)(2);
}
static_assert(add == &Reading::plus && choose(false) != add);
static_assert(apply(data, add) == 42);
static_assert(read_pointer(&data, choose(false)) == 38);
static_assert(local(nullptr) == 42 && local(choose(false)) == 38);
static_assert((Reading{44}.*choose(false))(2) == 42);
struct Prefix { long prefix; };
struct Combined : Prefix, Reading {};
using CombinedReader = int (Combined::*)(int) const;
constexpr CombinedReader shifted = choose(true);
static_assert(shifted == &Reading::plus);
struct Action {
    const char *name;
    Reader fn;
};
struct Catalog {
    static constexpr Action primary = {"add", &Reading::plus};
    static constexpr Action rows[] = {"plus", &Reading::plus, "minus", &Reading::minus, "none", nullptr};
    static constexpr Reader direct = &Reading::plus;
};
constexpr Action Catalog::rows[];
constexpr Action Catalog::primary;
constexpr Reader Catalog::direct;
static_assert(sizeof(Catalog::rows) == 3 * sizeof(Action));
static_assert(Catalog::rows[1].name[0] == 'm');
static_assert(Catalog::primary.fn == Catalog::direct);
static_assert(Catalog::rows[2].fn == nullptr);
static_assert((data.*Catalog::rows[1].fn)(2) == 38);
constexpr Action copy_action(Action a) { return a; }
constexpr Action duplicate = copy_action(Catalog::primary);
static_assert(duplicate.fn == add && (data.*duplicate.fn)(2) == 42);
struct Selected {
    Reader fn;
    constexpr Selected(Reader p) : fn(&Reading::minus) { fn = p; }
};
struct WithDefault {
    Reader fn = &Reading::plus;
    constexpr WithDefault() {}
    constexpr WithDefault(int) : fn() {}
};
constexpr WithDefault preset{};
constexpr WithDefault cleared{1};
static_assert(preset.fn == add && cleared.fn == nullptr);
constexpr Action omitted{"empty"};
static_assert(omitted.fn == nullptr);
struct Selection {
    static constexpr Selected plus{&Reading::plus};
    static constexpr Selected none{nullptr};
};
constexpr Selected Selection::plus;
static_assert(Selection::none.fn == nullptr && Selection::plus.fn == add);
class Closed {
    struct PrivateRow { Reader fn; };
    static constexpr PrivateRow row{&Reading::minus};
public:
    static Reader get() { return row.fn; }
};
constexpr Closed::PrivateRow Closed::row;
int main() {
    Combined c;
    c.prefix = 1;
    c.n = 40;
    if ((c.*shifted)(2) != 42 || c.prefix != 1) return 1;
    if (apply(data, choose(true)) != 42 || read_pointer(&data, add) != 42) return 2;
    if (Catalog::rows[0].name[0] != 'p' || (data.*Catalog::rows[1].fn)(2) != 38) return 3;
    if (Catalog::rows[2].fn || (data.*duplicate.fn)(2) != 42) return 4;
    if (Selection::none.fn || (data.*Selection::plus.fn)(2) != 42) return 5;
    if ((data.*Closed::get())(2) != 38) return 6;
    if ((data.*preset.fn)(2) != 42 || cleared.fn || omitted.fn) return 7;
    return local(nullptr) != 42;
}
