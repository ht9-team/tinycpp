#pragma once
struct Small { char a, b, c; };
struct Pair { int a, b; };
struct Triple { int a, b, c; };
struct Wide { long a, b; };
struct Large {
    long a, b, c;
    Large shifted(int delta) const;
};
Small letters();
Pair split(int x);
Triple triple(int x);
Wide reverse_words(Wide x);
Large combine(int a, int b, int c, int d, int e, int f, int g);
Large relay(Large x, int n);
Large from_method(const Large &x);
