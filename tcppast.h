#ifndef TCPP_AST_H
#define TCPP_AST_H

#include "tcppunit.h"

enum Kind {
    NUM, VAR, ADDR, DEREF, MEMBER, CALL, CONVERT, REINTERPRET, TEMPORARY, NEG, NOT, INV, PREINC, POSTINC,
    MUL, DIVIDE, MOD, ADD, SUB, SHL, SHR, LT, LE, GT, GE, EQ, NE,
    BAND, BXOR, BOR, LAND, LOR, CHOOSE, ASSIGN, COMPOUND,
    BLOCK, RETURN, IF, LOOP, BREAK, CONTINUE, EXPR, ZERO_FILL, SWITCH, CASE_LABEL, DEFAULT_LABEL, GOTO_STMT, NAMED_LABEL, VA_START, VA_ARG, SEQUENCE, STATIC_INIT,
    RESULT_OBJECT, INITIALIZE_INTO, METHOD_VALUE, METHOD_TARGET, VIRTUAL_THUNK,
    RAISE, PROTECTED_BLOCK, HANDLER, ROLLBACK_SCOPE, EXCHANGE_POINTER,
    REGISTER_STATIC, DRAIN_STATICS, FINISH_STATIC
};

struct Label {
    size_t head, position;
};

struct Node {
    Kind kind;
    Type *type;
    int64_t value; // immediate, local slot or increment
    Symbol *symbol;
    Node *left, *right, *third, *fourth, *next;
    Node *unwind; // active automatic cleanups at this transfer point
    Node *after_call; // caller-owned parameter or receiver cleanup
    unsigned height;
    int abi_slot, abi_tail, result_slot, virtual_slot;
    int closure_slot; // destination of a lambda capture initialization block
    Label target;
    int64_t *constant_value;
    ConstantAddress *constant_address;
    ConstantObject *constant_object;
    bool zero_literal; // integer literal eligible for a null pointer conversion
    bool braced_scalar; // delay list narrowing checks until overload selection
    bool declared_reference, declared_rvalue, xvalue, mutable_member, function_designator, captured_name;
    bool automatic_name; // eligible local or by-value parameter in a return operand
    bool table_install; // runtime vptr writes, relocated separately for constant objects
    bool copy_source; // bind a nontrivial copy source once before visiting fields
    bool local_aggregate; // braced automatic object with its own evaluation lifetime
    bool lexical_scope; // ends automatic object lifetimes, unlike an initializer group
    bool deferred_member; // dependent member in a discarded template arm
    bool value_initialized; // a defaulted constructor invoked after zero-initialization
    bool this_pointer; // the receiver address of a member initializer or constructor
    int base_slot; // vbase displacement word before the vtable address point
    Node *construction; // selected construction table for base initialization
    bool base_subobject; // implicit base path, not a new object expression
    bool mixed_bits; // conditional glvalue with different storage layouts
    bool implicit_throw; // potentially throwing operation lowered without a function symbol
    Field *bits; // bit-field glvalue, including a structured binding
    Field *variant; // union member selected by a constant expression
    Type *calculation_type; // promoted operands for compound assignment
    Type *declared_type; // only unparenthesized names and member access
};

struct Function {
    Symbol *symbol;
    Node *body;
    int frame, save_area, stack_alignment, list_flags;
};

Symbol *exception_storage(Unit *unit);
bool x86_64_generate(Unit *unit, const Function *fn);

#endif
