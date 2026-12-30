#include "tcppunit.h"

Type int_type = {INT_TYPE, 4, 4, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type uint_type = {UINT_TYPE, 4, 4, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type schar_type = {SCHAR_TYPE, 1, 1, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type short_type = {SHORT_TYPE, 2, 2, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type uchar_type = {UCHAR_TYPE, 1, 1, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type ushort_type = {USHORT_TYPE, 2, 2, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type bool_type = {BOOL_TYPE, 1, 1, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type long_type = {LONG_TYPE, 8, 8, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type ulong_type = {ULONG_TYPE, 8, 8, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type llong_type = {LLONG_TYPE, 8, 8, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type ullong_type = {ULLONG_TYPE, 8, 8, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type float_type = {FLOAT_TYPE, 4, 4, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type double_type = {DOUBLE_TYPE, 8, 8, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};

bool floating(Type *type) {
    return type->kind == FLOAT_TYPE || type->kind == DOUBLE_TYPE;
}

Type nullptr_type = {NULLPTR_TYPE, 8, 8, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type void_type = {VOID_TYPE, 0, 1, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type wchar_type = {WCHAR_TYPE, 4, 4, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type char16_type = {CHAR16_TYPE, 2, 2, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type char32_type = {CHAR32_TYPE, 4, 4, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
Type char_type = {CHAR_TYPE, 1, 1, nullptr, nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};

Type const_int_type = {INT_TYPE, 4, 4, nullptr, nullptr, nullptr, nullptr, true, false, nullptr, nullptr, nullptr, 0, nullptr};
Type const_char_type = {CHAR_TYPE, 1, 1, nullptr, nullptr, nullptr, nullptr, true, false, nullptr, nullptr, nullptr, 0, nullptr};

bool enum_type(Type *type) {
    return type->kind == SCOPED_ENUM || type->kind == UNSCOPED_ENUM;
}

Type *representation(Type *t) {
    if (enum_type(t)) t = t->base;
    if (t->kind == WCHAR_TYPE) return &int_type;
    if (t->kind == CHAR16_TYPE) return &ushort_type;
    if (t->kind == CHAR32_TYPE) return &uint_type;
    return t;
}

bool unsigned_integer(Type *t) {
    t = representation(t);
    return t->kind == UINT_TYPE || t->kind == ULONG_TYPE || t->kind == ULLONG_TYPE;
}

bool signed_bits(Type *type) {
    Type *t = representation(type);
    return !unsigned_integer(t) && t->kind != UCHAR_TYPE && t->kind != USHORT_TYPE && t->kind != BOOL_TYPE;
}

bool same_cv(Type *a, Type *b) {
    return a->read_only == b->read_only && a->is_volatile == b->is_volatile;
}

bool retains_cv(Type *dst, Type *src) {
    return (!src->read_only || dst->read_only) && (!src->is_volatile || dst->is_volatile);
}

bool same_type(Type *a, Type *b) {
    while (a != b) {
        if (a->kind != b->kind || a->size != b->size || !same_cv(a, b))
            return false;
        if (a->kind == ARRAY && a->extent != b->extent) return false;
        if (a->kind == MEMBER_POINTER && a->name != b->name) return false;
        if (a->signature || b->signature) {
            Symbol *x = a->signature, *y = b->signature;
            if (!x || !y || x->arity != y->arity || x->variadic != y->variadic ||
                x->returns_reference != y->returns_reference || x->returns_rvalue != y->returns_rvalue ||
                x->is_const != y->is_const || x->is_volatile != y->is_volatile || x->ref_qualifier != y->ref_qualifier ||
                x->nonthrowing != y->nonthrowing ||
                !same_type(x->type, y->type))
                return false;
            Parameter *q = y->params;
            for (Parameter *p = x->params; p; p = p->next) {
                if (!q || p->reference != q->reference || p->rvalue != q->rvalue) return false;
                if (!p->reference && !same_cv(p->type, q->type)) {
                    Type adjusted = *p->type;
                    adjusted.read_only = q->type->read_only;
                    adjusted.is_volatile = q->type->is_volatile;
                    if (!same_type(&adjusted, q->type)) return false;
                } else if (!same_type(p->type, q->type)) return false;
                q = q->next;
            }
            return true;
        }
        if (enum_type(a) || !a->base)
            return a->name == b->name;
        a = a->base;
        b = b->base;
    }
    return true;
}

// For naturally aligned scalars, arrays and records, any integer or
// pointer in an eightbyte overrides its SSE classification. Padding does
// not participate. Explicit alignment can leave trailing padding eightbytes.
static void classify_fields(Type *type, int offset, int *integer, int *sse) {
    if (type->kind == RECORD) {
        for (Field *f = type->fields; f; f = f->next)
            classify_fields(f->type, offset + f->offset, integer, sse);
    } else if (type->kind == ARRAY) {
        for (int i = 0; i < type->size; i += type->base->size)
            classify_fields(type->base, offset + i, integer, sse);
    } else if (floating(type)) {
        *sse |= 1 << (offset / 8);
    } else {
        *integer |= (method_pointer(type) ? 3 : 1) << (offset / 8);
    }
}

bool union_type(Type *type) {
    return type->kind == RECORD && type->info && type->info->is_union;
}

bool polymorphic(Type *type) {
    if (!type->info) return false;
    for (DispatchTable *t = &type->info->primary; t; t = t->next)
        if (t->count) return true;
    return false;
}

bool has_vptr(Type *type) {
    return type->info && (type->info->primary.count || type->info->virtuals);
}

// Direct and indirect empty bases share storage with unrelated objects.
// A named field is a real subobject even when its own type is empty.
bool empty_class(Type *type) {
    if (type->kind != RECORD || union_type(type) || has_vptr(type) || (type->info && type->info->bit_extent)) return false;
    for (Field *f = type->fields; f; f = f->next)
        if (f->name.length || !empty_class(f->type)) return false;
    return true;
}

// SysV NO_CLASS tail padding occupies memory but no argument register.
int register_bytes(Type *type) {
    if (type->size <= 16 && empty_class(type)) return 0;
    if (type->kind != RECORD || type->align != 16 || type->size != 16) return type->size;
    int integer = 0, sse = 0;
    classify_fields(type, 0, &integer, &sse);
    return ((integer | sse) & 2) ? 16 : 8;
}

int vector_mask(Type *type) {
    if (type->kind != RECORD) return floating(type) ? 1 : 0;
    if (type->size > 16) return 0;
    int integer = 0, sse = 0;
    classify_fields(type, 0, &integer, &sse);
    return sse & ~integer;
}

bool method_pointer(Type *type) {
    return type && type->kind == MEMBER_POINTER && type->base->kind == FUNCTION_TYPE;
}

// Expressions of these types carry an address, including small register returns.
bool aggregate_abi(Type *type) {
    return type->kind == RECORD || method_pointer(type);
}

bool indirect_result(Type *type) {
    return type->kind == RECORD && type->size > 16;
}

bool pointer_like(Type *t) {
    return t->kind == POINTER || t->kind == ARRAY;
}

static int fixed_base(Type *derived, Type *base) {
    if (derived->kind != RECORD || base->kind != RECORD) return -1;
    if (derived->name == base->name) return 0;
    int result = -1;
    for (Field *f = derived->fields; f && !f->name.length; f = f->next) {
        if (f->sharing < 0) continue;
        int offset = fixed_base(f->type, base);
        if (offset == -2 || (offset >= 0 && result >= 0)) return -2;
        if (offset >= 0) result = f->offset + offset;
    }
    return result;
}

Field *virtual_base(Type *type, Type *base) {
    if (type->info)
        for (Field *f = type->info->virtuals; f && f->sharing > 0; f = f->next)
            if (f->type->name == base->name) return f;
    return nullptr;
}

// Visit each shared region once. A nonvirtual descendant of a virtual
// base follows the same runtime displacement, plus its own fixed offset.
Field *shared_origin(Type *type, Type *base) {
    if (type->info && base->kind == RECORD)
        for (Field *f = type->info->virtuals; f && f->sharing > 0; f = f->next)
            if (fixed_base(f->type, base) >= 0) return f;
    return nullptr;
}

int base_offset(Type *derived, Type *base) {
    int result = fixed_base(derived, base);
    if (!derived->info || base->kind != RECORD) return result;
    for (Field *f = derived->info->virtuals; f && f->sharing > 0; f = f->next) {
        int offset = fixed_base(f->type, base);
        if (offset == -2 || (offset >= 0 && result != -1)) return -2;
        if (offset >= 0) result = f->offset + offset;
    }
    return result;
}

bool compatible(Type *dst, Type *src) {
    if (dst->kind == VOID_TYPE || src->kind == VOID_TYPE || dst->kind == ARRAY)
        return false;
    if (src->kind == NULLPTR_TYPE)
        return dst->kind == NULLPTR_TYPE || dst->kind == POINTER || dst->kind == MEMBER_POINTER;
    if (dst->kind == NULLPTR_TYPE) return false;
    if (method_pointer(dst) && method_pointer(src))
        return fixed_base(dst->member_of, src->member_of) >= 0 && !shared_origin(dst->member_of, src->member_of) && compatible(dst->base, src->base);
    if (dst->kind == MEMBER_POINTER || src->kind == MEMBER_POINTER)
        return dst->kind == src->kind && dst->name == src->name && same_type(dst->base, src->base);
    if (enum_type(dst) || src->kind == SCOPED_ENUM)
        return dst->kind == src->kind && dst->name == src->name;
    if (dst->kind == RECORD || src->kind == RECORD)
        return base_offset(src, dst) >= 0;
    if (dst->signature || src->signature) {
        // Ignore top-level pointer cv in a value conversion. C++17 permits
        // dropping noexcept but never adding it.
        Type view = *src;
        view.read_only = dst->read_only;
        view.is_volatile = dst->is_volatile;
        if (dst->signature && src->signature && !dst->signature->nonthrowing &&
            src->signature->nonthrowing) {
            Symbol relaxed = *src->signature;
            relaxed.nonthrowing = false;
            view.signature = &relaxed;
            return same_type(dst, &view);
        }
        return same_type(dst, &view);
    }
    if (dst->kind == POINTER) {
        if (!pointer_like(src))
            return false;
        Type *a = dst->base, *b = src->base;
        if (a->kind == VOID_TYPE) return retains_cv(a, b);
        if (a->kind == RECORD && b->kind == RECORD)
            return retains_cv(a, b) && base_offset(b, a) >= 0;
        // [conv.qual] Adding cv at a deeper level requires every intervening
        // pointer in the destination to be const, even when adding volatile.
        bool frozen = true;
        while (a->kind == b->kind) {
            if (!same_cv(a, b) && (!frozen || !retains_cv(a, b))) return false;
            if (a->kind == POINTER) frozen = frozen && a->read_only;
            else if (a->kind == ARRAY) {
                if (a->extent != b->extent) return false;
            } else {
                Type view = *b;
                view.read_only = a->read_only;
                view.is_volatile = a->is_volatile;
                return same_type(a, &view);
            }
            a = a->base;
            b = b->base;
        }
        return false;
    }
    return !pointer_like(src);
}

int align_to(int bytes, int alignment) {
    return (bytes + alignment - 1) & -alignment;
}
