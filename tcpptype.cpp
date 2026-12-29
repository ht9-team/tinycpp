#include "tcpptype.h"

Type int_type = {INT_TYPE, 4, 4, nullptr, nullptr, nullptr, nullptr, false};
Type uint_type = {UINT_TYPE, 4, 4, nullptr, nullptr, nullptr, nullptr, false};
Type uchar_type = {UCHAR_TYPE, 1, 1, nullptr, nullptr, nullptr, nullptr, false};
Type bool_type = {BOOL_TYPE, 1, 1, nullptr, nullptr, nullptr, nullptr, false};
Type long_type = {LONG_TYPE, 8, 8, nullptr, nullptr, nullptr, nullptr, false};
Type ulong_type = {ULONG_TYPE, 8, 8, nullptr, nullptr, nullptr, nullptr, false};
Type void_type = {VOID_TYPE, 0, 1, nullptr, nullptr, nullptr, nullptr, false};
Type char_type = {CHAR_TYPE, 1, 1, nullptr, nullptr, nullptr, nullptr, false};

Type const_int_type = {INT_TYPE, 4, 4, nullptr, nullptr, nullptr, nullptr, true};
Type const_char_type = {CHAR_TYPE, 1, 1, nullptr, nullptr, nullptr, nullptr, true};

bool same_type(Type *a, Type *b) {
    while (a != b) {
        if (a->kind != b->kind || a->size != b->size || a->read_only != b->read_only)
            return false;
        if (!a->base)
            return a->name == b->name;
        a = a->base;
        b = b->base;
    }
    return true;
}

bool pointer_like(Type *t) {
    return t->kind == POINTER || t->kind == ARRAY;
}

bool compatible(Type *dst, Type *src) {
    if (dst->kind == VOID_TYPE || src->kind == VOID_TYPE || dst->kind == ARRAY)
        return false;
    if (dst->kind == RECORD || src->kind == RECORD)
        return dst->kind == RECORD && src->kind == RECORD && dst->name == src->name;
    if (dst->kind == POINTER) {
        if (!pointer_like(src))
            return false;
        if (dst->base->kind == VOID_TYPE)
            return dst->base->read_only || !src->base->read_only;
        return same_type(dst->base, src->base) ||
            (dst->base->read_only && !dst->base->base &&
             dst->base->kind == src->base->kind && dst->base->name == src->base->name);
    }
    return !pointer_like(src);
}

int align_to(int bytes, int alignment) {
    return (bytes + alignment - 1) & -alignment;
}
