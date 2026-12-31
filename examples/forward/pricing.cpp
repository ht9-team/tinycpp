#include "pricing.h"

int active;
Ticket::Ticket(long value) : id(value) { ++active; }
Ticket::Ticket(const Ticket &other) : id(other.id) { ++active; }
Ticket::~Ticket() { --active; }
Quote adjust(Quote q, double delta) {
    q.price += delta;
    return q;
}
Totals combine(long a, long b, long c, long d, long e, long f, Totals old) {
    old.gross += a + b + c;
    old.net += d + e;
    old.fees += f;
    return old;
}
Ticket issue(Ticket old, long extra) { return Ticket(old.id + extra); }
