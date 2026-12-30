#include "tcppunit.h"
#include <string.h>

static char *write_decimal(char *p, size_t number) {
    size_t power = 1;
    while (power <= number / 10)
        power *= 10;
    while (power) {
        *p++ = (char)('0' + number / power % 10);
        power /= 10;
    }
    return p;
}

static char *write_name(char *p, const Token *name) {
    p = write_decimal(p, name->length);
    memcpy(p, name->text, name->length);
    return p + name->length;
}

struct Substitution {
    Type *type;
    bool qualified, reference, rvalue;
    unsigned index;
    Substitution *next;
    Token prefix; // namespace component sequence, without the final type name
};

// Itanium substitutions are numbered after their component types. Ignore
// top-level cv on value parameters, but encode it on a pointer's pointee.
static bool same_unqualified(Type *a, Type *b) {
    if (a->kind != b->kind || a->name != b->name || a->size != b->size)
        return false;
    if (a->kind == FUNCTION_TYPE) return same_type(a, b);
    return !a->base || same_type(a->base, b->base);
}

static char *write_substitution(char *p, unsigned index) {
    *p++ = 'S';
    if (index) {
        unsigned id = index - 1;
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

// Namespace components and parameter types share one substitution table.
// Start with the longest previously emitted prefix, then register each
// additional component. The standard abbreviation St takes no index.
static char *write_prefix(Arena *a, char *p, Token area, Substitution **list) {
    Substitution *best = nullptr;
    size_t length = 0;
    for (Substitution *s = *list; s; s = s->next) {
        size_t n = s->prefix.length;
        if (n <= length || n > area.length || (n < area.length && area.text[n] != '$')) continue;
        if (!memcmp(area.text, s->prefix.text, n)) {
            best = s;
            length = n;
        }
    }
    if (best) p = write_substitution(p, best->index);
    else if (area.length >= 3 && !memcmp(area.text, "std", 3) &&
             (area.length == 3 || area.text[3] == '$')) {
        *p++ = 'S';
        *p++ = 't';
        length = 3;
    }
    size_t start = length ? length + 1 : 0;
    for (size_t i = start; i <= area.length; ++i) {
        if (i < area.length && area.text[i] != '$') continue;
        Token part = {TK_WORD, area.at, area.text + start, i - start};
        p = write_name(p, &part);
        Substitution *entry = (Substitution *)a->alloc(sizeof(Substitution));
        if (!entry) return nullptr;
        entry->prefix = area;
        entry->prefix.length = i;
        entry->next = *list;
        entry->index = *list ? (*list)->index + 1 : 0;
        *list = entry;
        start = i + 1;
    }
    return p;
}

static char *write_enum(Arena *a, char *p, Token name, Substitution **list) {
    size_t start = name.length;
    while (start && name.text[start - 1] != '$') --start;
    if (!start) return write_name(p, &name);
    Token area = {TK_WORD, name.at, name.text, start - 1};
    Token part = {TK_WORD, name.at, name.text + start, name.length - start};
    bool nested = area.length != 3 || memcmp(area.text, "std", 3);
    if (nested) *p++ = 'N';
    p = write_prefix(a, p, area, list);
    if (!p) return nullptr;
    p = write_name(p, &part);
    if (nested) *p++ = 'E';
    return p;
}

static char *write_type(Arena *a, char *p, Type *t, Substitution **list, bool qualified, bool reference, bool rvalue = false) {
    // Array cv is inherited from the element. Encode it only after A<N>_
    // and avoid introducing a second qualified-array substitution.
    if (t->kind == ARRAY) qualified = false;
    if (!qualified && t->kind == NULLPTR_TYPE) {
        *p++ = 'D';
        *p++ = 'n';
        return p;
    }
    if (!qualified && t->kind == WCHAR_TYPE) {
        *p++ = 'w';
        return p;
    }
    if (!qualified && (t->kind == CHAR16_TYPE || t->kind == CHAR32_TYPE)) {
        *p++ = 'D';
        *p++ = t->kind == CHAR16_TYPE ? 's' : 'i';
        return p;
    }
    if (!qualified && floating(t)) {
        *p++ = t->kind == FLOAT_TYPE ? 'f' : 'd';
        return p;
    }
    if (!qualified && (t->kind == SCHAR_TYPE || t->kind == SHORT_TYPE)) {
        *p++ = t->kind == SCHAR_TYPE ? 'a' : 's';
        return p;
    }
    if (!qualified && t->kind == USHORT_TYPE) {
        *p++ = 't';
        return p;
    }
    if (!qualified && (t->kind == UINT_TYPE || t->kind == UCHAR_TYPE)) {
        *p++ = t->kind == UINT_TYPE ? 'j' : 'h';
        return p;
    }
    if (!qualified && (t->kind == LLONG_TYPE || t->kind == ULLONG_TYPE)) {
        *p++ = t->kind == LLONG_TYPE ? 'x' : 'y';
        return p;
    }
    if (!qualified && (t->kind == LONG_TYPE || t->kind == ULONG_TYPE || t->kind == VOID_TYPE)) {
        *p++ = t->kind == LONG_TYPE ? 'l' : t->kind == ULONG_TYPE ? 'm' : 'v';
        return p;
    }
    if (!qualified && (t->kind == INT_TYPE || t->kind == CHAR_TYPE || t->kind == BOOL_TYPE)) {
        *p++ = t->kind == INT_TYPE ? 'i' : t->kind == BOOL_TYPE ? 'b' : 'c';
        return p;
    }
    for (Substitution *s = *list; s; s = s->next) {
        if (!s->type || s->qualified != qualified || (qualified && !same_cv(s->type, t)) || s->reference != reference ||
            s->rvalue != rvalue || !same_unqualified(s->type, t))
            continue;
        return write_substitution(p, s->index);
    }
    if (qualified) {
        if (t->is_volatile) *p++ = 'V';
        if (t->read_only) *p++ = 'K';
        p = write_type(a, p, t, list, false, false);
    } else if (t->kind == MEMBER_POINTER) {
        *p++ = 'M';
        p = write_type(a, p, t->member_of, list, false, false);
        if (!p) return nullptr;
        p = write_type(a, p, t->base, list, t->base->read_only || t->base->is_volatile, false);
    } else if (t->kind == POINTER) {
        *p++ = rvalue ? 'O' : reference ? 'R' : 'P';
        p = write_type(a, p, t->base, list, t->base->read_only || t->base->is_volatile, false);
    } else if (t->kind == FUNCTION_TYPE) {
        Symbol *sig = t->signature;
        if (sig->is_volatile) *p++ = 'V';
        if (sig->is_const) *p++ = 'K';
        if (sig->nonthrowing) {
            *p++ = 'D';
            *p++ = 'o';
        }
        *p++ = 'F';
        p = write_type(a, p, sig->type, list, sig->type->read_only || sig->type->is_volatile,
                       sig->returns_reference, sig->returns_rvalue);
        if (!p) return nullptr;
        if (!sig->params && !sig->variadic) *p++ = 'v';
        for (Parameter *param = sig->params; param; param = param->next) {
            p = write_type(a, p, param->type, list, false, param->reference, param->rvalue);
            if (!p) return nullptr;
        }
        if (sig->variadic) *p++ = 'z';
        if (sig->ref_qualifier) *p++ = sig->ref_qualifier;
        *p++ = 'E';
    } else if (t->kind == ARRAY) {
        if (!t->base || !t->base->size) return nullptr;
        *p++ = 'A';
        p = write_decimal(p, t->size / t->base->size);
        *p++ = '_';
        p = write_type(a, p, t->base, list, t->base->read_only || t->base->is_volatile, false);
    } else {
        if (!t->name) return nullptr;
        p = enum_type(t) ? write_enum(a, p, *t->name, list) : write_name(p, t->name);
    }
    if (!p)
        return nullptr;
    Substitution *s = (Substitution *)a->alloc(sizeof(Substitution));
    if (!s)
        return nullptr;
    *s = {t, qualified, reference, rvalue, *list ? (*list)->index + 1 : 0, *list, {}};
    *list = s;
    return p;
}

// Bound nested signature traversal before allocating the output buffer.
static bool type_capacity(Type *t, size_t *cap, int depth) {
    if (depth > 128 || *cap > 16777216) return false;
    *cap += (t->name ? t->name->length : 0) + 24;
    if (enum_type(t)) *cap += t->name->length;
    if (t->kind == MEMBER_POINTER)
        return type_capacity(t->member_of, cap, depth + 1) && type_capacity(t->base, cap, depth + 1);
    if (pointer_like(t)) return type_capacity(t->base, cap, depth + 1);
    if (t->kind == FUNCTION_TYPE) {
        if (!type_capacity(t->signature->type, cap, depth + 1)) return false;
        for (Parameter *p = t->signature->params; p; p = p->next)
            if (!type_capacity(p->type, cap, depth + 1)) return false;
    }
    return true;
}

static char *write_function_name(char *p, Token *name, int arity) {
    if (name->length > 3 && !memcmp(name->text, "@li", 3)) {
        Token suffix = *name;
        suffix.text += 3;
        suffix.length -= 3;
        *p++ = 'l';
        *p++ = 'i';
        return write_name(p, &suffix);
    }
    if (name->length != 3 || name->text[0] != '@') return write_name(p, name);
    const char *code = name->text + 1;
    if (arity == 1) {
        if (!memcmp(code, "pl", 2)) code = "ps";
        else if (!memcmp(code, "mi", 2)) code = "ng";
        else if (!memcmp(code, "ml", 2)) code = "de";
        else if (!memcmp(code, "an", 2)) code = "ad";
    }
    *p++ = code[0];
    *p++ = code[1];
    return p;
}

static bool std_namespace(Token area) {
    return area.length == 3 && !memcmp(area.text, "std", 3);
}

static char *write_namespace(char *p, Token area, unsigned *depth) {
    size_t start = 0;
    for (size_t i = 0; i <= area.length; ++i) {
        if (i < area.length && area.text[i] != '$') continue;
        Token part = {TK_WORD, area.at, area.text + start, i - start};
        p = write_name(p, &part);
        start = i + 1;
        ++*depth;
    }
    return p;
}

// Itanium DC <source-name>+ E names the backing object, including when
// that object is itself a reference to a subobject of another variable.
char *binding_linkage(Arena *a, Token area, Token *parts, int count) {
    size_t cap = 2 * area.length + 16;
    for (int i = 0; i < count; ++i) cap += parts[i].length + 20;
    char *text = (char *)a->alloc(cap);
    if (!text) return nullptr;
    char *p = text;
    *p++ = '_';
    *p++ = 'Z';
    unsigned depth = 0;
    if (std_namespace(area)) {
        *p++ = 'S';
        *p++ = 't';
    } else if (area.length) {
        *p++ = 'N';
        p = write_namespace(p, area, &depth);
    }
    *p++ = 'D';
    *p++ = 'C';
    for (int i = 0; i < count; ++i) p = write_name(p, &parts[i]);
    *p++ = 'E';
    if (depth) *p++ = 'E';
    *p = 0;
    return text;
}

char *linkage_name(Arena *a, Symbol *symbol, bool mangle, bool subobject) {
    Token name = symbol->name;
    // Each namespace component may need its own decimal length prefix.
    size_t cap = name.length + symbol->namespace_name.length + 24;
    Parameter *explicit_params = symbol->owner && !symbol->is_static ? symbol->params->next : symbol->params;
    if (symbol->owner)
        cap += symbol->owner->name->length + 32;
    if (mangle) {
        if (symbol->conversion && !type_capacity(symbol->type, &cap, 0)) return nullptr;
        for (Parameter *p = explicit_params; p; p = p->next)
            if (!type_capacity(p->type, &cap, 0)) return nullptr;
    }
    char *text = (char *)a->alloc(cap);
    if (!text)
        return nullptr;
    if (!mangle) {
        if (symbol->namespace_name.length) name = symbol->spelling;
        memcpy(text, name.text, name.length);
        return text;
    }
    text[0] = '_';
    text[1] = 'Z';
    char *p = text + 2;
    Substitution *list = nullptr;
    if (symbol->owner) {
        *p++ = 'N';
        if (symbol->is_volatile) *p++ = 'V';
        if (symbol->is_const)
            *p++ = 'K';
        if (symbol->ref_qualifier)
            *p++ = symbol->ref_qualifier;
        p = write_name(p, symbol->owner->name);
        if (symbol->conversion) {
            *p++ = 'c';
            *p++ = 'v';
            p = write_type(a, p, symbol->type, &list, false, symbol->returns_reference, symbol->returns_rvalue);
            if (!p) return nullptr;
        } else if (symbol->constructor || symbol->destructor) {
            *p++ = symbol->constructor ? 'C' : 'D';
            *p++ = subobject ? '2' : '1';
            // Distinguish internal template instances from non-template
            // constructors with the same concrete parameter types.
            if (symbol->template_constructor) p = write_name(p, &name);
        } else {
            p = write_function_name(p, &name, symbol->arity);
        }
        *p++ = 'E';
        list = (Substitution *)a->alloc(sizeof(Substitution));
        if (!list)
            return nullptr;
        list->type = symbol->owner;
    } else if (std_namespace(symbol->namespace_name)) {
        *p++ = 'S';
        *p++ = 't';
        p = write_function_name(p, &symbol->spelling, symbol->arity);
    } else if (symbol->namespace_name.length) {
        *p++ = 'N';
        p = write_prefix(a, p, symbol->namespace_name, &list);
        if (!p) return nullptr;
        p = write_function_name(p, &symbol->spelling, symbol->arity);
        *p++ = 'E';
    } else {
        p = write_function_name(p, &name, symbol->arity);
    }
    if (symbol->arity >= 0 && !explicit_params && !symbol->variadic)
        *p++ = 'v';
    for (Parameter *param = explicit_params; param; param = param->next) {
        p = write_type(a, p, param->type, &list, false, param->reference, param->rvalue);
        if (!p)
            return nullptr;
    }
    if (symbol->variadic)
        *p++ = 'z';
    *p = 0;
    return text;
}

// Without virtual bases the complete and base entry points share a body.
// Keep the alias out of overload lookup and function layout until ELF emission.
Symbol *base_entry(Unit *unit, Symbol *symbol) {
    if (symbol->base_variant) return symbol->base_variant;
    Symbol *alias = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
    if (!alias) return nullptr;
    *alias = *symbol;
    alias->link_name = linkage_name(&unit->persistent, symbol, true, true);
    if (!alias->link_name) return nullptr;
    symbol->base_variant = alias;
    return alias;
}
