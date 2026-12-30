#include "methods.h"
#include <type_traits>
static_assert(sizeof(Operation) == 16 && alignof(Operation) == 8);
static_assert(std::is_same_v<Operation, decltype(&Counter::add)>);
static_assert(std::is_same_v<Scale, decltype(&Counter::scale)>);
static_assert(std::is_member_pointer_v<Dispatch> && std::is_member_function_pointer_v<Dispatch>);
static_assert(!std::is_member_object_pointer_v<Dispatch> && !std::is_pointer_v<Dispatch>);
static_assert(!std::is_member_function_pointer_v<int Counter::*>);
static_assert(!std::is_member_function_pointer_v<int (*)(int)>);
constexpr Operation plus_op = &Counter::add;
constexpr Operation nothing = nullptr;
static_assert(plus_op != nullptr && nothing == nullptr);
static_assert(plus_op != &Counter::subtract);
struct Callbacks { Operation first; Operation second; };
int apply_ref(Counter &c, const Operation &op) { return (c.*op)(1); }
int trace;
Counter *visit(Counter *c) { trace = 10 * trace + 1; return c; }
Operation target() { trace = 10 * trace + 2; return &Counter::add; }
int operand() { trace = 10 * trace + 3; return 22; }
decltype(nullptr) reset() { ++trace; return nullptr; }
int main() {
    Counter c{20};
    Operation empty{};
    if (empty || empty_operation || operations[2] || identity(nullptr)) return 1;
    int (Counter::*op)(int) = select_operation(false);
    if (op != plus_op || !op || apply(c, op, 22) != 42) return 2;
    if (select_operation(true) != operations[1] || (c.*operations[1])(3) != 17) return 3;
    if (spill(2, 3, 4, 5, 6, &Counter::add, 22) != 42) return 4;
    if ((visit(&c)->*target())(operand()) != 42 || trace != 123) return 5;
    op = reset();
    if (op != nullptr || trace != 124) return 6;
    Callbacks saved{plus_op};
    if (saved.second || (c.*saved.first)(22) != 42) return 7;
    auto ref = &Counter::cell;
    (c.*ref)() = 21;
    if (c.n != 21 || (Counter{42}.*&Counter::take)() != 42) return 8;
    Scale safe = &Counter::scale;
    double (Counter::*relaxed)(double) const = safe;
    static_assert(noexcept((c.*safe)(2.0)) && !noexcept((c.*relaxed)(2.0)));
    if (apply_scale(c, safe, 2.0) != 42.0 || (c.*relaxed)(2.0) != 42.0) return 9;
    WideResult wide = (c.*&Counter::wide)(1, 2, 3, 4, 5, 6);
    if (wide.x != 24 || wide.y != 7 || wide.z != 11) return 10;
    Derived d;
    if (dispatch(&d, &Base::second, 40) != 42 || (d.*virtual_target)(40) != 42) return 11;
    if (dispatch(&d, &Base::first, 42) != 42) return 12;
    Composite both;
    both.prefix = 99;
    both.n = 20;
    Adjusted shifted = plus_op;
    if (shifted != adjusted_target || adjust(plus_op) != shifted || adjust(nullptr)) return 13;
    if (adjusted_call(both, shifted) != 42 || (both.*adjusted_target)(22) != 42) return 14;
    if ((both.*plus_op)(22) != 42 || both.prefix != 99) return 15;
    if (apply_ref(c, &Counter::add) != 22) return 16;
    const SavedOperations *saved_ops = saved_operations();
    if (saved_ops->empty || (both.*saved_ops->shifted)(22) != 42 || both.prefix != 99) return 17;
    if ((d.*saved_ops->slot)(40) != 42) return 18;
    return 0;
}
