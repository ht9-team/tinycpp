#include "state.h"
static_assert(total_from<42>() == 42);
static_assert(total_from<-3, 20, 25>() == 42);
static_assert(Numbers<>::sum == 42 && Numbers<1, 20, 21>::sum == 42);
static_assert(Numbers<2, 20, 21>::sum == 43);
struct Point { int x; int y; };
template<class T> T origin{20, 22};
template<int *P> int *address = P;
int value = 42;

int main() {
    if (other_cell() != &cell<int> || other_counter() != &counter<20>) return 1;
    if (cell<int> || counter<20> != 20 || counter<21> != 21) return 2;
    if (!all_true<> || all_true<true, false> || !all_from<true, true>) return 3;
    if (all_from<false> || !all_from<true>) return 4;
    cell<int> = 20;
    update();
    if (cell<int> != 42 || counter<20> != 42 || cell<long> != 0) return 5;
    if (all_from<true, true> || !all_from<true> || counter<21> != 21) return 6;
    if (origin<Point>.x + origin<Point>.y != 42) return 7;
    return *address<&value> != 42;
}
