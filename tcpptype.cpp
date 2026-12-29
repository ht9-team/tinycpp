#include "tcpp.h"

Type int_type = {INT_TYPE, 4, 4, nullptr, {}, nullptr, nullptr};
Type char_type = {CHAR_TYPE, 1, 1, nullptr, {}, nullptr, nullptr};

bool same_type(Type *a, Type *b) {
    while (a != b) {
        if (a->kind != b->kind || a->size != b->size || !a->base)
            return false;
        a = a->base;
        b = b->base;
    }
    return true;
}

bool pointer_like(Type *t) {
    return t->kind == POINTER || t->kind == ARRAY;
}

bool compatible(Type *dst, Type *src) {
    if (dst->kind == RECORD || src->kind == RECORD || dst->kind == ARRAY)
        return false;
    if (dst->kind == POINTER)
        return pointer_like(src) && same_type(dst->base, src->base);
    return !pointer_like(src);
}

int align_to(int bytes, int alignment) {
    return (bytes + alignment - 1) & -alignment;
}
