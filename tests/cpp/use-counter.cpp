#include "counter.h"
int main() {
    Counter x, y;
    x.set(3);
    y.set(10);
    Counter *p = &x;
    const Counter *view = p;
    if (p->add(4) != 7 || y.add() != 11) return 1;
    if (view->current() != 7 || sizeof(Counter) != 4) return 2;
    if (diff(view, &y, &x) != 3) return 3;
    int dst = 20, src = 22;
    if (update_ref(dst, src) != 42 || dst != 42 || src != 22) return 4;
    return 0;
}
