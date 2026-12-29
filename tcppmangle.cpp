#include "tcppunit.h"
#include <string.h>

static char *write_name(char *p, const Token *name) {
    size_t power = 1;
    while (power <= name->length / 10)
        power *= 10;
    while (power) {
        *p++ = (char)('0' + name->length / power % 10);
        power /= 10;
    }
    memcpy(p, name->text, name->length);
    return p + name->length;
}

struct Substitution {
    Type *type;
    unsigned index;
    Substitution *next;
};

static char *write_type(Arena *a, char *p, Type *t, Substitution **list) {
    if (t->kind == UINT_TYPE || t->kind == UCHAR_TYPE) {
        *p++ = t->kind == UINT_TYPE ? 'j' : 'h';
        return p;
    }
    if (t->kind == LONG_TYPE || t->kind == ULONG_TYPE || t->kind == VOID_TYPE) {
        *p++ = t->kind == LONG_TYPE ? 'l' : t->kind == ULONG_TYPE ? 'm' : 'v';
        return p;
    }
    if (t->kind == INT_TYPE || t->kind == CHAR_TYPE || t->kind == BOOL_TYPE) {
        *p++ = t->kind == INT_TYPE ? 'i' : t->kind == BOOL_TYPE ? 'b' : 'c';
        return p;
    }
    for (Substitution *s = *list; s; s = s->next) {
        if (!same_type(s->type, t))
            continue;
        *p++ = 'S';
        if (s->index) {
            unsigned id = s->index - 1;
            unsigned power = 1;
            while (power <= id / 36)
                power *= 36;
            while (power) {
                *p++ = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[id / power % 36];
                power /= 36;
            }
        }
        *p++ = '_';
        return p;
    }
    if (t->kind == POINTER) {
        *p++ = 'P';
        if (t->base->read_only) {
            *p++ = 'K';
            Substitution *known = *list;
            while (known && known->type != t->base)
                known = known->next;
            if (!known) {
                Substitution *q = (Substitution *)a->alloc(sizeof(Substitution));
                if (!q)
                    return nullptr;
                *q = {t->base, *list ? (*list)->index + 1 : 0, *list};
                *list = q;
            }
        }
        p = write_type(a, p, t->base, list);
        if (!p)
            return nullptr;
    } else {
        p = write_name(p, t->name);
    }
    Substitution *s = (Substitution *)a->alloc(sizeof(Substitution));
    if (!s)
        return nullptr;
    *s = {t, *list ? (*list)->index + 1 : 0, *list};
    *list = s;
    return p;
}

char *linkage_name(Arena *a, Symbol *symbol, bool mangle) {
    Token name = symbol->name;
    size_t cap = name.length + 24;
    Parameter *explicit_params = symbol->owner ? symbol->params->next : symbol->params;
    if (symbol->owner)
        cap += symbol->owner->name->length + 32;
    if (mangle) {
        for (Parameter *p = explicit_params; p; p = p->next) {
            Type *t = p->type;
            while (t->kind == POINTER) {
                ++cap;
                t = t->base;
            }
            cap += (t->name ? t->name->length : 0) + 24;
        }
    }
    char *text = (char *)a->alloc(cap);
    if (!text)
        return nullptr;
    if (!mangle) {
        memcpy(text, name.text, name.length);
        return text;
    }
    text[0] = '_';
    text[1] = 'Z';
    char *p = text + 2;
    Substitution *list = nullptr;
    if (symbol->owner) {
        *p++ = 'N';
        if (symbol->is_const)
            *p++ = 'K';
        p = write_name(p, symbol->owner->name);
        if (symbol->constructor || symbol->destructor) {
            *p++ = symbol->constructor ? 'C' : 'D';
            *p++ = '1';
        } else {
            p = write_name(p, &name);
        }
        *p++ = 'E';
        list = (Substitution *)a->alloc(sizeof(Substitution));
        if (!list)
            return nullptr;
        list->type = symbol->owner;
    } else {
        p = write_name(p, &name);
    }
    if (!explicit_params)
        *p++ = 'v';
    for (Parameter *param = explicit_params; param; param = param->next) {
        p = write_type(a, p, param->type, &list);
        if (!p)
            return nullptr;
    }
    *p = 0;
    return text;
}
