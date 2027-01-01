#pragma once
struct Single { int n; };
struct IntReal { int n; double x; };
struct RealInt { double x; long n; };
struct Reals { double x, y; };
struct Words { long a, b; };
struct Large { long a, b, c; };
struct alignas(16) Aligned { long first, second; };
struct alignas(32) VaPair { long key; double value; };
struct alignas(64) VaEntry { long index; VaPair pair; };
struct alignas(128) VaEdge { long value; };
struct alignas(256) VaGroup { long count; VaEntry entry; };
struct alignas(4096) VaPage { long first; alignas(2048) long middle; };
static_assert(sizeof(VaPage) == 4096 && alignof(VaPage) == 4096);
struct VaIndirect {
    int value;
    VaIndirect(int n) : value(n) {}
    VaIndirect(const VaIndirect &other) : value(other.value + 1) {}
};

int records(int tag, ...);
int rollback(int tag, ...);
int nested_va(int tag, ...);
int aligned_va(int a, int b, int c, int d, int e, int f, int last, ...);
Large named_registers(IntReal first, Words words, Reals reals, RealInt last, ...);
int named_records(Words first, Words second, int tag, Words spilled, VaEntry last, ...);
int named_indirect(VaIndirect last, ...);
