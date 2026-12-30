#pragma once

struct Gauge {
    int value;
    int mode() &;
    int mode() const &;
    int mode() volatile &;
    int mode() const volatile &;
    int add(int n) volatile & noexcept;
    int peek() const volatile;
};

using Update = int (Gauge::*)(int) volatile & noexcept;
int update(volatile Gauge &g, Update p, int n);
int read_pair(const volatile int *a, const volatile int *b);
int route(int &);
int route(const int &);
int route(volatile int &);
int route(volatile const int &);
int increment(int);
