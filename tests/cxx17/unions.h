#pragma once
union Number;
union Number {
    int integer;
    double real;
    unsigned short halves[4];
    int twice() const { return integer * 2; }
};
union Real { double d; float f; };
struct Coordinates { long x, y; };
union Block { Coordinates point; long words[2]; };
union Bits { unsigned a : 3; signed int b : 5; unsigned raw; };
static_assert(sizeof(Number) == 8 && alignof(Number) == 8);
static_assert(sizeof(Real) == 8 && sizeof(Block) == 16);
static_assert(sizeof(Bits) == 4);
Number to_real(Number n);
Real scale(Real r);
Block translate(Block b);
void replace(Bits &b);

struct Shared {
    static long &left, &right;
    static const long &view;
};
extern long &shared_alias;
Coordinates &shared_coordinates();
long sum_shared();
