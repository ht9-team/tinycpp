#pragma once

// Both the callback signature and the exported declarations precede
// the layouts. They must get the same SysV slots as the definitions.
struct Quote;
struct Totals;
class Ticket;
using Adjust = Quote (*)(Quote, double);
using Issue = Ticket (*)(Ticket, long);
Quote adjust(Quote q, double delta);
Totals combine(long a, long b, long c, long d, long e, long f, Totals old);
Ticket issue(Ticket old, long extra);
extern int active;

struct Quote { double price; long units; };
struct Totals { long gross, net, fees; };
class Ticket {
public:
    long id;
    explicit Ticket(long value);
    Ticket(const Ticket &other);
    ~Ticket();
};
