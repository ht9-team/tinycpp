#include "state.h"
int *other_cell() { return &cell<int>; }
int *other_counter() { return &counter<20>; }
void update() {
    cell<int> += 22;
    counter<20> += 22;
    all_from<true, true> = false;
}
