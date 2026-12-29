#include "inheritance.h"
int Right::read() const { return value; }
void Right::add(int n) { value += n; }
int Both::total() const { return read() + extra + (int)weight; }
Right *right_of(Both *p) { return p; }
Right &right_ref(Both &p) { return p; }
Both *whole(Right *p) { return static_cast<Both *>(p); }
Right slice(Both b) { return b; }
Both shift(Both b, int n) { b.add(n); b.weight += .5; return b; }
More update(More m) { m.add(1); m.tail += m.extra; return m; }
int take_right(Right r) { return r.value; }
int select_base(const Right &r) { return 1; }
int select_base(const Both &b) { return 2; }

Enclosed::Enclosed(int n) : Left{1.5}, Right{n} {}
Right *Enclosed::address() { return this; }
Enclosed *Enclosed::recover(Right *p) { return static_cast<Enclosed *>(p); }
int Enclosed::inspect() const {
    Index copy = read();
    return copy + (int)weight;
}
int edit(Enclosed &e) {
    Right &r = e;
    r.add(1);
    return e.value;
}
Right &Last::expose() { return *this; }
int Last::read_twice() const { return unit * Right::read(); }
