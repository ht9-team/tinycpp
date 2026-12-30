#include <tuple>
#include <type_traits>

int calls;
struct Pair {
    int left, right;
    template<unsigned long I> int &get() & {
        calls = 10 * calls + I + 1;
        return I == 0 ? right : left;
    }
    template<unsigned long I> int &get() && {
        calls = 10 * calls + I + 3;
        return I == 0 ? right : left;
    }
    template<unsigned long I> const int &get() const & {
        return I == 0 ? right : left;
    }
};

template<> struct std::tuple_size<Pair> { static constexpr unsigned long value = 2; };
template<> struct std::tuple_size<const Pair> { static constexpr unsigned long value = 2; };
template<unsigned long I> struct std::tuple_element<I, Pair> { using type = int; };
template<unsigned long I> struct std::tuple_element<I, const Pair> { using type = const int; };

namespace data {
struct Row { int item; };
template<unsigned long I> int &get(Row &row) { return row.item; }
template<unsigned long I> int get(Row &&row) { return row.item + I; }
}
template<> struct std::tuple_size<data::Row> { static constexpr unsigned long value = 2; };
template<unsigned long I> struct std::tuple_element<I, data::Row> { using type = int; };

struct Plain { int x; };
#ifdef TEST_EMPTY_SIZE
template<> struct std::tuple_size<Plain> {};
#endif

int main() {
    Pair pair{20, 22};
    auto &[a, b] = pair;
    static_assert(std::is_same_v<decltype(a), int>);
    static_assert(std::is_same_v<decltype((a)), int &>);
    if (calls != 12 || &a != &pair.right || &b != &pair.left) return 1;
    auto [c, d] = pair;
    c = 1;
    if (calls != 1234 || c + d != 21 || pair.right != 22) return 2;
    const auto &[e, f] = pair;
    static_assert(std::is_same_v<decltype(e), const int>);
    if (&e != &pair.right || &f != &pair.left) return 3;

    data::Row rows[2] = {{19}, {21}};
    for (auto &&[x, y] : rows) {
        if (&x != &y) return 4;
        ++x;
    }
    if (rows[0].item + rows[1].item != 42) return 5;
    auto [first, second] = rows[0];
    ++first;
    if (first != 21 || second != 21 || rows[0].item != 20) return 6;
    Plain p{42};
    auto &[field] = p;
    return &field != &p.x;
}
