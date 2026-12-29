#include "operators.h"
int Number::operator+() const { return value; }
int Number::operator-() const { return -value; }
int Number::operator+(int n) && { return value + n + 100; }
int Number::operator*(int n) const { return value * n; }
int &Number::operator*() { return value; }
Number &Number::operator+=(int n) { value += n; return *this; }
Number &Number::operator=(int n) { value = n; return *this; }
bool Number::operator!() const { return value == 0; }
bool Number::operator==(const Number &other) const { return value == other.value; }
int operator+(const Number &n, int offset) { return n.value + offset; }
int operator+(int offset, const Number &n) { return offset + n.value + 10; }
Number operator-(const Number &n, const Number &other) { return Number{n.value - other.value}; }
int operator~(const Number &n) { return ~n.value; }
int operator<<(const Number &n, int shift) { return n.value << shift; }
int operator++(Number &n, int) { return n.value++; }
Number &operator++(Number &n) { ++n.value; return n; }
Number *Handle::operator->() const { return ptr; }
Handle Wrapper::operator->() const { return handle; }
