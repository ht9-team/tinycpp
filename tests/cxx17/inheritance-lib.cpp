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
