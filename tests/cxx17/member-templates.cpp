template<class T> struct Box {
    T value;
    template<class U> T add(U x) const { return value + x; }
    template<class U = T> U cast() const { return static_cast<U>(value); }
    template<int N> void bump() { value += N; }
    template<class... Args> auto sum(Args... args) const { return (value + ... + args); }
    template<class U> static constexpr int width() noexcept { return sizeof(U) + sizeof(T); }
    template<class U> T via(U x) const { return add(x); }
    template<class U> U &pick(U &x) const { return x; }
};
template<class B> int read(B &b) { return b.template add<int>(2); }
template<class B> int width_of() { return B::template width<long>(); }
struct Base {
    int n;
    template<int N> int plus() const { return n + N; }
};
struct Prefix { int first; };
struct Derived : Prefix, Base {};
struct Mode {
    template<class T> int get(T) & { return 1; }
    template<class T> int get(T) const & { return 2; }
    template<class T> int get(T) && { return 3; }
};
class Secret {
    template<int V> int hidden() const { return V; }
public:
    int answer() const { return hidden<42>(); }
};
struct {
    int n;
    template<int K> static constexpr int adjust() { return K + 2; }
} first{40}, second{2};
typedef struct { int value; } Number;
struct Copy {
    int n;
    Copy clone() const { return Copy{n + 1}; }
};
template<class T> T clone_or_copy(const T &p) {
    if constexpr (sizeof(T) == 8) return p;
    else return p.clone();
}
template<class T> int via_pointer(T *p) {
    if constexpr (sizeof(T) == 8) return *p;
    else return (*p).n;
}
template<class T> int via_arrow(T *p) {
    if constexpr (sizeof(T) == 8) return *p;
    else return p->n;
}
template<class T> auto read_value(T x) {
    if constexpr (sizeof(T) == 8) return x;
    else return x.value;
}
struct Indexed {
    int items[2];
    int operator[](int i) const { return items[i]; }
};
struct Callable {
    int operator()(int left, int right) const { return left + right; }
};
template<bool Use, class T> auto read_at(const T &value) {
    if constexpr (Use) return value[1];
    else return 42;
}
template<bool Use, class T> auto call_or_default(T value) {
    if constexpr (Use) return value(19, 23);
    else return 42;
}
template<class T> int nested_access(T value) {
    if constexpr (false) return value[0](1)[2].field;
    return 42;
}
Box<int> global{40};
int visits;
Box<int> &access_box() { ++visits; return global; }
static_assert(Box<int>::width<long>() == 12);
static_assert(Box<long>::width<long>() == 16);
static_assert(noexcept(Box<int>::width<int>()));

struct Channel {
    int base;
    template<class T> int pick(T) &;
    template<class T> int pick(T) const &;
    template<class T> int pick(T) &&;
    template<class T> static T twice(T);
};
int before(Channel &c) { return c.pick(2); }
template<class U> int Channel::pick(U n) && { return base + n + 2; }
template<class U> int Channel::pick(U n) & { return base + n; }
template<class U> int Channel::pick(U n) const & { return base + n + 1; }
template<class U> U Channel::twice(U n) { return n + n; }

struct Parent {
    template<class T> struct Value { T n; };
};
struct Reader : private Parent {
    using Parent::Value;
    template<class T> T &get(Value<T> &);
};
template<class U> U &Reader::get(Value<U> &v) { return v.n; }

struct Target { int value; };
template<class T> struct Adapter : Target {
    Adapter(T &item) { value = item.value; }
};
struct Ranked {
    template<class T> int operator()(T) const { return 1; }
    template<class T> int operator()(T *) const { return 2; }
    template<class T> int operator()(T, T) const { return 3; }
    template<class T> static int kind(T *) { return 4; }
    template<class T> static int kind(T) { return 5; }
    template<class T> int at(T) &;
    template<class T> int at(T *) &;
    template<class T> int at(T *) const & { return 8; }
    template<class T> int at(T *) && { return 9; }
    template<class T> int dead(T) { return T::missing; }
    template<class T> int dead(T *) { return 10; }
};
int early(Ranked &r, int *n) { return r.at(n); }
template<class U> int Ranked::at(U *p) & { return 7; }
template<class U> int Ranked::at(U n) & { return 6; }
struct Dispatcher {
    int choose(int) { return 1; }
    template<class T> int choose(T) { return 2; }
    template<class T> int operator()(T) const { return 3; }
    int operator()(int) const { return 4; }
    int read(Target *p) { return p->value; }
    template<class T> int read(T &v) {
        Adapter<T> *p = new Adapter<T>(v);
        int answer = read(static_cast<Adapter<T> *>(p));
        delete p;
        return answer;
    }
    int route(int) const { return 5; }
    template<class T> int route(T) { return 6; }
    static int twice(int v) { return v + v; }
    template<class T> static int twice(T v) { return v + 1; }
};
Dispatcher dispatcher;
int dispatch_count;
Dispatcher &access_dispatcher() { ++dispatch_count; return dispatcher; }

int main() {
    Ranked rank;
    const Ranked &read_only = rank;
    int sample = 1;
    if (rank(sample) != 1 || rank(&sample) != 2 || rank(sample, sample) != 3) return 26;
    if (Ranked::kind(&sample) != 4 || Ranked::kind(sample) != 5) return 27;
    if (rank.at(sample) != 6 || early(rank, &sample) != 7 || read_only.at(&sample) != 8 || Ranked{}.at(&sample) != 9) return 28;
    if (rank.dead(&sample) != 10) return 29;
    const Dispatcher &frozen = dispatcher;
    if (dispatcher.choose(0) != 1 || dispatcher.choose(0L) != 2 || dispatcher.choose<int>(0) != 2) return 21;
    if (dispatcher(0) != 4 || dispatcher(1L) != 3 || dispatcher.operator()<int>(1) != 3) return 22;
    if (dispatcher.route(0) != 6 || frozen.route(0) != 5) return 23;
    if (access_dispatcher().twice(21) != 42 || dispatch_count != 1 || Dispatcher::twice(41L) != 42) return 24;
    Box<int> data{42};
    if (dispatcher.read(data) != 42) return 25;
    Indexed indexed{{19, 42}};
    if (read_at<true>(indexed) != 42 || read_at<false>(Callable{}) != 42) return 18;
    if (call_or_default<true>(Callable{}) != 42 || call_or_default<false>(indexed) != 42) return 19;
    if (nested_access(1) != 42 || read_at<false>(1) != 42) return 20;
    Channel ch{40};
    const Channel &ro = ch;
    if (before(ch) != 42 || ch.pick(2L) != 42 || ro.pick(1) != 42) return 15;
    if (Channel{40}.pick(0) != 42 || Channel::twice(21L) != 42) return 16;
    Reader reader;
    Parent::Value<int> small{40};
    Reader::Value<long> big{41};
    reader.get(small) += 2;
    ++reader.get(big);
    if (small.n != 42 || big.n != 42) return 17;
    Box<int> b{40};
    Box<long> large{4000000000L};
    if (read(b) != 42 || b.via(2L) != 42 || large.add(1) != 4000000001L) return 1;
    if (b.cast() != 40 || sizeof(b.cast<long>()) != 8) return 2;
    Box<int> *p = &b;
    p->bump<2>();
    if (b.sum() != 42 || p->template sum<int, long>(-1, 1L) != 42) return 3;
    if (width_of<Box<int>>() != 12 || access_box().width<short>() != 6 || visits != 1) return 4;
    int n = 41;
    ++b.pick(n);
    if (n != 42) return 5;
    Derived d;
    d.n = 40;
    if (d.plus<2>() != 42) return 6;
    Mode m;
    const Mode c{};
    if (m.get(0) != 1 || c.get(0) != 2 || Mode{}.get(0) != 3) return 7;
    struct { int x, y; } local{20, 22};
    auto [x, y] = local;
    if (x + y != 42 || first.adjust<40>() != 42) return 8;
    auto copy(first);
    using C = decltype(copy);
    if constexpr (C::adjust<0>() != 2) return 9;
    second = first;
    if (second.n != 40 || copy.n != 40) return 10;
    Copy v{41};
    long plain = 42;
    Copy w = clone_or_copy(v);
    if (w.n != 42 || clone_or_copy(plain) != 42) return 11;
    if (via_pointer(&plain) != 42 || via_pointer(&w) != 42) return 12;
    if (via_arrow(&plain) != 42 || via_arrow(&w) != 42) return 14;
    if (read_value(Number{42}) != 42 || read_value(plain) != 42) return 13;
    Secret s;
    return s.answer() != 42;
}
