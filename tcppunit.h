#ifndef TCPP_UNIT_H
#define TCPP_UNIT_H

#include "tcpplex.h"
#include <stdint.h>

#include "tcppmem.h"
#include "tcpptype.h"

struct Node;
struct Closure;
struct MemberAlias;
struct EnumTag;
struct MemberUsing;
struct Generic;
struct ConstructorPath;
struct ClassArguments;
struct TemplateFriend;
struct QualifiedRecord;
struct ConstantObject;
struct DefaultExpression;

enum MemberAccess { MEMBER_PUBLIC, MEMBER_PRIVATE, MEMBER_PROTECTED };

struct Field {
    Token name; // A zero-length name denotes a direct base subobject.
    Type *type;
    int offset;
    Field *next;
    int access;
    bool reference, rvalue, mutable_field, has_default, throwing_default;
    int64_t initial;
    Field *referent;
    DefaultExpression *initializer;
    int sharing, context_index; // -1 virtual edge, positive vbase slot, zero ordinary
    int bit_shift, bit_width; // LSB within the first byte and number of value bits
};

struct Parameter {
    Type *type;
    Type *abi_pointer; // invisible reference, independent of source-level T&
    Parameter *next;
    bool has_default, reference, rvalue;
    int64_t default_value;
    DefaultExpression *default_expression;
    int local_slot;
    int abi_slot, abi_tail; // 0..5 GP register, -1..-8 XMM, 6+ stack word, below -8 empty argument
    Token name;
};

struct FriendAccess {
    Type *grantor;
    FriendAccess *next;
};

// A known callback (possibly null), or a bounded position in static storage.
struct ConstantAddress {
    Symbol *target;
    int index, row_offset;
    Type *range_type;
};

struct Symbol {
    Token name, namespace_name, spelling;
    const char *link_name;
    Type *type;
    Parameter *params;
    int arity; // -1 for objects
    int registers, vector_registers, stack_words;
    bool defined, literal, internal, variadic, block_only;
    Type *owner;
    int access;
    bool is_const, is_volatile, is_static, constructor, template_constructor, destructor, returns_reference;
    bool conversion, direct_only, returns_rvalue;
    bool pending_abi; // a by-value parameter or result still lacks a complete class layout
    bool indirect_return; // caller supplies storage before this and explicit arguments
    bool deleted, defaulted, defaulted_late;
    char ref_qualifier; // Itanium R (&), O (&&), or zero
    size_t offset, size, index;
    Symbol *next;
    int64_t *constant_value;
    ConstantAddress *constant_address;
    ConstantObject *constant_object;
    Symbol *overload, *base_variant;
    ConstructorPath *inherited; // direct bases contributing this constructor
    bool implicit_default;
    Symbol *delegates_to; // sole target of a delegating constructor, if any
    FriendAccess *friends;
    bool hidden_friend;
    unsigned init_order, fini_order; // one-based slots in ELF lifetime tables
    bool is_constexpr, is_inline, infer_return, return_known, nonthrowing, exact_return;
    bool extern_template, explicit_definition, specialization, body_requested;
    bool member_template_instance, shared_template_address;
    bool infer_reference, infer_forwarding, infer_const;
    Node *constant_body;
    DefaultExpression *deferred_body; // uninstantiated class-template body
    Field *bound_bits;
    Field *bound_variant;
    bool bound_mutable, bound_inactive;
    Symbol *bound_object; // fixed-address namespace binding, separate from its declared type
    int bound_offset;
    int object_alignment; // explicit requirement, independent of the type
    bool object_reference;
    bool tuple_binding, tuple_reference, tuple_rvalue; // declared element type, independent of its address slot
    int virtual_slot; // one-based, zero for nonvirtual members
    bool pure, sealed;
    bool infer_exception_spec, requires_nothrow; // deferred until all subobjects are known
    int context_slot; // saved construction table for a virtual-base constructor or destructor
};

struct Relocation {
    size_t offset;
    Symbol *symbol;
    unsigned type;
    Relocation *next;
};

struct DataRelocation {
    size_t offset;
    Symbol *symbol;
    int addend;
    DataRelocation *next;
};

struct ConversionFunction {
    Symbol *method;
    ConversionFunction *next;
};

// #pragma weak names are assembler spellings, independent of C++ scope.
struct WeakName {
    const char *text;
    WeakName *next;
};

struct SourceMap;
struct Unit {
    Arena persistent;
    SourceMap *origins;
    WeakName *weak_names;
    Symbol *storage_ops[20]; // 16 allocation/deallocation forms, then four sized deletes
    bool uses_new_handler;
    Token *alignment_name; // std::align_val_t identity shared by built-in fragments
    Symbol *exceptions; // shared pending and currently caught object pointers
    Symbol *exit_top, *exit_drain; // weak process-wide head and this object's local drain
    Symbol *symbols, *bindings; // decomposition names have no separate ELF storage
    Type *records;
    Type *va_list_type;
    MemberAlias *member_aliases;
    EnumTag *member_enums;
    MemberUsing *member_usings;
    ConversionFunction *conversions;
    Generic *member_templates, *member_type_templates, *conversion_templates;
    ClassArguments *class_arguments;
    TemplateFriend *template_friends;
    QualifiedRecord *incomplete;
    Closure *closures;
    unsigned closure_count, unnamed_count, initializer_count, finalizer_count;
    Relocation *relocs;
    DataRelocation *data_relocs;
    int data_alignment;
    ObjectImage text, data, rodata;
};

char *binding_linkage(Arena *a, Token area, Token *parts, int count);
char *linkage_name(Arena *a, Symbol *symbol, bool mangle, bool subobject = false);
Symbol *base_entry(Unit *unit, Symbol *symbol);
bool write_elf64(ObjectImage *out, Unit *unit);

#endif
