#pragma once
struct WideResult { long x, y, z; };
struct Counter {
    int n;
    int add(int x) { return n + x; }
    int subtract(int x) { return n - x; }
    int &cell() & { return n; }
    int take() && { return n; }
    double scale(double x) const noexcept { return n * x; }
    WideResult wide(int a, int b, int c, int d, int e, int f) const {
        return {n + a + b, c + d, e + f};
    }
};
struct Prefix { long prefix; };
struct Composite : Prefix, Counter {};
struct Base {
    virtual int first(int x) const { return x; }
    virtual int second(int x) const { return x + 1; }
};
struct Derived : Base {
    int second(int x) const override { return x + 2; }
};
using Operation = int (Counter::*)(int);
using Adjusted = int (Composite::*)(int);
typedef int (Base::*Dispatch)(int) const;
using Scale = double (Counter::*)(double) const noexcept;
extern Operation empty_operation;
extern Operation operations[3];
extern Dispatch virtual_target;
extern Adjusted adjusted_target;
Operation select_operation(bool negative);
Operation identity(Operation op);
Adjusted adjust(Operation op);
int apply(Counter &c, int (Counter::*op)(int), int arg);
int spill(int a, int b, int c, int d, int e, Operation op, int tail);
double apply_scale(const Counter &c, Scale op, double factor);
int dispatch(const Base *b, Dispatch op, int x);
int adjusted_call(Composite &c, Adjusted op);

// Pass a pointer across translation units so every consumer reads the
// producer's actual ABI representation, including the receiver adjustment.
struct SavedOperations {
    Adjusted shifted;
    Dispatch slot;
    Operation empty;
};
const SavedOperations *saved_operations();
