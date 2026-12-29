#include "static-members.h"
static_assert(sizeof(Meter) == sizeof(int));
static_assert(noexcept(Meter::scale(1)));
static_assert(Meter::scale(14) == Meter::limit);
template<class T> struct Size {
    static constexpr int bytes = sizeof(T);
    static int get() {
        if constexpr (Meter::scale(14) == 42) return bytes;
        return 0;
    }
};
static_assert(Size<long>::bytes == 8);
int visits;
Meter &visit(Meter &m) { ++visits; return m; }
int main() {
    static_assert(Meter::bias == -4294967297L);
    if (&Meter::bias != other_bias() || *other_bias() != Meter::bias) return 6;
    Meter a{2};
    const Meter b{1};
    if (&Meter::count != other_count() || &Meter::limit != other_limit()) return 1;
    if (visit(a).add(visits) != 2 || visits != 1) return 2;
    ++visit(a).count;
    if (visits != 2 || b.count != 3 || b.read() != 7) return 3;
    Meter::count = 37;
    if (a.read() != 42 || *other_count() != 37) return 4;
    if (Size<int>::get() != 4 || Size<long>::get() != 8) return 5;
    return 0;
}
