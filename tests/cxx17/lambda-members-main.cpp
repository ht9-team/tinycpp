#include "lambda-members.h"

struct Timer {
    int (*tick)(int) = [](int delta) { static int time; return time += delta; };
    int operator()() { return tick(1); }
};
Timer global_timer;
struct Direct {
    static int (*call)(int);
    inline static Hook adjust = [](int n) { return n - 1; };
};
int (*Direct::call)(int) = [](int n) { return n + 1; };

template<class T> struct Late { static T (*call)(T) noexcept; };
int before_definition() { return Late<int>::call(7); }
template<class U> U (*Late<U>::call)(U) noexcept = [](U n) noexcept { return n * 6; };

int effects;
Hook make_hook() { ++effects; return Direct::call; }
struct Factory { Hook callback = make_hook(); };

int created, moved, destroyed, copied;
struct Item {
    int n;
    Item() : n(21) { ++created; }
    Item(const Item &x) : n(x.n) { ++copied; }
    Item(Item &&x) noexcept : n(x.n) { ++moved; x.n = 0; }
    ~Item() { ++destroyed; }
};
using Transform = Item (*)(Item);
Transform transform() { return [](auto x) -> Item { x.n += 21; return x; }; }

int main() {
    if (other_slot() != &Pipeline<int>::apply || run_hook(21) != 42) return 1;
    if (update_total(41) != 42 || Pipeline<int>::total != 42 || Pipeline<long>::total != 1) return 2;
    Pipeline<int>::apply = Pipeline<int>::add;
    if (run_hook(40) != 42 || Pipeline<long>::apply(21L) != 42L) return 3;
    if (before_definition() != 42 || Direct::adjust(43) != 42) return 4;
    Timer a, b;
    if (a.tick != b.tick || b.tick != global_timer.tick) return 5;
    if (a.tick(40) != 40 || b() != 41 || global_timer() != 42) return 6;
    Factory first, second;
    if (effects != 2 || first.callback(41) != 42 || second.callback(41) != 42) return 7;
    {
        volatile Transform f = transform();
        Item value = f({});
        if (value.n != 42 || copied || !moved) return 8;
    }
    return created != 1 || destroyed != created + moved;
}
