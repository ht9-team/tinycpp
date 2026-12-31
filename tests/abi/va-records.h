#pragma once
struct Single { int n; };
struct IntReal { int n; double x; };
struct RealInt { double x; long n; };
struct Reals { double x, y; };
struct Words { long a, b; };
struct Large { long a, b, c; };
struct alignas(16) Aligned { long first, second; };

int records(int tag, ...);
int rollback(int tag, ...);
