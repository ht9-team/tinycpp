#include "methods.h"
Operation empty_operation;
int (Counter::*operations[3])(int) = {&Counter::add, &Counter::subtract, nullptr};
Dispatch virtual_target = &Base::second;
Adjusted adjusted_target = &Counter::add;
Operation select_operation(bool negative) { return negative ? &Counter::subtract : &Counter::add; }
Operation identity(Operation op) { return op; }
Adjusted adjust(Operation op) { return op; }
int apply(Counter &c, int (Counter::*op)(int), int arg) { return (c.*op)(arg); }
int spill(int a, int b, int c, int d, int e, Operation op, int tail) {
    Counter counter{a + b + c + d + e};
    return (counter.*op)(tail);
}
double apply_scale(const Counter &c, Scale op, double factor) { return (c.*op)(factor); }
int dispatch(const Base *b, Dispatch op, int x) { return (b->*op)(x); }
int adjusted_call(Composite &c, Adjusted op) { return (c.*op)(22); }
struct Registry {
    static constexpr SavedOperations saved = {&Counter::add, &Base::second, nullptr};
};
constexpr SavedOperations Registry::saved;
const SavedOperations *saved_operations() { return &Registry::saved; }
