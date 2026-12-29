#include "data-members.h"
Slot initial;
int read_point(const Point &p, Slot slot) { return p.*slot; }
void put_point(Point *p, int Point::*slot, int n) { p->*slot = n; }
Slot select_slot(int n) { return n ? &Point::y : &Point::x; }
bool missing(Slot slot) { return !slot; }
int total(Point p, Slot a, Slot b) { return p.*a + p.*b; }
