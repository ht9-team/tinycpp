#include "overload.h"
int pick(unsigned x) { return 4; }
int pick(long long x) { return 3; }
int pick(int x) { return 1; }
int pick(long x) { return 2; }
int pick(char x) { return 5; }
int pick(bool x) { return 6; }
int pick() { return 7; }
int pick(int x, int y) { return x + y; }
int indirect(const int *x) { return 2; }
int indirect(int *x) { return 1; }
int indirect(const void *x) { return 3; }
int read_ref(int &x) { return ++x; }
int read_ref(const int &x) { return x + 10; }
int with_default(int x, int y) { return x + y; }
int with_default(long x) { return 2; }
Choice::Choice() : tag(1) {}
Choice::Choice(int n) : tag(n + 1) {}
Choice::Choice(long n) : tag(n + 3) {}
int Choice::value() { return tag; }
int Choice::value() const { return tag + 10; }
int Choice::add(int n) const { return tag + n; }
int Choice::add(long n) const { return tag + n + 100; }
Cursor &Cursor::operator++() { ++value; return *this; }
int Cursor::operator++(int n) { return value++ + n; }
Cursor &Cursor::operator--() { --value; return *this; }
int Cursor::operator--(int n) { return value-- - n; }
int Cursor::operator()(int delta) const { return value + delta; }
int &Cursor::operator[](int index) { return value; }
