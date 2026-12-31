#include <type_traits>

// The dispatcher supplies the channel. Only the remaining argument types
// may be deduced a second time from the values passed to dispatch().
constexpr int channel(int id) noexcept { return id + 2; }
constexpr long record(int id, long value, int delta) { return id + value - delta; }
constexpr int total(int id, int value) noexcept { return id + value; }
constexpr int distance(long start, int end) { return end - start; }
int report(int id, long value, ...) { return id + value; }

template<class R, class... A, bool B>
constexpr R dispatch(R (*fn)(int, A...) noexcept(B), A... args) noexcept(B) {
    return fn(40, args...);
}
template<class R, class H, class... A>
constexpr R apply(R (*fn)(H, A...), H head, A... rest) {
    return fn(head, rest...);
}
template<class R, class... A>
int fold(R (*fn)(R, A...), R seed, A... rest) { return fn(seed, rest...); }
template<class R, class... A>
int count(R (&)(int, A...)) { return sizeof...(A); }
template<class R, class... A>
int count_varargs(R (*)(int, A..., ...)) { return sizeof...(A); }
template<class R, class... A>
int same_tail(R (*)(int, A...), R (*)(long, A...)) { return sizeof...(A); }

static_assert(dispatch(channel) == 42 && noexcept(dispatch(channel)));
static_assert(dispatch(record, 5L, 3) == 42 && !noexcept(dispatch(record, 5L, 3)));
static_assert(std::is_same_v<decltype(dispatch(record, 5L, 3)), long>);
static_assert(apply(distance, 10L, 52) == 42);

template<class...> struct Types {};
template<class> struct Format { static constexpr int size = -1; };
template<class R, class... A, bool B>
struct Format<R (*)(int, A...) noexcept(B)> {
    using result = R;
    using fields = Types<A...>;
    static constexpr int size = sizeof...(A);
    static constexpr bool safe = B;
};
static_assert(Format<decltype(&channel)>::safe && Format<decltype(&channel)>::size == 0);
static_assert(!Format<decltype(&record)>::safe && Format<decltype(&record)>::size == 2);
static_assert(std::is_same_v<Format<decltype(&record)>::result, long>);
static_assert(std::is_same_v<Format<decltype(&record)>::fields, Types<long, int>>);
static_assert(Format<int (*)()>::size == -1 && Format<decltype(&distance)>::size == -1);
static_assert(Format<decltype(&report)>::size == -1);

template<class> struct Packet;
template<class R, class H, class... A> struct Packet<R(H, A...)> {
    using header = H;
    using payload = Types<A...>;
};
static_assert(std::is_same_v<Packet<decltype(distance)>::header, long>);
static_assert(std::is_same_v<Packet<decltype(distance)>::payload, Types<int>>);
static_assert(std::is_same_v<Packet<int(int &, const long &)>::payload, Types<const long &>>);

struct Sink {
    int bias;
    int write(int id, long value, int delta) const & noexcept {
        return bias + id + value - delta;
    }
};
template<class C, class R, class... A, bool B>
R send(const C &sink, R (C::*fn)(int, long, A...) const & noexcept(B), A... args) noexcept(B) {
    return (sink.*fn)(40, 5L, args...);
}
template<class> struct Method;
template<class R, class C, class... A>
struct Method<R (C::*)(int, long, A...) const & noexcept> {
    using owner = C;
    using fields = Types<A...>;
};
using Write = Method<decltype(&Sink::write)>;
static_assert(std::is_same_v<Write::owner, Sink> && std::is_same_v<Write::fields, Types<int>>);

int main() {
    Sink sink{2};
    static_assert(noexcept(send(sink, &Sink::write, 5)));
    if (send(sink, &Sink::write, 5) != 42) return 1;
    if (dispatch(channel) != 42 || dispatch(record, 5L, 3) != 42) return 2;
    if (apply(distance, 10L, 52) != 42 || fold(total, 39, 3) != 42) return 3;
    if (count(record) != 2 || count_varargs(report) != 1) return 4;
    return same_tail(total, distance) != 1;
}
