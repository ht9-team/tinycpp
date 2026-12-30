#pragma once
struct Flags {
    unsigned a : 3;
    signed int b : 5;
    unsigned c : 12;
    bool ok : 1;
    unsigned : 0;
    unsigned d : 7;
    char tail;
};
struct Wide { unsigned long low : 5, high : 59; };
struct Mixed {
    unsigned char a : 3;
    unsigned short b : 11;
    unsigned char : 2;
    unsigned char c : 5;
    char tail;
};
struct Split { unsigned a : 30, b : 4; int c : 28; };
static_assert(sizeof(Flags) == 8 && alignof(Flags) == 4);
static_assert(sizeof(Wide) == 8 && alignof(Wide) == 8);
static_assert(sizeof(Mixed) == 4 && alignof(Mixed) == 2);
static_assert(sizeof(Split) == 8);
Flags revise(Flags);
Wide adjust(Wide);
int mixed(const Mixed &);
void split(Split &);
extern Flags initial;
struct ExtraBits {
    unsigned char tag;
    unsigned char small : 20;
    char tail;
    unsigned long large : 72;
    char end;
};
void update_extra(ExtraBits &);
