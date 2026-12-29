#pragma once
struct Point { int x; int y; };
using Slot = int Point::*;
int read_point(const Point &p, Slot slot);
void put_point(Point *p, int Point::*slot, int n);
Slot select_slot(int n);
bool missing(Slot slot);
int total(Point p, Slot a, Slot b);
extern Slot initial;
