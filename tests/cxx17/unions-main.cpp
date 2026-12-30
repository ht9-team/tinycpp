#include "unions.h"
#include <type_traits>
static_assert(std::is_union_v<const Number> && !std::is_class_v<Number>);
static_assert(!std::is_union_v<Number &> && !std::is_base_of_v<Number, Number>);
static_assert(std::is_trivial_v<Number>);
constexpr Number answer{42};
static constexpr Number fixed_number{17};
static_assert(answer.integer == 42);
constexpr Bits flags{6};
static_assert(flags.a == 6);
union Defaulted { int i; long l = 17; };
union Chosen {
    int i;
    long l;
    constexpr explicit Chosen(int n) : l(n + 1) {}
};
constexpr Chosen selected(41);
static_assert(selected.l == 42);
struct Wrapper { char tag; Number payload; };
static_assert(sizeof(Wrapper) == 16 && alignof(Wrapper) == 8);
struct Message {
    char kind;
    union { long number; unsigned code : 6; int other; };
    int tail;
    constexpr Message(int n) : kind(1), code(n), tail(5) {}
    int read() const { return code + tail; }
};
constexpr Message stored(37);
static_assert(stored.kind == 1 && stored.code == 37 && stored.tail == 5);
static_assert(sizeof(Message) == 24 && alignof(Message) == 8);
template<class T> union Storage;
static_assert(std::is_union_v<Storage<int>>);
template<class T> union Storage { T value; long fallback; };
template<class T> union Storage<T *> { T *pointer; long alternative; };
template<> union Storage<char> { int tag; char letter; };
template union Storage<long>;
struct Value {
    int a;
    int b;
    constexpr Value(int x) : a(x), b(x + 1) {}
};
union Pair {
    Value left;
    Value right;
    constexpr Pair(int x) : right(x) {}
};
struct Envelope {
    int prefix;
    union { Value item; int empty; };
    int suffix;
    constexpr Envelope(int x) : prefix(1), item(x), suffix(2) {}
};
constexpr Pair pair_value(20);
constexpr Envelope envelope(19);
static_assert(pair_value.right.a == 20 && pair_value.right.b == 21);
static_assert(envelope.item.a + envelope.item.b + envelope.prefix + envelope.suffix == 42);
constexpr Block origin{{17, 25}};
static_assert(origin.point.x + origin.point.y == 42);
struct Inspect { static constexpr const int &ref = pair_value.right.b; };
static_assert(Inspect::ref == 21);
union Source { static constexpr int value = 42; };
Coordinates coords{7, 19};
int count;
union Links {
    static constexpr const int &answer_ref = Source::value;
    static constexpr const int &number_ref = answer.integer;
    inline static long &right{coords.y};
    inline static int &calls = {count};
};
struct Alias { inline static long &again = Links::right; };
static_assert(Links::answer_ref == 42 && Links::number_ref == 42);
static_assert(std::is_same_v<decltype(Links::answer_ref), const int &>);
static_assert(std::is_same_v<decltype(Alias::again), long &>);
Links link_object;
Links &receiver() { ++count; return link_object; }
constexpr const int &constant_alias = Source::value;
constexpr auto &deduced_alias = Source::value;
static_assert(constant_alias == 42 && deduced_alias == 42);
static_assert(std::is_same_v<decltype(Shared::left), long &>);
static_assert(std::is_same_v<decltype(Shared::view), const long &>);
int main() {
    if (&Shared::left != &shared_coordinates().x || &Shared::view != &shared_coordinates().y) return 26;
    Shared::right += 15;
    if (Shared::view != 32 || sum_shared() != 42 || &shared_alias != &Shared::right) return 27;
    shared_coordinates().x = 3;
    if (Shared::left != 3 || &constant_alias != &Source::value) return 28;
    if (&Links::answer_ref != &Source::value || &Links::number_ref != &answer.integer) return 15;
    receiver().right += 23;
    if (Links::calls != 1 || coords.x != 7 || coords.y != 42) return 16;
    ++Alias::again;
    if (&Alias::again != &coords.y || coords.y != 43) return 17;
    Pair live(41);
    Pair copy = live;
    live.right.b = 5;
    if (copy.right.b != 42 || pair_value.right.b != 21) return 22;
    Envelope current(41);
    if (current.item.b != 42 || current.prefix != 1 || current.suffix != 2) return 23;
    if (envelope.item.b != 20 || &Inspect::ref != &pair_value.right.b) return 24;
    if (origin.point.y != 25 || origin.point.x != 17) return 25;
    Storage<int> cell{42};
    Storage<int *> ptr{&cell.value};
    Storage<char> flag{7};
    if (*ptr.pointer != 42 || flag.tag != 7 || sizeof(cell) != 8) return 11;
    Message m(37);
    if (m.read() != 42 || stored.code != 37) return 12;
    long Message::*member = &Message::number;
    m.number = 1024;
    if (m.*member != 1024 || m.kind != 1 || m.tail != 5) return 13;
    m.other = 42;
    if (m.other != 42) return 14;
    static constexpr Number saved{21};
    static_assert(saved.integer == 21);
    Number n{saved.integer};
    if (n.twice() != 42 || answer.integer != 42 || fixed_number.integer != 17) return 1;
    Number r = to_real(n);
    if (r.real != 21.5 || n.integer != 21) return 2;
    if (reinterpret_cast<unsigned long>(&n.integer) != reinterpret_cast<unsigned long>(&n.real)) return 3;
    n = r;
    if (n.real != 21.5) return 4;
    Real f{20.5};
    Real g = scale(f);
    if (g.d != 41.0 || f.d != 20.5) return 5;
    Block b{{17, 25}};
    Block moved = translate(b);
    if (moved.point.x != 19 || moved.point.y != 23 || b.point.x != 17) return 6;
    Bits bits{7};
    replace(bits);
    if (bits.b != -7 || flags.a != 6) return 7;
    Defaulted a{};
    Defaulted other{19};
    if (a.l != 17 || other.i != 19 || selected.l != 42) return 8;
    Wrapper w{4, {38}};
    if (w.tag + w.payload.integer != 42) return 9;
    union Local { int n; long value; };
    Local local{41};
    ++local.n;
    return local.n != 42;
}
