#include "pricing.h"

int main() {
    Adjust update = adjust;
    Quote q{7.5, 4};
    Quote changed = update(q, 3.0);
    if (changed.price != 10.5 || changed.units != 4 || q.price != 7.5) return 1;
    Totals before{36, 30, 3};
    Totals after = combine(1, 2, 3, 4, 5, 6, before);
    if (after.gross != 42 || after.net != 39 || after.fees != 9) return 2;
    {
        Ticket original(20);
        Issue next = issue;
        Ticket one = next(original, 22);
        Ticket two = issue(one, 1);
        if (active != 3 || original.id != 20 || one.id != 42 || two.id != 43) return 3;
    }
    return active != 0;
}
