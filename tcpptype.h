#ifndef TCPP_TYPE_H
#define TCPP_TYPE_H

struct Token;
struct Field;
struct Symbol;
struct Type;
enum TypeKind { INT_TYPE, UINT_TYPE, CHAR_TYPE, SCHAR_TYPE, UCHAR_TYPE, SHORT_TYPE, USHORT_TYPE, BOOL_TYPE, LONG_TYPE, ULONG_TYPE, LLONG_TYPE, ULLONG_TYPE, WCHAR_TYPE, CHAR16_TYPE, CHAR32_TYPE, UNSCOPED_ENUM, FLOAT_TYPE, DOUBLE_TYPE, SCOPED_ENUM, VOID_TYPE, NULLPTR_TYPE, POINTER, ARRAY, RECORD, FUNCTION_TYPE, MEMBER_POINTER };

struct VirtualSlot {
    Symbol *method;
    VirtualSlot *next;
    Type *region; // owning virtual base, or null for the nonvirtual part
    int adjustment; // final overrider offset within that region
    bool conflict;
    Type *promised; // original slot result for a covariant return
    int result_delta; // from the final return type to the original slot return type
};

struct DispatchTable {
    VirtualSlot *slots;
    DispatchTable *next;
    int count, offset, address_point;
    Type *region, *view; // virtual storage owner and static vptr layout
};

struct ConstructorSet;

struct ClassInfo {
    DispatchTable primary;
    Symbol *table, *descriptor;
    Field *virtuals; // unique shared subobjects in construction order
    int virtual_count, nonvirtual_size, contexts;
    bool sealed, local, is_union, anonymous;
    int bit_extent; // occupied bytes, including unnamed padding fields
    ConstructorSet *constructors; // populated only for using Base::Base
};

struct Type {
    TypeKind kind;
    int size, align;
    Type *base;
    Token *name;
    Field *fields;
    Type *next;
    bool read_only, is_volatile;
    Symbol *signature;
    Type *member_of;
    ClassInfo *info;
    int extent; // array bound, zero for an unknown outer bound
    Type *enum_promotion; // non-null only for an enum without a fixed underlying type
};

extern Type int_type;
extern Type uint_type;
extern Type schar_type;
extern Type short_type;
extern Type uchar_type;
extern Type ushort_type;
extern Type char_type;
extern Type wchar_type;
extern Type char16_type;
extern Type char32_type;
extern Type bool_type;
extern Type long_type;
extern Type ulong_type;
extern Type llong_type;
extern Type ullong_type;
extern Type float_type;
extern Type double_type;
bool floating(Type *type);
extern Type void_type;
extern Type nullptr_type;
extern Type const_int_type;
extern Type const_char_type;
bool enum_type(Type *type);
Type *representation(Type *t);
bool unsigned_integer(Type *t);
bool signed_bits(Type *type);
bool same_type(Type *a, Type *b);
bool same_cv(Type *a, Type *b);
bool retains_cv(Type *dst, Type *src);
bool method_pointer(Type *type);
bool aggregate_abi(Type *type);
bool indirect_result(Type *type);
int vector_mask(Type *type);
bool polymorphic(Type *type);
bool has_vptr(Type *type);
Field *virtual_base(Type *type, Type *base);
Field *shared_origin(Type *type, Type *base);
bool union_type(Type *type);
bool empty_class(Type *type);
int register_bytes(Type *type);
bool pointer_like(Type *type);
// Complete-object displacement, -1 for no path, -2 for ambiguity.
int base_offset(Type *derived, Type *base);
bool compatible(Type *dst, Type *src);
int align_to(int bytes, int alignment);

#endif
