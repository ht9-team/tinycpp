#include "tcpp.h"
#include <string.h>
#include "tcppfloat.h"

static bool same(Token a, Token b) {
    return a.length == b.length && !memcmp(a.text, b.text, a.length);
}

static bool matches(Token a, const char *text) {
    return a.length == strlen(text) && !memcmp(a.text, text, a.length);
}

static const int prototype_scope = -2;

struct Local {
    Token name;
    Type *type;
    int slot, scope;
    Local *next;
    bool reference, barrier, structured, structured_reference, rvalue, indirect;
    Symbol *linkage; // block function declaration or local static storage
    int64_t *constant_value;
    ConstantObject *constant_object;
    ConstantAddress *constant_address;
    Field *bits;
};

// Keep immutable scope snapshots until all forward branches are resolved.
struct JumpSite {
    Token name;
    Local *locals;
    Node *cleanups, *statement;
    JumpSite *next;
};

struct Alias {
    Token name;
    Type *type;
    Alias *next;
    bool reference, rvalue;
    Symbol *function;
    int scope;
};

// An opaque declaration is already a complete type, even before the
// single definition that introduces its enumerators.
struct Enumerator;
struct EnumTag {
    Token name;
    Type type;
    bool defined;
    EnumTag *next;
    Type *owner;
    int access;
    Enumerator *items, *stop;
};

struct MemberAlias {
    Type *owner;
    Alias info;
    int access;
    bool nested_class, enum_tag;
    MemberAlias *next;
};

// An introduced member keeps its original field offset or function symbol.
// Access at the use site belongs to the class containing the using-declaration.
struct MemberUsing {
    Type *owner, *declaring;
    Token name;
    int access;
    Field *field;
    Symbol *functions;
    MemberUsing *next, *overload;
};

struct Enumerator {
    Token name;
    int64_t value;
    Enumerator *next;
    Type *type;
    Symbol *address;
    bool reference;
};

struct ConstantCell {
    int slot;
    int64_t value;
    ConstantCell *next;
    ConstantCell *target;
    bool immutable;
    Symbol *callback;
    Field *key; // overlapping bit-fields and union members need more than an offset
    ConstantObject *array; // for an array cursor, value is an element index
};

static int64_t bit_value(Field *bits, int64_t value) {
    if (!bits || !bits->bit_width || bits->bit_width == 64) return value;
    if (bits->type->kind == BOOL_TYPE) return value != 0;
    uint64_t top = (uint64_t)1 << (bits->bit_width - 1);
    uint64_t mask = (top << 1) - 1;
    uint64_t raw = (uint64_t)value & mask;
    if (signed_bits(bits->type) && (raw & top)) raw |= ~mask;
    return (int64_t)raw;
}

static void write_bits(unsigned char *bytes, Field *field, int64_t value) {
    uint64_t raw = (uint64_t)value << field->bit_shift;
    int end = field->bit_shift + field->bit_width;
    for (int i = 0; i * 8 < end; ++i) {
        int mask = end - i * 8 >= 8 ? 255 : (1 << (end - i * 8)) - 1;
        if (!i) mask &= 255 << field->bit_shift;
        bytes[i] = (unsigned char)((bytes[i] & ~mask) | ((raw >> (8 * i)) & mask));
    }
}

// The generated name belongs to the storage subobject alone. Lookup
// exposes its public variants in the enclosing class, at one offset.
static bool anonymous_union(Field *field) {
    return union_type(field->type) && field->type->info->anonymous;
}

static Field *variant_named(Field *field, Token name) {
    if (!anonymous_union(field)) return nullptr;
    for (Field *v = field->type->fields; v; v = v->next) {
        if (same(v->name, name)) return v;
        Field *nested = variant_named(v, name);
        if (nested) return nested;
    }
    return nullptr;
}

// A default member initializer can borrow its aggregate for the duration
// of one immediate lambda call. The borrow never becomes a stored address.
struct ConstantReceiver {
    Node *source;
    ConstantObject *value;
    Arena *storage;
    int boundary, capture_offset;
};

static bool scalar_array(Type *type);

static Type *record_element(Type *type) {
    if (type->kind != ARRAY) return nullptr;
    while (type->kind == ARRAY) {
        if (type->extent <= 0) return nullptr;
        type = type->base;
    }
    return type->kind == RECORD ? type : nullptr;
}

struct ConstantObject {
    ConstantCell *fields;
    ConstantObject *elements;
    int count;
    bool constructing, live_closure, expired;
    bool writable; // private aggregate storage created by this evaluation
    bool address_only; // static storage need not have a constant value
    ConstantObject *next_temporary; // frame-local list of temporary backing arrays
    ConstantObject *array_root; // a subarray shares the complete object's lifetime
    Type *array_type;
    int row_offset; // absolute byte offset of this row in the complete object
    ObjectImage *literal_storage; // rodata can grow after the expression is parsed
    Symbol *array_symbol; // origin of static data relocations
    Arena *array_owner; // transient backing storage must outlive any returned iterator
    ConstantReceiver *enclosing;

    ConstantObject *root_array() { return array_root ? array_root : this; }

    void subobject_of(ConstantObject *parent, int offset) {
        if (offset < 0 || !parent->root_array()->array_symbol) return;
        array_root = parent->root_array();
        row_offset = parent->row_offset + offset;
    }

    bool store(Arena *storage, int offset, int64_t value, Field *bits = nullptr) {
        ConstantCell *field = (ConstantCell *)storage->alloc(sizeof(ConstantCell));
        if (!field) return false;
        *field = {offset, bit_value(bits, value), fields, nullptr, true, nullptr, bits, nullptr};
        fields = field;
        return true;
    }

    // Only link-time addresses can survive a copy out of an evaluator
    // frame. Rebuild a row view in the destination arena when needed.
    bool store_position(Arena *storage, int offset, ConstantObject *range, int64_t index) {
        if (!range) return store(storage, offset, 0);
        ConstantObject *root = range->root_array();
        if (!root->array_symbol || root->expired || index < 0 || index > range->count) return false;
        if (!store(storage, offset, index)) return false;
        if (range != root) {
            ConstantObject *view = (ConstantObject *)storage->alloc(sizeof(ConstantObject));
            if (!view) return false;
            view->array_root = root;
            view->array_type = range->array_type;
            view->row_offset = range->row_offset;
            view->count = range->count;
            range = view;
        }
        fields->array = range;
        return true;
    }

    bool copy_cell(Arena *storage, int offset, ConstantCell *source) {
        if (source->target) return false;
        if (source->array)
            return !source->key && store_position(storage, offset, source->array, source->value);
        if (!store(storage, offset, source->value, source->key)) return false;
        fields->callback = source->callback;
        return true;
    }

    // Copy values into the caller's arena. A returned subobject must not
    // keep any cell allocated in a callee's transient frame.
    bool append(Arena *storage, int offset, ConstantObject *part) {
        if (!part || part->elements || part->constructing || part->enclosing) return false;
        for (ConstantCell *c = part->fields; c; c = c->next)
            if (!copy_cell(storage, offset + c->slot, c)) return false;
        return true;
    }

    bool selected(int offset, Field *member) {
        for (ConstantCell *cell = fields; cell; cell = cell->next) {
            if (cell->slot == offset && cell->key == member) return true;
        }
        return false;
    }

    bool write_data(unsigned char *bytes, Type *type, int offset) {
        if (type->kind == ARRAY) {
            Type *element = record_element(type);
            if (!element || !element->size || type->size / element->size > 4096) return false;
            for (int i = 0; i < type->size; i += element->size)
                if (!write_data(bytes, element, offset + i)) return false;
            return true;
        }
        bool found = !union_type(type) || !type->fields;
        for (Field *f = type->fields; f; f = f->next) {
            int pos = offset + f->offset;
            if (union_type(type)) {
                // A class variant can share offset zero with its first
                // field. Select the declared variant, not the first cell.
                ConstantCell *active = fields;
                while (active && (active->slot != pos || !active->key ||
                       (active->key != f && variant_named(f, active->key->name) != active->key)))
                    active = active->next;
                if (!active) continue;
                if (found) return false;
                found = true;
            }
            if (f->type->kind == RECORD || (!union_type(type) && record_element(f->type))) {
                if (!write_data(bytes, f->type, pos)) return false;
                continue;
            }
            if (scalar_array(f->type) && !union_type(type)) {
                Type *element = f->type;
                while (element->kind == ARRAY) element = element->base;
                // Cells for array elements already carry their absolute
                // destination offset. The zero-filled section covers holes.
                for (ConstantCell *c = fields; c; c = c->next) {
                    if (c->slot < pos || c->slot >= pos + f->type->size) continue;
                    if (c->array || c->target || c->key || (c->slot - pos) % element->size) return false;
                    for (int i = 0; i < element->size; ++i)
                        bytes[c->slot + i] = (unsigned char)((uint64_t)c->value >> (8 * i));
                }
                continue;
            }
            // A method is emitted alongside relocations, not as a scalar.
            if (method_pointer(f->type)) continue;
            if (f->type->kind >= VOID_TYPE && f->type->kind != POINTER) return false;
            ConstantCell *c = fields;
            while (c && (c->slot != pos || c->key != (f->bit_width || union_type(type) ? f : nullptr))) c = c->next;
            if (!c) continue;
            if (f->bit_width) {
                write_bits(bytes + pos, f, c->value);
                continue;
            }
            if (c->array) {
                if (f->type->kind != POINTER) return false;
                continue; // serialized as a relocation after copying scalar bytes
            }
            if (f->type->kind == POINTER && c->value) return false;
            for (int i = 0; i < f->type->size; ++i)
                bytes[pos + i] = (unsigned char)((uint64_t)c->value >> (8 * i));
        }
        return found;
    }
};

static bool abstract_object(Type *type) {
    while (type->kind == ARRAY) type = type->base;
    if (!type->info) return false;
    for (DispatchTable *t = &type->info->primary; t; t = t->next)
        for (VirtualSlot *v = t->slots; v; v = v->next)
            if (v->method->pure) return true;
    return false;
}

static bool scalar_pointer(Type *type) {
    return type->kind == POINTER && type->base->kind < VOID_TYPE;
}

static bool object_pointer(Type *type) {
    return scalar_pointer(type) || (type->kind == POINTER && type->base->kind == RECORD &&
                                    !union_type(type->base));
}

static bool pointer_table(Type *type) {
    return type->kind == ARRAY && type->extent > 0 && scalar_pointer(type->base);
}

static bool scalar_array(Type *type) {
    if (type->kind != ARRAY) return false;
    while (type->kind == ARRAY) {
        if (type->extent <= 0) return false;
        type = type->base;
    }
    return type->kind < VOID_TYPE;
}

static bool integer_record(Type *type, int depth = 0) {
    if (!type || type->kind != RECORD || !type->size || has_vptr(type) || depth > 64) return false;
    for (Field *f = type->fields; f; f = f->next) {
        // An inactive array has no elements to evaluate or serialize.
        Type *part = f->type;
        if (scalar_array(part) || (!union_type(type) && method_pointer(part))) continue;
        if (!union_type(type) && record_element(part)) {
            if (!integer_record(record_element(part), depth + 1)) return false;
            continue;
        }
        if (union_type(type)) while (part->kind == ARRAY) part = part->base;
        if (part->kind >= VOID_TYPE && (part->kind != POINTER || f->reference) &&
            (part != f->type || !integer_record(part, depth + 1))) return false;
    }
    return true;
}

static ConstantObject *constant_record(Arena *storage, Node *init, int slot, Symbol *destination = nullptr);
static bool initializer_list_type(Type *type);
static bool has_defaults(Type *t, bool storage = true);
static bool same_unqualified_type(Type *a, Type *b);
static int64_t narrowed(Type *type, int64_t value);
static bool evaluate(Node *n, int64_t *result);
static bool constant(Node *n, int32_t *result);
static bool list_integer(Type *target, Node *value);
static bool wide_character(Type *type) {
    return type->kind == WCHAR_TYPE || type->kind == CHAR16_TYPE || type->kind == CHAR32_TYPE;
}

static bool character_type(Type *type) { return type->kind == CHAR_TYPE || wide_character(type); }

static int64_t read_unit(Type *type, const unsigned char *data) {
    unsigned int value = 0;
    for (int j = 0; j < type->size; ++j) value |= (unsigned int)data[j] << (8 * j);
    return narrowed(type, value);
}

struct Operator {
    char text[4];
    Kind kind;
    int precedence;
};

static const Operator operators[] = {
    {",", SEQUENCE, 0}, {"<<=", SHL, 1}, {">>=", SHR, 1},
    {"=", ASSIGN, 1}, {"+=", ADD, 1}, {"-=", SUB, 1}, {"*=", MUL, 1},
    {"&=", BAND, 1}, {"|=", BOR, 1}, {"^=", BXOR, 1},
    {"/=", DIVIDE, 1}, {"%=", MOD, 1}, {"?", CHOOSE, 2},
    {"||", LOR, 3}, {"&&", LAND, 4}, {"|", BOR, 5}, {"^", BXOR, 6},
    {"&", BAND, 7}, {"==", EQ, 8}, {"!=", NE, 8},
    {"<", LT, 9}, {"<=", LE, 9}, {">", GT, 9}, {">=", GE, 9},
    {"<<", SHL, 10}, {">>", SHR, 10}, {"+", ADD, 11}, {"-", SUB, 11},
    {"*", MUL, 12}, {"/", DIVIDE, 12}, {"%", MOD, 12},
    {".*", MEMBER, 13}, {"->*", MEMBER, 13}
};

struct Keyword {
    char text[20];
};

static const Keyword reserved[] = {
    {"char16_t"}, {"char32_t"}, {"wchar_t"},
    {"typeid"}, {"dynamic_cast"}, {"reinterpret_cast"}, {"const_cast"}, {"mutable"}, {"try"}, {"catch"}, {"throw"}, {"alignas"}, {"alignof"},
    {"int"}, {"return"}, {"if"}, {"else"}, {"while"}, {"for"}, {"break"}, {"continue"},
    {"extern"}, {"void"}, {"true"}, {"false"}, {"class"}, {"struct"}, {"union"}, {"switch"}, {"do"},
    {"goto"}, {"case"}, {"default"}, {"char"}, {"long"}, {"short"}, {"signed"}, {"unsigned"}, {"const"}, {"volatile"},
    {"virtual"}, {"decltype"}, {"noexcept"}, {"inline"}, {"auto"}, {"constexpr"}, {"static_cast"}, {"bool"}, {"static_assert"}, {"static"}, {"double"}, {"float"}, {"enum"}, {"sizeof"}, {"nullptr"}
};

struct PendingDefault {
    Lexer cursor;
    Token first;
    size_t end;
    Field *field;
    PendingDefault *next;
    bool dependent;
};

struct PendingBody {
    Lexer lexer;
    Token first;
    Symbol *symbol;
    PendingBody *next;
    Token pack_argument;
};

struct ScopeName {
    Token area, spelling, qualified;
    ScopeName *next;
    bool is_namespace;
    ScopeName *imported; // canonical target of a using-declarator or namespace alias
    Alias *binding; // namespace type alias, visible in its declaration environment
    Symbol *function; // block-scope enum declarations shadow outer names
    int scope;
};

struct Import {
    ScopeName *target;
    Import *next;
    bool directive;
};

// Nonconstant defaults must be evaluated at each use, with names from
// the declaration and storage from the caller's frame.
struct DefaultExpression {
    Lexer cursor;
    Token first, area, instance;
    size_t end;
    Alias *aliases;
    Enumerator *enumerators;
    ScopeName *names;
    Import *imports;
    Generic *generics, *lexical, *instantiating;
    Type *owner;
    Symbol *callback;
};

struct QualifiedRecord {
    Type *view;
    QualifiedRecord *next;
};

struct ResultPattern {
    Token first, key;
    Lexer cursor;
    size_t end;
};

// Bind only a direct noexcept(B) at the outermost function type.
struct ExceptionPattern {
    Token parameter;
    bool matched;
    Generic *model;
    ResultPattern *deferred;
};

struct Pattern {
    bool dependent, reference, pointer, read_only, second, forwarding, expansion, has_default;
    bool nested_pack, deduce_head, skip_head, array_bound, exception_bound;
    bool callback_pack, callback_noexcept, type_pair;
    bool callback_const, callback_volatile, callback_variadic, is_volatile;
    char callback_ref;
    ResultPattern *condition;
    Type *fixed;
    Token name;
    Pattern *next;
    Generic *wrapper;
    Type *member_class;
    int class_parameter; // 1 or 2 for a dependent C in V C::*
};

struct PackItem {
    Type *type;
    bool reference, rvalue;
    int64_t value;
    Symbol *address;
    Token type_name, argument;
    PackItem *next;
    Generic *model;
};

// Preserve the primary arguments independently of whichever class
// partial specialization supplied the fields and methods.
struct ClassArguments {
    Token key;
    Type *first;
    bool reference, rvalue, values;
    PackItem *items;
    ClassArguments *next;
    Token primary;
    Generic *source;
    bool has_pack;
    Type *pending_type;
    Type *value_type;
    int64_t value;
    Symbol *address;
    bool value_ref;
    Type *second;
    bool second_ref, second_rv;
    PackItem *extra;
    Type *primary_instance;
};

struct Generic;
struct TemplateDefault {
    Lexer cursor;
    const char *end;
    Generic *declaration;
};

// Additional fixed type parameters are positional. A merged default
// retains the original names, independently of later redeclarations.
struct TypeParameter {
    Token name;
    TemplateDefault *fallback;
    TypeParameter *next;
};

// Only persistent types and values may outlive a call site's function arena.
struct FunctionBinding {
    Token unique;
    Type *type, *second, *value_type;
    bool ref, rv, second_ref, second_rv;
    PackItem *items;
    int count;
    int64_t value;
    Symbol *address;
    FunctionBinding *next;
    bool value_ref;
};

struct Guide {
    Lexer cursor;
    Generic *written;
    Guide *next;
    bool direct_only;
    Token inner;
    bool pack;
};

struct ClassInit {
    Node *args;
    bool copy, braces, default_init;
};

struct Generic {
    Token name, parameter, second, first, area;
    // For <class T, int N, class U>, second names N. The existing
    // second type binding remains available for U.
    Token trailing_type;
    Token pack, pack_argument, exception_parameter, callback_parameter;
    bool first_pack, model_pack, literal_template, operator_template, conversion_template;
    bool extent, function, value_parameter, automatic_value, forward;
    bool variable, dependent_value, dependent_pointer, dependent_member, alias_template;
    Type *value_type;
    TemplateDefault *first_default, *second_default;
    TypeParameter *extra_types;
    Generic *class_members;
    bool class_data, class_callback;
    Generic *equal_types, *nonempty, *value_tail;
    // Qualifier masks are const=1, volatile=2. A pointer pattern fixes
    // all outer cv bits, while a cv pattern leaves any other bits in T.
    Generic *pointer_cases[4];
    Generic *cv_cases[4];
    Generic *lvalue_case, *rvalue_case;
    Lexer after_pattern, member_body;
    size_t name_end;
    Pattern *parameters;
    Pattern result;
    ResultPattern *result_pattern;
    bool placeholder_result, constant_function;
    bool constructor, direct_only, constructor_guide, ellipsis;
    Type *owner;
    int access;
    bool is_static, is_const, is_volatile;
    char ref_qualifier;
    FunctionBinding *pending_calls;
    Alias *captured;
    Enumerator *captured_values;
    Lexer cursor;
    Generic *next;
    Generic *overload, *enclosing, *imported_type;
    PackItem *enclosing_items;
    int enclosing_count;
    Generic *value_cases, *type_cases, *next_case;
    Type *case_type;
    bool case_reference, case_rvalue, case_first;
    Generic *deduced_cases, *single_value, *address_cases;
    Generic *bounded_cases;
    Token inner_bound; // N in an indexed partial specialization F<I, Box<T, N>>
    Type *inner_bound_type;
    bool wrapper_const;
    Generic *nested_cases, *left_pack, *right_pack, *signature_cases, *applied_case;
    int auto_pointers;
    Token wrapper;
    Type *array_element, *exception_type;
    Token value_alias, alias_pattern;
    Lexer alias_cursor;
    int64_t case_value;
    bool replaced, exact_value, outside, value_reference, auto_const;
    Guide *guides;

    bool two_values() { return value_tail && second.length; }
    bool has_other_type() { return extent ? trailing_type.length != 0 : second.length && !value_tail; }
    Token other_type() {
        if (extent) return trailing_type;
        return second;
    }
};

// Candidate signatures are transient. Only the winning binding can cause
// a definition or an undefined reference to appear in the object file.
struct CallCandidate {
    Generic *source;
    FunctionBinding binding;
    Symbol *signature;
    CallCandidate *next;
    Guide *guide;
    Symbol *ordinary;
};

struct LambdaParameter {
    Token name;
    Type *type;
    bool reference, read_only, rvalue, expansion;
    LambdaParameter *next;
};

// Creation expressions belong to the enclosing function arena. Keep them
// separate from the persistent closure layout and callable specializations.
struct CaptureInit {
    Field *field;
    Node *value;
    CaptureInit *next;
};

struct Closure {
    Token name, suffix, area;
    Import *imports;
    Token pack_type, pack_argument;
    PackItem *pack, *expanding;
    Enumerator *enumerators;
    int pack_size;
    Lexer cursor;
    Type *type, *context;
    Field *object;
    Alias *aliases;
    Local *statics, *constants;
    LambdaParameter *params;
    bool mutable_body, generic, captureless, variadic, explicit_constexpr;
    Symbol *method;
    Closure *next, *parent;
};

struct Instantiation {
    Type *result;
    bool reference, rvalue, external;
};

struct ExplicitClass {
    Type *type;
    ExplicitClass *next;
};

struct ConversionChoice {
    Symbol *method;
    Generic *source;
    FunctionBinding *binding;
    int object_rank, tail_rank;
    bool ambiguous;
};

struct Parser {
    Lexer lexer;
    Lexer *lookahead_start;
    Token tok;
    TCPPState *state;
    Unit *unit;
    Arena temporary;
    Function fn;
    Local *locals, *enclosing_locals;
    Alias *aliases;
    Enumerator *enumerators;
    int scope, loops, depth, static_index, local_index;
    PendingBody *pending;
    Type *class_scope, *signature_object, *checking_defaults;
    bool unevaluated;
    Closure *active_lambda;
    bool implicit_constexpr, constructor_handler, defer_method;
    Symbol *initializing_record;
    Node *cleanups, *loop_base, *break_base;
    Node *current_switch, *member_receiver;
    Local *switch_locals;
    JumpSite *branches, *labels;
    Token area, instance_name;
    ScopeName *names;
    Import *imports;
    Generic *generics, *instantiating, *lexical;
    ExplicitClass *explicit_classes;
    EnumTag *enum_tags;
    Token pack_type, pack_argument;
    PackItem *pack, *expanding, *expanding_outer;
    int pack_size;
    int template_depth;
    bool discarded, declaration_only, preprocessor, global_expression, unnamed_scope;

    bool combine(Token *out, Token prefix, Token suffix);
    bool qualify(bool enum_member = false);
    bool namespace_body();
    bool expose_unnamed(Token child);
    bool using_list();
    Generic *generic(Token name, bool function = false);
    bool generic_definition(Type *owner = nullptr, int access = 0);
    bool function_specialization();
    Generic *member_template(Type *owner, Token name);
    Generic *member_type_template(Type *owner, Token name);
    MemberAlias *visible_member_alias(Token name);
    bool valid_member_type(Type *owner, Token name);
    Node *member_template_call(Generic *g, Node *object, int index = -1);
    bool member_instance(Generic *g);
    Node *sequence_receiver(Node *object, Node *result);
    Node *sequence_before(Node *before, Node *result);
    bool save_default(TemplateDefault **out, Generic *g);
    bool type_parameters(Generic *g);
    bool trailing_defaults(Generic *g);
    bool bind_types(Generic *g, PackItem *types);
    bool class_member_definition(Generic *head, Generic *primary);
    bool attach_member(Generic *head, ClassArguments *args);
    bool value_parameter_type(Generic *g, Token *name);
    Type *substituted_value_type(Generic *g, Type *first, bool reference);
    bool check_deduced_value(Generic *g, Type *first, bool ref, Type *actual);
    bool value_key(Token *key, int64_t value, Symbol *address, bool reference = false);
    Type *default_argument(TemplateDefault *source, Type *first, bool first_ref, bool first_rv,
                           bool *ref, bool *rv, int64_t *value = nullptr, Symbol **address = nullptr,
                           Type *first_value = nullptr, int64_t number = 0, Symbol *target = nullptr, bool target_ref = false,
                           PackItem *prior_types = nullptr);
    bool array_redeclaration(Generic *owner, Generic *head, Type *element);
    bool save_result(Generic *g);
    bool fixed_type_case(Generic *prior, Generic *g, bool first);
    bool function_template(Generic *g);
    bool template_parameters(Generic *g);
    bool fixed_callback(Generic *g, Pattern *p);
    bool template_callback(Generic *g, Pattern *p);
    bool match_exception(Token parameter);
    Type *packed_signature(Pattern *pattern, FunctionBinding *args);
    bool written_guide(Generic *primary, Generic *model, bool direct);
    Generic *class_placeholder(bool *read_only);
    Type *deduce_class(Generic *g, ClassInit *init, Token *name);
    Type *copy_candidate(Generic *g, Type *type, bool *ambiguous);
    Type *guide_result(Generic *g, CallCandidate *choice);
    Node *init_class(Node *object, ClassInit *init);
    Node *constructor_args(Symbol *ctor, Node *object, bool copy, bool base, Node *raw, bool braces, bool parens);
    bool merge_template(Generic *g, Generic *prior);
    bool prepare_function(Parser &child, Generic *g, FunctionBinding *args);
    bool valid_result(Generic *g, FunctionBinding *args);
    Symbol *substitute_function(Generic *g, FunctionBinding *args, bool declare);
    Symbol *materialize_function(Generic *g, FunctionBinding *args, Instantiation *request = nullptr);
    bool nested_pattern(Generic *g, Pattern *p);
    bool template_pack_head(Generic *g);
    bool nested_specialization(Generic *prior, Generic *g);
    bool bounded_specialization(Generic *prior, Generic *g);
    bool signature_pattern(Generic *g, bool named);
    bool signature_specialization(Generic *prior, Generic *g);
    bool signature_pack(Symbol *signature, PackItem **items, int *count, bool bound);
    Generic *pack_container(Generic *g);
    ClassArguments *pack_arguments(Type *type, bool reference);
    ClassArguments *applied_argument(PackItem *item);
    bool applied_pack(PackItem *items, FunctionBinding *args);
    bool template_condition(Generic *g, Lexer start);
    bool template_constant(Generic *g);
    bool explicit_instantiation(bool external);
    PackItem *second_value(Generic *g, bool omitted, Type *first, int64_t number, Symbol *target, bool target_ref);
    bool bind_second_value(Generic *g, PackItem *item);
    bool explicit_arguments(Generic *g, FunctionBinding *args);
    bool deduce_call(Generic *g, FunctionBinding *args, Node *raw, Parameter *declared, bool taking_address,
                     Symbol *address_type = nullptr);
    bool candidate_signature(CallCandidate *choice);
    bool function_pattern_key(Generic *g, Token *key);
    Node *template_call(Generic *g, Instantiation *request = nullptr, Node *object = nullptr,
                        int index = -1, Node *argument = nullptr, Token *spelling = nullptr,
                        Type *expected = nullptr, Type *qualifier = nullptr);
    bool address_match(CallCandidate *entry, Type *signature);
    Node *template_address(CallCandidate *pending_choices, Symbol *ordinary, Type *expected, Type *qualifier);
    Node *function_address(Symbol *sym, Type *qualifier = nullptr, MemberUsing *via = nullptr);
    bool arguments(Node **out, const char *end, Symbol *sym = nullptr, Parameter *hint = nullptr,
                   bool *expanded = nullptr, Type *element = nullptr);
    bool pack_name(Token name);
    Closure *outer_pack(Token name);
    PackItem **read_pack(Generic *g, Type *first, bool ref, PackItem **tail, int *count);
    bool pack_key(Generic *g, PackItem *items, Token *unique);
    bool bind_pack(Generic *g, PackItem *items, int count);
    Node *fold(bool *found);
    Node *apply_operator(const Operator *op, Node *lhs, Node *rhs);
    Type *template_value(Generic *g, Type *first, bool reference, int64_t *value, Symbol **address, bool *by_ref = nullptr);
    bool capture(Closure *closure, Token name, bool reference, bool automatic, Node *init = nullptr);
    Node *lexical_object();
    bool capture_object(Closure *closure, bool copy);
    Node *lambda();
    Symbol *lambda_method(Closure *closure, Node *raw);
    Node *lambda_call(Closure *closure, Node *object);
    Closure *lambda_type(Type *type);
    Node *lambda_pointer(Node *input, Closure *closure, Type *target);
    Symbol *choose_overload(Symbol *head, Node *object, Node *raw, bool converting);
    Node *mixed_call(Symbol *head, Node *object);
    Node *finish_call(Symbol *sym, Node *object, Node *raw, bool braces = false, bool converting = false, bool selected = false, MemberUsing *via = nullptr, Node *callee = nullptr);
    Node *indirect_call(Node *callee);
    Node *construct(Symbol *ctor, Node *object, bool copy, bool base = false, Node *input = nullptr);
    bool literal_name(Token *name, Token suffix);
    Symbol *operator_lookup(Token name, Generic **model = nullptr);
    Node *literal_call(Token suffix, Node *arg);
    Node *number_literal(Node *arg);
    Node *store_string(Token first, ObjectImage *data, Type *element);
    Node *function_use(Symbol *sym, Type *expected = nullptr);
    bool operator_name(Token *name, bool importing = false);
    bool free_operator_name(Token *name);
    bool operator_shape(Token name, int count);
    bool operator_pattern(Generic *g);
    bool operator_parameters(Token name, Type *owner, Parameter *params, int arity,
                             bool variadic, bool defaults, bool c_linkage, bool is_static);
    Node *operator_call(const char *code, Node *lhs, Node *rhs = nullptr, bool assign = false);
    Node *increment_method(Node *object, int delta, bool post);
    bool type_key(Type *type, Token *key);
    Type *instantiate(Generic *g, Generic *definition = nullptr,
                      bool *reference = nullptr, bool *rvalue = nullptr, Type *deduced = nullptr, FunctionBinding *binding = nullptr);
    Node *list_literal(Type *list = nullptr, bool deferred = false);
    Node *list_values(Type *list, Node *values, bool deferred);
    Node *store_list(Node *literal, Symbol *storage, int offset);

    bool fail(const char *msg) {
        if (!state->error.message)
            state->error = {tok.at, msg};
        return false;
    }

    Node *bad(const char *msg) {
        fail(msg);
        return nullptr;
    }

    // Keep a using-directive tied to its namespace so a later reopening
    // can add visible members. Explicit imports already name one entity.
    ScopeName *imported_name(Token name, bool *directive = nullptr) {
        ScopeName *found = nullptr;
        for (Import *u = imports; u; u = u->next) {
            if (!u->directive) {
                if (same(u->target->spelling, name)) return u->target;
                continue;
            }
            for (ScopeName *s = names; s; s = s->next) {
                if (!same(s->area, u->target->qualified) || !same(s->spelling, name)) continue;
                ScopeName *target = s->imported ? s->imported : s;
                if (found && found != target) {
                    fail("ambiguous namespace import");
                    return nullptr;
                }
                found = target;
                break;
            }
        }
        if (directive) *directive = found != nullptr;
        return found;
    }

    void next() {
        if (lookahead_start) *lookahead_start = lexer;
        if (state->error.message || !next_token(&lexer, &tok, &state->error)) {
            tok.kind = TK_END;
            return;
        }
        if (tok.kind != TK_WORD)
            return;
        if (expanding_outer && same(tok, instantiating->enclosing->pack)) {
            tok = expanding_outer->type_name;
            return;
        }
        if (expanding) {
            if (same(tok, pack_type)) {
                tok = expanding->type_name;
                return;
            }
            if (same(tok, pack_argument)) {
                tok = expanding->argument;
                return;
            }
        }
        if (fn.symbol) {
            for (ScopeName *s = names; s; s = s->next) {
                if (!same(s->spelling, tok)) continue;
                if (!s->function) {
                    if (area.length && same(s->area, area)) break;
                    continue;
                }
                tok = s->qualified;
                break;
            }
        }
        if (area.length) {
            // Prefer the innermost enclosing namespace, irrespective of
            // the order in which the different namespaces were reopened.
            ScopeName *nearest = nullptr;
            for (ScopeName *s = names; s; s = s->next) {
                size_t len = s->area.length;
                if (!len || len > area.length || (nearest && len <= nearest->area.length) ||
                    (len != area.length && area.text[len] != '$') || !same(s->spelling, tok)) continue;
                if (memcmp(area.text, s->area.text, len)) continue;
                // A template replays the alias chain captured at definition.
                // A later alias in a reopened namespace must not hide an
                // outer type that was visible when the template was parsed.
                ScopeName *target = s->imported ? s->imported : s;
                if (target->binding) {
                    Alias *visible = aliases;
                    while (visible && visible != target->binding) visible = visible->next;
                    if (!visible) continue;
                }
                nearest = s;
            }
            if (nearest) tok = nearest->imported ? nearest->imported->qualified : nearest->qualified;
        }
        // At global scope an alias has no enclosing namespace prefix.
        for (ScopeName *s = names; s; s = s->next) {
            if (s->is_namespace && s->imported && !s->area.length && same(s->spelling, tok)) {
                Lexer ahead = lexer;
                Token sep;
                if (next_token(&ahead, &sep, &state->error) && matches(sep, "::"))
                    tok = s->imported->qualified;
                break;
            }
        }
        // Commit each :: only when its right-hand side names a known
        // declaration. Leave class/member qualification for base_type.
        for (;;) {
            ScopeName *part = nullptr;
            for (ScopeName *s = names; s; s = s->next) {
                if (!same(s->area, tok)) continue;
                Lexer ahead = lexer;
                Token sep, name;
                if (!next_token(&ahead, &sep, &state->error) || !matches(sep, "::") ||
                    !next_token(&ahead, &name, &state->error)) break;
                if (!same(s->spelling, name)) continue;
                tok = s->imported ? s->imported->qualified : s->qualified;
                lexer = ahead;
                part = s;
                break;
            }
            if (!part || !part->is_namespace) break;
        }
        ScopeName *imported = imports ? imported_name(tok) : nullptr;
        if (imported) tok = imported->qualified;
        if (instantiating && same(tok, instantiating->name) &&
            (!instantiating->function || lexer.offset == instantiating->name_end)) {
            if (lexer.offset != instantiating->name_end) {
                // A template-id names a possibly different specialization.
                Lexer look = lexer;
                Token marker;
                if (next_token(&look, &marker, &state->error) && matches(marker, "<")) return;
            } else if (instantiating->after_pattern.offset) lexer = instantiating->after_pattern;
            tok = instance_name;
        }
    }

    bool is(const char *s) const { return matches(tok, s); }

    bool take(const char *s) {
        if (state->error.message || !is(s))
            return false;
        next();
        return true;
    }

    bool expect(const char *s, const char *msg) { return take(s) || fail(msg); }
    bool semi() { return expect(";", "expected ';'"); }
    bool close() { return expect(")", "expected ')'"); }

    bool identifier() const {
        if (tok.kind != TK_WORD)
            return false;
        for (size_t i = 0; i < sizeof(reserved) / sizeof(*reserved); ++i)
            if (is(reserved[i].text))
                return false;
        return true;
    }

    Node *node(Kind kind, Node *left = nullptr, Node *right = nullptr) {
        if (state->error.message)
            return nullptr;
        Node *n = (Node *)temporary.alloc(sizeof(Node));
        if (!n)
            return bad("out of memory");
        n->kind = kind;
        if (kind == CALL || kind == RAISE || kind == PROTECTED_BLOCK) n->unwind = cleanups;
        n->type = &int_type;
        n->left = left;
        n->right = right;
        if (left && (kind == PREINC || kind == COMPOUND || kind == ASSIGN)) {
            n->bits = left->bits;
            n->mixed_bits = left->mixed_bits;
        }
        if (kind == SEQUENCE && right) {
            n->bits = right->bits;
            n->mixed_bits = right->mixed_bits;
        }
        n->height = left ? left->height : 0;
        if (right && right->height > n->height)
            n->height = right->height;
        if (++n->height > 256)
            return bad("expression or statement too deep");
        return n;
    }

    Symbol *lookup(Token name, Type *owner = nullptr) {
        if (!owner)
            for (Symbol *s = unit->bindings; s; s = s->next)
                if (same(name, s->name)) return s;
        for (Symbol *s = unit->symbols; s; s = s->next)
            if ((!owner ? !s->owner : s->owner && s->owner->name == owner->name) &&
                same(name, s->name))
                return s;
        return nullptr;
    }

    bool add_local(Token name, Type *type, bool parameter = false, int existing = 0, int alignment = 0,
                   Symbol *linkage = nullptr) {
        if (alignment && alignment < type->align) return fail("alignment weaker than natural alignment");
        for (Local *l = locals; l && l->scope == scope; l = l->next)
            if (name.length && same(l->name, name))
                return fail("duplicate local declaration");
        if (!type->size || (!existing && !linkage && type->size > 16777216 - fn.frame))
            return fail("invalid size or excessive stack frame");
        if (parameter && aggregate_abi(type))
            fn.frame = align_to(fn.frame, type->align > 8 ? type->align : 8) + align_to(type->size, 8);
        else if (!existing && !linkage)
            fn.frame = align_to(fn.frame + type->size, alignment ? alignment : type->align);
        Local *l = (Local *)temporary.alloc(sizeof(Local));
        if (!l)
            return fail("out of memory");
        *l = {name, type, linkage ? 0 : existing ? existing : fn.frame, scope, locals, false, false, false,
              false, false, false, linkage, nullptr, nullptr, nullptr, nullptr};
        locals = l;
        return true;
    }

    bool literal(int64_t *result, Type **type, bool custom = false, bool raw = false);
    bool number(int32_t *result) {
        int64_t value;
        Type *type;
        if (!literal(&value, &type)) return false;
        if (floating(type) || value < 0 || value > INT32_MAX)
            return fail("integer exceeds supported bound");
        *result = (int32_t)value;
        return true;
    }
    bool assertion();
    bool skip_exception_spec();
    bool save_condition(ExceptionPattern *condition);
    bool callback_condition(Generic *g, FunctionBinding *args, ResultPattern *condition, bool *nonthrowing);
    bool skip_trailing_result();
    bool exception_spec(bool *nonthrowing);
    bool attributes(bool *fall = nullptr);
    bool alignment_end(Lexer *end, bool *expand, int *sources = nullptr);
    bool alignment_argument(int *alignment);
    bool object_alignment(int *alignment);
    bool gnu_alignment(int *alignment, bool *fall = nullptr);

    Type *base_type(bool *reference = nullptr, bool *rvalue = nullptr);
    bool inject_members(Type *owner, Type *group);
    bool union_bindings(Type *type, bool persistent, int alignment);
    Type *unqualified_name(bool *reference, bool *rvalue, Type *parent = nullptr, int type_access = 0, bool *read_only = nullptr, bool *vol = nullptr);
    bool friend_function();
    MemberAlias *member_alias(Type *owner, Token name);
    bool declare_member_alias(Type *owner, int access);
    MemberUsing *introduced(Type *owner, Token name);
    bool introduce(Type *owner, int access);
    bool using_item(Type *owner, int access, bool require_type);
    bool bind_member(Type *owner, int access, Type *declaring, Token name, Field *field, Symbol *method);
    bool introduce_member(Type *owner, int access, Type *base, Token name, bool require_type);
    Node *introduced_call(MemberUsing *entry, Node *object);
    bool qualified_expression();
    Type *declaration_type(bool *reference, bool *rvalue = nullptr);
    bool exact_placeholder();
    bool parameter_decltype(Token name);
    bool qualifiers(bool *read_only, bool *vol);
    Type *cv_type(Type *type, bool read_only, bool vol);
    Type *qualified_type(Type *type, bool read_only);
    Type *callback(Type *result, Token *name, bool global = false, bool result_ref = false, bool result_rv = false, Type **scope = nullptr);
    Type *typedef_declarator(Type *type, Token *name, bool *reference, bool *rvalue, bool global);
    Type *callback_signature(Type *result, bool bare = false, bool method = false,
                             bool result_ref = false, bool result_rv = false, ExceptionPattern *condition = nullptr);
    Type *instance_signature(Instantiation *request, bool method);
    Type *function_type(Symbol *signature);
    Type *type_id(bool *reference, bool *rvalue, ExceptionPattern *condition = nullptr,
                  bool alignment_query = false, bool identity_query = false);
    Type *type_identity(bool *reference, bool *rvalue) {
        return type_id(reference, rvalue, nullptr, false, true);
    }
    bool parameter_pattern(Pattern *pattern, Token *name);
    bool expand_parameters(Pattern *pattern, Parameter **tail, int *arity);
    Type *record(Token name);
    Type *pointer(Type *base);
    Type *stars(Type *base, Generic *parameter = nullptr);
    Type *method_owner();
    Type *member_pointer(Type *owner, Type *field);
    Node *method_value(Type *type, Symbol *method, Node *source = nullptr);
    Node *method_call(Node *target);
    Node *member_access(Node *object, Node *offset, bool arrow);
    Node *member_address(Type *owner, Token name, Type *expected);
    Node *method_address(Type *qualifier, Symbol *method, MemberUsing *entry);
    Node *conversion_address(Type *owner, Type *expected);
    Node *null_member(Type *type, Node *source = nullptr);
    int expansion_source(Token part);
    bool array_expansions(int *extra);
    int flat_fields(Type *type);
    bool scalar_start();
    Type *array(Type *base, int level = 0, bool identity = false);
    Type *bounded_array(Type *base, int count, bool identity = false);
    bool starts_type();
    bool type_expression(bool expression_only = false);
    Node *functional(Type *type);
    Node *enum_input(Type *type, Node *value);
    Node *promote_enum(Node *value);
    Node *declared_value(Type *type, int slot, Symbol *global);
    bool type_alias(Token name, Type *type, bool reference = false, bool rvalue = false, bool repeat = false);
    bool enumeration();
    bool enum_specifier(bool scoped, bool local = false, Type *owner = nullptr, int access = 0);
    Enumerator *member_enumerator(Type *owner, Token name, int *access = nullptr);
    Node *enum_value(Enumerator *entry);
    bool block_enum_name(bool redeclare);
    bool enum_declaration_start();
    MemberAlias *qualified_enum();
    Type *alias(Token name);
    Enumerator *enumerator(Token name);
    Type *conversion_target(Token *name, bool *reference, bool *rvalue, bool address = false);
    bool conversion_method(Node *input, Type *target, bool direct, ConversionChoice *choice,
                           bool reference = false, bool rvalue = false, bool named = false,
                           bool address = false, Type *expected = nullptr);
    bool conversion_signature(Generic *g, Type *target, Symbol *view, FunctionBinding *args);
    Node *apply_conversion(ConversionChoice *choice, Node *input);
    Node *named_conversion(Node *input);
    Node *reference_input(Type *type, Node *value, bool rvalue, bool direct = false);
    Node *pointer_operand(Node *input);
    int constructor_rank(Type *type, Node *arg, bool direct, bool *from_template);
    bool class_choice(Type *type, Node *arg, bool direct, ConversionChoice *choice);
    Node *class_input(Type *type, Node *arg, bool direct);
    Node *implicit_object(Type *type, Node *arg);
    Node *class_prvalue(Node *object, Node *init);
    int conversion_rank(Parameter *param, Node *arg, ConversionChoice *choice = nullptr);
    bool viable(Symbol *s, Node *object, Node *raw, bool standard_only = false);
    bool better(Symbol *a, Symbol *b, Node *object, Node *raw, bool *equivalent);
    bool preferred(CallCandidate *a, CallCandidate *b, Node *raw, Node *object = nullptr);
    bool better_guide(CallCandidate *a, CallCandidate *b, Node *args);
    bool operator_better(CallCandidate *a, CallCandidate *b, Node *args);
    Node *scalar(Node *input, Type *target, bool direct = false);
    Node *convert(Type *to, Node *value);
    Node *binary(Kind kind, Node *a, Node *b);
    Node *expr(int minimum = 1, Type *expected = nullptr);
    Node *query_operand(int minimum);
    Node *implicit_member(Type *type, Token name);
    bool signature_parameter(Parameter *param);
    Node *unary(Type *expected);
    Node *va_operand();
    Node *va_builtin();
    Node *pointer_cast(bool change_const);
    Node *dynamic_pointer();
    Node *type_information();
    Type *unqualified_identity(Type *type);
    Symbol *type_descriptor(Type *type);
    bool describe_bases(Symbol *desc, Type *type, int start, int *index, int64_t offset, int parent, Type *layout);
    Node *descriptor_address(Type *type);
    bool dependent_receiver(Node *n);
    Node *postfix(Node *n);
    Node *destroy_named(Node *object, bool qualified);
    Node *storage(bool create, bool global = false);
    Node *destroy_prefix(Node *object, Node *index, Node *count);
    Symbol *global_storage(Token name);
    Node *deallocate(Type *element, bool global, bool array, Node *ptr, int width, bool rollback = false);
    Node *placement_cleanup(Type *element, bool global, bool array, Node *allocation, Node *ptr);
    bool standard_exceptions();
    Node *runtime_call(const char *name, Node *a, Node *b = nullptr, Node *c = nullptr);
    Node *statement();
    Node *raise_expression();
    Node *try_block(bool function_body = false);
    bool skip_handlers();
    bool constructor_unwind(Node *initial);
    Node *exception_address();
    Node *exception_types(Type *type);
    Node *exception_destructor(Type *type);
    Type *catch_declaration(bool *reference, Token *name);
    Node *selection();
    Node *case_label();
    Node *named_jump(bool definition);
    bool resolve_branches();
    bool can_enter(Local *from, Local *to);
    Node *prototype(Type *type, Token name);
    Node *block();
    Node *scoped_statement(bool for_body = false, bool fixed = false);
    bool placeholder(bool *read_only, bool *vol = nullptr);
    Type *deduce(Node *value, bool read_only, bool reference, bool star, bool vol = false);
    Node *reference_address(Type *target, Node *value, bool rvalue = false);
    Node *binding(Type *type, Token name, Node *value, bool reference, bool rvalue = false,
                  int alignment = 0, bool direct = false);
    Node *hidden(Type *type, int alignment = 0);
    Symbol *range_function(Type *type, Token name);
    Node *range_element(Node *loop, Node *range, Node *group);
    bool name_binding(Symbol *storage, Local *list, bool internal);
    Symbol *tuple_size_member(Type *type);
    Node *tuple_get(Node *object, int index);
    bool global_tuple_element(Token name, Alias *element, Node *value, bool rv);
    Node *tuple_bindings(Type *type, Node *object, bool as_lvalue, Local *list, Symbol *size);
    Node *decompose(Node *loop, bool reference, bool read_only, bool forwarding, Node **iteration_stop, int alignment = 0);
    Symbol *static_storage(Type *type, bool guard, int alignment = 0);
    bool global_reference(Type *target, Token name, Node *value, bool internal,
                          Type *owner = nullptr, int access = 0, bool shared = false, bool required = false);
    Node *reference_initializer(Type *expected = nullptr);
    bool static_destructor(Type *type, int depth);
    Node *guarded_static(Node *action);
    Node *static_record(Symbol *storage, Node *value);
    Node *static_local(Token name, Type *type, Node *value, bool required, int alignment);
    Node *declaration(Node *loop = nullptr, Node **decision = nullptr, Node **iteration_stop = nullptr,
                      int alignment = 0);
    Node *selection_head(Node **init);
    Node *quoted();
    bool strings(ObjectImage *out, Type **element = nullptr, Token *suffix = nullptr);
    Node *record_operand(Node *object);
    Node *temporary_record(Type *type, bool copy_list = false);
    Node *initializer(Type *type, int slot, Symbol *global, int offset, int level, ClassInit *parsed = nullptr);
    bool data_address(Symbol *global, int offset, Symbol *target, int addend);
    bool method_data(Symbol *global, int offset, Symbol *target, int64_t adjustment);
    Node *init_value(Type *type, int slot, Symbol *global, int offset, Node *n, Field *variant = nullptr);
    bool direct_global(Type *type);
    bool lifetime_function(Symbol *global, Node *action, bool finish);
    Node *dynamic_initializer(Symbol *global, Node *value);
    bool top_level();
    bool declarator(Type *type, Token name, Type *owner, bool in_class,
                    int access, bool internal, bool external, bool c_linkage, bool local_decl = false,
                    bool compile_time = false, bool shared = false, bool infer = false,
                    bool returns_reference = false, bool exact_return = false, bool is_static = false,
                    bool direct_only = false, bool returns_rvalue = false, Node *deduced_init = nullptr, ClassInit *parsed = nullptr,
                    int alignment = 0, bool declared_virtual = false, bool defining_reference = false);
    bool prepare_dispatch(Type *type, bool sealed, int *size, int *extent);
    bool virtual_member(Symbol *method, bool declared_virtual, bool overrides, bool sealed);
    bool implicit_overrides(Type *type);
    bool virtual_result(Symbol *prior, Symbol *method, int *delta);
    bool emit_function(Function *function);
    Symbol *deleting_entry(Symbol *dtor);
    Symbol *adjusted_entry(Symbol *target, int delta, int result_delta = 0, int result_slot = 0);
    Symbol *table_group(Type *type, Type *layout, int origin);
    Node *construction_context(Node *object);
    Node *context_word(Node *context, int index);
    Node *complete_action(Node *object, Node *action);
    Node *install_table(Type *type, Node *object);
    bool parameter_slots(Symbol *sym);
    bool indirect_parameter(Type *type, int level);
    Node *argument_object(Parameter *param, Node *source);
    Node *object_expression(Node *object, Node *setup, Node *result);
    bool definition(Symbol *sym);
    bool finish_pending();
    bool local_methods(PendingBody *before);
    bool permitted(Type *owner, int access, Type *object);
    bool accessible(Type *owner, int access, Type *object = nullptr);
    bool base_path(Type *derived, Type *base, Type *object);
    bool check_base(Type *derived, Type *base, Type *object = nullptr);
    Node *receiver();
    Node *static_object(Symbol *sym);
    Node *static_member(Symbol *sym, Node *object = nullptr, MemberUsing *via = nullptr, Type *expected = nullptr);
    Node *member(Node *object, Token name, bool invoke = true);
    Type *member_owner(Type *type, Token name);
    Symbol *member_symbol(Type *type, Token name);
    Node *base_object(Node *object, Type *base, bool granted = false);
    Node *pointer_adjust(Type *target, Node *value, int offset);
    Node *method_adjust(Type *target, Node *value, bool inverse);
    bool base_pattern(bool initializer, Lexer *end, bool *expand, bool importing = false);
    bool add_base(Type *type, int access, bool shared, int *size, int *extent);
    bool add_shared(Type *owner, Type *base, Type *primary);
    bool inherit_tables(Type *owner, Field *base, DispatchTable **last);
    bool finish_layout(Type *type, int size);
    Node *member_initializer(Node *group);
    bool base_list(Type *type, int default_access, int *size, int *extent);
    Node *call(Symbol *sym, Node *object, bool implicit = false);
    Symbol *special(Type *owner, bool constructor);
    Generic *constructor_template(Type *type);
    Symbol *select_constructor(Generic *templates, Symbol *ordinary, Node *object, Node *raw, bool implicit, bool probe = false);
    bool skip_member_initializers();
    Node *default_expression(DefaultExpression *saved, Node *object = nullptr, Node *dest = nullptr);
    Node *subobject_initializer(Node *dest);
    Node *member_reference(Field *field, Node *value);
    Node *cleanup(Node *stop);
    Node *leave_scope(Node *body, Node *stop);
    bool schedule(Node *object, int level, bool base = false);
    Node *base_action(Node *call_node);
    bool bit_field(Type *owner, Type *type, Token name, int access, bool writable_field,
                   int *size, int *position);
    bool defer_member(PendingDefault *entry, Field *field);
    DefaultExpression *save_context(Lexer start, Token first, size_t end);
    void restore_context(DefaultExpression *saved);
    bool instantiate_member(Symbol *method);
    bool member_default(Field *field);
    Node *fill_defaults(Type *type, Node *object, Node *group, int slot = 0, Symbol *global = nullptr,
                   int offset = 0, int skip = 0, int level = 0, bool list = false, bool constexpr_ctor = false);
    Node *direct_base(Node *object, Field *field);
    int base_bytes(Type *type);
    bool nontrivial(Type *type, int level, bool trait = false);
    bool literal_record(Type *type);
    bool constant_definition(Symbol *storage, Node *value, ClassInit *parsed);
    bool trivial_assignment(Type *type, int level);
    Node *copy_part(Node *dest, Node *source, bool assign, bool base, int level, bool converting = false);
    Node *return_input(Type *target, Node *value);
    Node *return_object(Node *value);
    Node *copy_fields(Node *dest, Node *source, bool assign, int level);
    bool needs_constructor(Type *type, int level);
    Node *stored_part(Type *type, int slot, Symbol *global, int offset);
    Node *member_initializers();
};

// The target uses LP64 even when the host is Windows. Select the first
// representable standard type for each radix and suffix, before unary minus.
bool Parser::literal(int64_t *result, Type **type, bool custom, bool raw) {
    if (tok.kind != TK_DECIMAL) return fail("expected integer");
    const char *p = tok.text;
    size_t len = tok.length, i = 0;
    int radix = 10;
    if (p[0] == '0') {
        radix = 8;
        if (len > 1 && (p[1] == 'x' || p[1] == 'X')) {
            radix = 16;
            i = 2;
        } else if (len > 1 && (p[1] == 'b' || p[1] == 'B')) {
            radix = 2;
            i = 2;
        }
    }
    for (size_t j = i; j < len; ++j) {
        char c = p[j];
        if (c == '.' || (radix == 16 ? c == 'p' || c == 'P' : c == 'e' || c == 'E')) {
            if (preprocessor) return fail("floating literal in preprocessor condition");
            if (!real_literal(tok, radix == 16, result, type, custom))
                return fail("invalid or out-of-range floating literal");
            if (custom && *type == &float_type) return fail("mixed numeric suffixes");
            next();
            return true;
        }
    }
    uint64_t value = 0;
    bool previous_digit = false;
    for (; i < len; ++i) {
        char c = p[i];
        if (c == 39) {
            if (!previous_digit) return fail("misplaced digit separator");
            previous_digit = false;
            continue;
        }
        int d = c >= '0' && c <= '9' ? c - '0' :
                c >= 'a' && c <= 'f' ? c - 'a' + 10 :
                c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) break;
        if (d >= radix) return fail("invalid digit for integer base");
        if (!raw && value > (UINT64_MAX - (uint64_t)d) / (uint64_t)radix)
            return fail("integer literal exceeds 64 bits");
        value = value * (uint64_t)radix + (uint64_t)d;
        previous_digit = true;
    }
    if (!previous_digit) return fail("expected digits in integer literal");
    if (custom) {
        if (i != len) return fail("mixed numeric suffixes");
        *type = &ullong_type;
        *result = (int64_t)value;
        next();
        return true;
    }
    bool u = false;
    int rank = 0;
    while (i < len) {
        char c = p[i++];
        if (!u && (c == 'u' || c == 'U')) {
            u = true;
        } else if (!rank && (c == 'l' || c == 'L')) {
            rank = 1;
            if (i < len && p[i] == c) {
                ++i;
                rank = 2;
            }
        } else {
            return fail("invalid integer suffix");
        }
    }
    if (preprocessor) rank = 1; // intmax_t and uintmax_t in conditional directives
    if (!rank && !u && value <= INT32_MAX)
        *type = &int_type;
    else if (!rank && (u || radix != 10) && value <= UINT32_MAX)
        *type = &uint_type;
    else if (!u && value <= INT64_MAX)
        *type = rank == 2 ? &llong_type : &long_type;
    else if (u || radix != 10)
        *type = rank == 2 ? &ullong_type : &ulong_type;
    else
        return fail("decimal literal exceeds signed 64 bits");
    *result = (int64_t)value;
    next();
    return true;
}

bool Parser::attributes(bool *fall) {
    while (is("[")) {
        Lexer saved = lexer;
        Token first = tok;
        next();
        if (!take("[")) {
            lexer = saved;
            tok = first;
            break;
        }
        bool namespaced = take("using");
        if (namespaced) {
            if (tok.kind != TK_WORD) return fail("expected attribute namespace");
            next();
            if (!expect(":", "expected ':'")) return false;
        }
        while (!is("]")) {
            if (take(",")) continue;
            if (tok.kind != TK_WORD) return fail("expected attribute name");
            Token attr = tok;
            next();
            bool qualified = namespaced;
            if (take("::")) {
                if (namespaced || tok.kind != TK_WORD) return fail("invalid qualified attribute");
                qualified = true;
                next();
            }
            if (!qualified && matches(attr, "fallthrough")) {
                if (!fall || *fall || is("(")) return fail("invalid fallthrough attribute");
                *fall = true;
            }
            if (take("(")) {
                if (!qualified && (matches(attr, "maybe_unused") || matches(attr, "nodiscard") ||
                                   matches(attr, "noreturn")))
                    return fail("attribute does not take arguments in C++17");
                int level = 1;
                while (level) {
                    if (tok.kind == TK_END || state->error.message) return fail("unterminated attribute");
                    if (is("(")) ++level;
                    if (is(")")) --level;
                    next();
                }
            }
            if (!is("]") && !take(",")) return fail("expected ',' between attributes");
        }
        next();
        if (!expect("]", "expected ']]'")) return false;
    }
    return true;
}

bool Parser::assertion() {
    if (!expect("(", "expected '(' after static_assert")) return false;
    bool outer = global_expression;
    if (!fn.symbol) global_expression = true;
    Node *test = scalar(expr(), &bool_type, true);
    global_expression = outer;
    int64_t value;
    if (!evaluate(test, &value) || test->type->kind == SCOPED_ENUM)
        return fail("expected a constant assertion");
    if (take(",")) {
        ObjectImage message = {};
        if (!strings(&message)) return fail("expected assertion message string");
    }
    if (!close() || !semi()) return false;
    return value != 0 || fail("static assertion failed");
}

bool Parser::combine(Token *out, Token prefix, Token suffix) {
    if (prefix.length + suffix.length > 1024)
        return fail("qualified name too long");
    char *text = (char *)unit->persistent.alloc(prefix.length + suffix.length + 2);
    if (!text) return fail("out of memory");
    memcpy(text, prefix.text, prefix.length);
    text[prefix.length] = '$';
    memcpy(text + prefix.length + 1, suffix.text, suffix.length);
    *out = {TK_WORD, suffix.at, text, prefix.length + suffix.length + 1};
    return true;
}

bool Parser::qualify(bool enum_member) {
    if (instantiating && !enum_member) return true;
    if (!area.length) {
        for (ScopeName *s = names; s; s = s->next)
            if (s->is_namespace && !s->area.length && same(s->qualified, tok))
                return fail("name already denotes a namespace");
        return true;
    }
    for (ScopeName *s = names; s; s = s->next) {
        if (!s->area.length || !same(s->qualified, tok)) continue;
        if (same(s->area, area)) return !s->is_namespace || fail("name already denotes a namespace");
        if (s->area.length && s->area.length < area.length && area.text[s->area.length] == '$' &&
            !memcmp(s->area.text, area.text, s->area.length)) {
            tok = s->spelling;
            break;
        }
        return true;
    }
    ScopeName *s = (ScopeName *)unit->persistent.alloc(sizeof(ScopeName));
    if (!s) return fail("out of memory");
    s->area = area;
    s->spelling = tok;
    if (!combine(&s->qualified, area, tok)) return false;
    s->next = names;
    names = s;
    tok = s->qualified;
    return true;
}

// A reopened unnamed namespace has the same identity within the TU.
// Publish direct members through the enclosing scope's lookup tables,
// keeping their canonical symbols and internal linkage.
bool Parser::expose_unnamed(Token child) {
    for (ScopeName *s = names; s; s = s->next) {
        if (!same(s->area, child)) continue;
        ScopeName *target = s->imported ? s->imported : s;
        if (!area.length) {
            Import *seen = imports;
            while (seen && seen->target != target) seen = seen->next;
            if (seen) continue;
            Import *entry = (Import *)unit->persistent.alloc(sizeof(Import));
            if (!entry) return fail("out of memory");
            *entry = {target, imports, false};
            imports = entry;
        } else {
            ScopeName *seen = names;
            while (seen && (!same(seen->area, area) || seen->imported != target)) seen = seen->next;
            if (seen) continue;
            ScopeName *entry = (ScopeName *)unit->persistent.alloc(sizeof(ScopeName));
            if (!entry) return fail("out of memory");
            entry->area = area;
            entry->spelling = s->spelling;
            entry->is_namespace = s->is_namespace;
            entry->imported = target;
            if (!combine(&entry->qualified, area, entry->spelling)) return false;
            entry->next = names;
            names = entry;
        }
    }
    return true;
}

bool Parser::namespace_body() {
    Token parent = area;
    Import *outer = imports;
    // Read declaration components without resolving an existing prefix
    // as an expression. Both forms of namespace definition share one key.
    if (!next_token(&lexer, &tok, &state->error)) return false;
    bool annotated = is("[");
    if (annotated && !attributes()) return false;
    bool unnamed = is("{");
    bool previous = unnamed_scope;
    if (unnamed) {
        unnamed_scope = true;
        tok = {TK_WORD, tok.at, "_GLOBAL__N_1", 12};
    }
    for (;;) {
        if (!identifier()) return fail("expected namespace name");
        ScopeName *found = nullptr;
        for (ScopeName *s = names; s; s = s->next) {
            if (s->area.length != area.length || (area.length && !same(s->area, area)) ||
                !same(s->spelling, tok)) continue;
            if (!s->is_namespace) return fail("namespace conflicts with declaration");
            found = s;
            break;
        }
        bool existing = found != nullptr;
        if (!found) {
            if (!area.length && (lookup(tok) || alias(tok) || record(tok) || generic(tok)))
                return fail("namespace conflicts with declaration");
            found = (ScopeName *)unit->persistent.alloc(sizeof(ScopeName));
            if (!found) return fail("out of memory");
            found->is_namespace = true;
            found->area = area;
            found->spelling = tok;
            found->qualified = tok;
            if (area.length && !combine(&found->qualified, area, tok)) return false;
        }
        if (unnamed) tok = {TK_PUNCT, tok.at, "{", 1};
        else if (!next_token(&lexer, &tok, &state->error)) return false;
        if (is("=")) {
            if (annotated || area.length != parent.length)
                return fail("invalid namespace alias declarator");
            // Resolve the target before publishing the new spelling.
            next();
            if (is("::")) {
                area = {};
                next();
                area = parent;
            }
            ScopeName *target = names;
            while (target && !same(target->qualified, tok)) target = target->next;
            if (!target || !target->is_namespace) return fail("expected namespace alias target");
            if (target->imported) target = target->imported;
            if (existing && found->imported != target) return fail("conflicting namespace alias");
            if (!existing) {
                found->imported = target;
                found->next = names;
                names = found;
            }
            next();
            return semi();
        }
        if (found->imported) return fail("cannot reopen a namespace alias");
        if (!existing) {
            found->next = names;
            names = found;
        }
        area = found->qualified;
        if (!is("::")) break;
        if (annotated) return fail("attribute on nested namespace definition");
        if (!next_token(&lexer, &tok, &state->error)) return false;
    }
    if (!expect("{", "expected namespace body")) return false;
    while (!is("}")) {
        if (tok.kind == TK_END) return fail("unterminated namespace");
        if (!top_level() || !finish_pending()) return false;
        fn = {};
        locals = nullptr;
        temporary.clear();
    }
    Token child = area;
    area = parent;
    imports = outer;
    unnamed_scope = previous;
    if (unnamed && !expose_unnamed(child)) return false;
    next();
    return true;
}

// Enter with 'using' or a comma current. Check each raw qualifier before
// next() resolves a previously imported spelling to its canonical name.
bool Parser::using_list() {
    Lexer start = lexer;
    Token keyword;
    if (!next_token(&start, &keyword, &state->error)) return false;
    if (matches(keyword, "namespace")) {
        lexer = start;
        next();
        take("::");
        ScopeName *target = names;
        while (target && !same(target->qualified, tok)) target = target->next;
        if (!target || !target->is_namespace) return fail("expected namespace in using directive");
        if (target->imported) target = target->imported;
        Import *entry = (Import *)unit->persistent.alloc(sizeof(Import));
        if (!entry) return fail("out of memory");
        *entry = {target, imports, true};
        imports = entry;
        next();
        return semi();
    }
    do {
        Lexer look = lexer;
        Token name, sep;
        if (!next_token(&look, &name, &state->error)) return false;
        bool global = matches(name, "::");
        if (global && !next_token(&look, &name, &state->error)) return false;
        if (name.kind != TK_WORD || !next_token(&look, &sep, &state->error) ||
            (!global && !matches(sep, "::"))) return fail("expected qualified using-declarator");
        if (global) next(); // consume the leading :: before resolving the name
        Token saved_area = area;
        Import *saved_imports = imports;
        if (global) {
            area = {};
            imports = nullptr;
        }
        next();
        area = saved_area;
        imports = saved_imports;
        ScopeName *target = names;
        while (target && !same(target->qualified, tok)) target = target->next;
        // Global declarations have no namespace entry until first imported.
        // Keep a canonical target so subsequent using lists can re-export it.
        if (!target && global && !matches(sep, "::") &&
            (lookup(name) || alias(name) || record(name) || generic(name) || enumerator(name))) {
            target = (ScopeName *)unit->persistent.alloc(sizeof(ScopeName));
            if (!target) return fail("out of memory");
            target->spelling = name;
            target->qualified = name;
            target->next = names;
            names = target;
        }
        bool literal = target && target->is_namespace;
        if (literal) {
            Token prefix = target->imported ? target->imported->qualified : target->qualified;
            next();
            if (!take("::") || !is("operator")) return fail("expected namespace member");
            Token op = tok;
            next();
            if (!operator_name(&op, true)) return false;
            target = names;
            while (target && (!same(target->area, prefix) || !same(target->spelling, op)))
                target = target->next;
        }
        if (!target || target->is_namespace) return fail("expected namespace member");
        if (target->imported) target = target->imported;
        Enumerator *item = enumerator(target->qualified);
        if (item && item->type->kind == SCOPED_ENUM)
            return fail("using a scoped enumerator requires C++20");
        if (area.length && !fn.symbol) {
            ScopeName *prior = names;
            while (prior && (!same(prior->area, area) || !same(prior->spelling, target->spelling)))
                prior = prior->next;
            if (prior && prior != target && prior->imported != target)
                return fail("conflicting namespace using declarations");
            if (!prior) {
                ScopeName *entry = (ScopeName *)unit->persistent.alloc(sizeof(ScopeName));
                if (!entry) return fail("out of memory");
                entry->area = area;
                entry->spelling = target->spelling;
                entry->imported = target;
                if (!combine(&entry->qualified, area, entry->spelling)) return false;
                entry->next = names;
                names = entry;
            }
        } else {
            if (!fn.symbol && target->area.length && (lookup(target->spelling) || alias(target->spelling) || record(target->spelling)))
                return fail("using declaration conflicts with global declaration");
            for (Local *l = locals; l && l->scope == scope; l = l->next)
                if (same(l->name, target->spelling)) return fail("using conflicts with local declaration");
            for (Import *u = imports; u; u = u->next)
                if (u->target != target && same(u->target->spelling, target->spelling))
                    return fail("conflicting using declarations");
            Import *entry = (Import *)unit->persistent.alloc(sizeof(Import));
            if (!entry) return fail("out of memory");
            *entry = {target, imports, false};
            imports = entry;
        }
        if (!literal) next();
    } while (is(","));
    return semi();
}

Generic *Parser::member_type_template(Type *owner, Token name) {
    if (!owner || owner->kind != RECORD) return nullptr;
    for (Generic *g = unit->member_type_templates; g; g = g->next)
        if (g->owner->name == owner->name && same(g->name, name)) return g;
    return nullptr;
}

bool Parser::valid_member_type(Type *owner, Token name) {
    if (same(*owner->name, name) || lookup(name, owner) || member_enumerator(owner, name) ||
        introduced(owner, name) || member_alias(owner, name) ||
        member_template(owner, name)) return fail("conflicting member type template");
    for (Field *f = owner->fields; f; f = f->next)
        if (same(f->name, name)) return fail("member type template conflicts with field");
    return true;
}

Generic *Parser::generic(Token name, bool function) {
    if (!function) {
        if (expanding && expanding->model && same(name, expanding->type_name)) return expanding->model;
        Type *scope = class_scope ? class_scope : fn.symbol ? fn.symbol->owner : nullptr;
        Generic *member = member_type_template(scope, name);
        if (member) return member;
        for (Generic *g = lexical; g; g = g->enclosing) {
            member = member_type_template(g->owner, name);
            if (member) return member;
        }
    }
    for (Generic *g = generics; g; g = g->next)
        if (g->function == function && same(g->name, name)) return g;
    return nullptr;
}

// A default belongs to its declaration, even after a later definition
// changes the parameter names. Replay only defaults needed after deduction.
bool Parser::save_default(TemplateDefault **out, Generic *g) {
    if (!is("=")) return true;
    if (g->pack.length) return fail("a template parameter pack cannot have a default");
    TemplateDefault *d = (TemplateDefault *)unit->persistent.alloc(sizeof(TemplateDefault));
    if (!d) return fail("out of memory");
    d->declaration = g;
    d->cursor = lexer;
    next();
    if (is(",") || is(">") || is(">>")) return fail("expected template default");
    int angles = 0, nesting = 0;
    for (;;) {
        if (tok.kind == TK_END || is(";") || state->error.message)
            return fail("incomplete template default");
        if (!nesting) {
            if (!angles && (is(",") || is(">"))) break;
            if (is("<")) ++angles;
            else if (is(">")) --angles;
            else if (is(">>")) {
                if (angles == 1) {
                    ++tok.text;
                    --tok.length;
                    ++tok.at.column;
                    break;
                }
                angles -= 2;
            }
            if (angles < 0) return fail("invalid template default");
        }
        if (is("(") || is("[") || is("{")) ++nesting;
        if ((is(")") || is("]") || is("}")) && --nesting < 0)
            return fail("unmatched delimiter in template default");
        next();
    }
    d->end = tok.text;
    *out = d;
    return true;
}

Type *Parser::default_argument(TemplateDefault *source, Type *first, bool first_ref, bool first_rv,
                               bool *ref, bool *rv, int64_t *value, Symbol **address,
                               Type *first_value, int64_t number, Symbol *target, bool target_ref, PackItem *prior_types) {
    if (!source || template_depth >= 16) {
        fail("missing template argument or excessive nesting");
        return nullptr;
    }
    Generic *g = source->declaration;
    Parser child = {};
    child.state = state;
    child.unit = unit;
    child.lexical = g;
    child.aliases = g->captured;
    child.enumerators = g->captured_values;
    child.names = names;
    child.area = g->area;
    child.generics = generics;
    child.template_depth = template_depth + 1;
    if (first && !child.type_alias(g->parameter, first, first_ref, first_rv)) return nullptr;
    if (prior_types && !child.bind_types(g, prior_types)) return nullptr;
    if (first_value) {
        Enumerator *parameter = (Enumerator *)unit->persistent.alloc(sizeof(Enumerator));
        if (!parameter) {
            fail("out of memory");
            return nullptr;
        }
        *parameter = {g->parameter, number, child.enumerators, first_value, target, target_ref};
        child.enumerators = parameter;
    }
    child.lexer = source->cursor;
    child.next();
    Generic *parameter = first_value && g->two_values() ? g->value_tail : g;
    Type *result = value ? child.template_value(parameter, first_value ? first_value : first, first_ref, value, address, ref) : child.type_identity(ref, rv);
    if (!result || child.tok.text != source->end) {
        fail("invalid template default");
        return nullptr;
    }
    return result;
}

bool Parser::value_parameter_type(Generic *g, Token *name) {
    if (is("const")) {
        Lexer scan = lexer;
        Token part;
        if (!next_token(&scan, &part, &state->error)) return false;
        if (matches(part, "auto")) {
            g->auto_const = true;
            next();
        }
    }
    g->exact_value = exact_placeholder();
    g->automatic_value = g->exact_value || take("auto");
    if (g->automatic_value) {
        if (!g->exact_value) {
            if (!g->auto_const) g->auto_const = take("const");
            while (take("*"))
                if (++g->auto_pointers > 64) return fail("too many pointer levels");
            g->value_reference = take("&");
            if (g->auto_const && g->auto_pointers) return fail("unsupported qualified auto pointer parameter");
            if (!g->value_reference) g->auto_const = false;
        }
        return true;
    }
    Generic *alias = g->extent ? generic(tok) : nullptr;
    if (alias && alias->alias_template) {
        // Replay an alias-id only after the first type has been deduced.
        // Preserve its spelling with the type parameter normalized so two
        // different constraints can overload even when both produce int.
        g->value_alias = g->alias_pattern = tok;
        g->alias_cursor = lexer;
        next();
        if (!is("<")) return fail("expected alias template arguments");
        int angle = 0, parens = 0;
        do {
            if (tok.kind == TK_END || is(";") || state->error.message)
                return fail("unterminated template parameter type");
            if (is("(")) ++parens;
            if (is(")")) --parens;
            if (!parens && is("<")) ++angle;
            if (!parens && is(">")) --angle;
            if (!parens && is(">>")) angle -= 2;
            Token part = tok;
            if (same(part, g->parameter)) part = {TK_WORD, tok.at, "$T", 2};
            if (angle == -1 && is(">>")) {
                part.length = 1;
                ++tok.text;
                --tok.length;
                ++tok.at.column;
                return combine(&g->alias_pattern, g->alias_pattern, part);
            }
            if (angle < 0 || parens < 0 || !combine(&g->alias_pattern, g->alias_pattern, part))
                return fail("invalid template parameter type");
            next();
        } while (angle);
        return true;
    }
    Type *type = stars(base_type(), g);
    if (!type) return false;
    if (g->dependent_member) {
        g->value_type = type;
        return true;
    }
    if (take("&")) {
        if (type->kind == VOID_TYPE) return fail("invalid reference template parameter");
        g->value_reference = true;
        g->value_type = type;
        return true;
    }
    if (take("(")) {
        if (take("&")) {
            if (identifier()) {
                *name = tok;
                next();
            }
            if (!close()) return false;
            g->value_reference = true;
            g->value_type = callback_signature(type, true);
            return g->value_type != nullptr;
        }
        type = callback(type, name);
    }
    if (!type || (type->kind >= FLOAT_TYPE && type->kind != SCOPED_ENUM && type->kind != NULLPTR_TYPE && type->kind != POINTER && type->kind != MEMBER_POINTER))
        return fail("expected integral or pointer template parameter");
    g->value_type = qualified_type(type, false);
    return g->value_type != nullptr;
}

// In a partial specialization, a container names a particular primary.
// Do not instantiate it while reading a dependent argument list.
Generic *Parser::pack_container(Generic *g) {
    Generic *container = generic(tok);
    if (!container || !container->first_pack || container->value_parameter || container->alias_template) {
        fail("expected variadic class template");
        return nullptr;
    }
    if (container->owner && !accessible(container->owner, container->access)) return nullptr;
    next();
    if (!take("<") || !same(tok, g->pack)) {
        fail("expected nested type pack");
        return nullptr;
    }
    next();
    if (!expect("...", "expected nested pack expansion")) return nullptr;
    if (is(">>")) {
        ++tok.text;
        --tok.length;
        ++tok.at.column;
    } else if (!expect(">", "expected end of nested pack")) return nullptr;
    return container->imported_type ? container->imported_type : container;
}

// A function type in a class argument retains its cv/ref qualifiers.
// R(A...) &, R(&)(A...) and R(*)(A...) are distinct patterns.
bool Parser::signature_pattern(Generic *g, bool named) {
    Pattern *pattern = &g->result;
    pattern->second = g->second.length && same(tok, g->second);
    next();
    if (!expect("(", "expected function type in specialization")) return false;
    if (g->second.length && !named) {
        // The return type and class may occur in either template-head order.
        if (!same(tok, pattern->second ? g->parameter : g->second))
            return fail("expected distinct class parameter in member function type");
        pattern->class_parameter = pattern->second ? 1 : 2;
        next();
        if (!expect("::", "expected member qualifier") || !expect("*", "expected member pointer")) return false;
        if (!qualifiers(&pattern->read_only, &pattern->is_volatile)) return false;
        if (!close() || !expect("(", "expected member function parameters")) return false;
    } else if (is("*") || is("&") || is("&&")) {
        pattern->pointer = is("*");
        pattern->reference = !pattern->pointer;
        pattern->forwarding = is("&&");
        next();
        if (pattern->pointer && !qualifiers(&pattern->read_only, &pattern->is_volatile)) return false;
        if (named) {
            if (!pattern->pointer || !identifier() || same(tok, g->parameter) || same(tok, g->pack))
                return fail("expected distinct function pointer parameter");
            g->callback_parameter = tok;
            pattern->read_only = pattern->is_volatile = false;
            next();
        }
        if (!close() || !expect("(", "expected function parameters")) return false;
    } else if (named) return fail("expected function pointer parameter");
    if (!same(tok, g->pack)) return fail("expected function parameter pack");
    next();
    if (!expect("...", "expected function parameter pack expansion")) return false;
    if (take(",")) {
        if (!expect("...", "expected ellipsis after parameter pack")) return false;
        g->ellipsis = true;
    } else g->ellipsis = take("...");
    if (!close()) return false;
    if (!pattern->pointer && !pattern->reference) {
        if (!qualifiers(&g->is_const, &g->is_volatile)) return false;
        if (is("&") || is("&&")) {
            g->ref_qualifier = is("&") ? 'R' : 'O';
            next();
        }
    }
    if (g->exception_parameter.length) {
        pattern->exception_bound = match_exception(g->exception_parameter);
        return pattern->exception_bound || fail("undeduced exception specification parameter");
    }
    return exception_spec(&pattern->callback_noexcept);
}

bool Parser::signature_specialization(Generic *prior, Generic *g) {
    if (g->callback_parameter.length) {
        if (!same(tok, g->callback_parameter)) return fail("expected callback template argument");
        next();
    } else if (!signature_pattern(g, false)) return false;
    Pattern *pattern = &g->result;
    for (Generic *c = prior->signature_cases; c; c = c->next_case) {
        if ((c->result.class_parameter != 0) == (pattern->class_parameter != 0) &&
            c->result.pointer == pattern->pointer && c->result.read_only == pattern->read_only &&
            c->result.is_volatile == pattern->is_volatile &&
            c->result.reference == pattern->reference && c->result.forwarding == pattern->forwarding &&
            c->is_const == g->is_const && c->is_volatile == g->is_volatile && c->ref_qualifier == g->ref_qualifier &&
            c->ellipsis == g->ellipsis && c->result.exception_bound == pattern->exception_bound &&
            c->result.callback_noexcept == pattern->callback_noexcept)
            return fail("duplicate function type specialization");
    }
    g->next_case = prior->signature_cases;
    prior->signature_cases = g;
    return true;
}

// Match one type and one integral value inside the same class-id.
// An optional outer index has a separate name, type and argument.
bool Parser::bounded_specialization(Generic *prior, Generic *g) {
    bool indexed = g->inner_bound.length != 0;
    if (!prior || prior->alias_template || prior->pack.length || prior->extent ||
        prior->value_parameter != indexed || prior->two_values() ||
        (prior->second.length != 0) != indexed)
        return fail("expected primary template with matching index and type");
    if (indexed) {
        if (!g->value_type || !prior->value_type || !same_type(prior->value_type, g->value_type) ||
            !same(tok, g->parameter)) return fail("expected matching outer index");
        next();
        if (!expect(",", "expected class template argument")) return false;
    }
    g->wrapper_const = take("const");
    Generic *inner = generic(tok);
    Type *bound = indexed ? g->inner_bound_type : g->value_type;
    if (!inner || !inner->extent || inner->alias_template || inner->pack.length ||
        !inner->value_type || !bound || bound->kind >= FLOAT_TYPE ||
        !same_type(inner->value_type, bound)) return fail("expected class with matching integral bound");
    g->wrapper = inner->name;
    next();
    if (!take("<") || !same(tok, indexed ? g->second : g->parameter))
        return fail("expected nested type parameter");
    next();
    if (!take(",") || !same(tok, indexed ? g->inner_bound : g->second))
        return fail("expected nested integral parameter");
    next();
    if (is(">>")) {
        ++tok.text;
        --tok.length;
        ++tok.at.column;
    } else if (!expect(">", "expected end of nested class arguments")) return false;
    for (Generic *c = prior->bounded_cases; c; c = c->next_case)
        if (c->wrapper_const == g->wrapper_const && same(c->wrapper, g->wrapper))
            return fail("duplicate bounded class specialization");
    g->next_case = prior->bounded_cases;
    prior->bounded_cases = g;
    return true;
}

bool Parser::nested_specialization(Generic *prior, Generic *g) {
    if (!g->first_pack && same(tok, g->parameter)) next();
    else if (!(g->left_pack = pack_container(g))) return false;
    if (prior->second.length) {
        if (!expect(",", "expected second specialization argument")) return false;
        if (!g->first_pack && same(tok, g->parameter)) next();
        else if (!(g->right_pack = pack_container(g))) return false;
    }
    int wrappers = (g->left_pack != nullptr) + (g->right_pack != nullptr);
    if (!wrappers || (!g->first_pack && (!prior->second.length || wrappers != 1)))
        return fail("undeduced parameter in nested specialization");
    for (Generic *c = prior->nested_cases; c; c = c->next_case)
        if (c->left_pack == g->left_pack && c->right_pack == g->right_pack)
            return fail("duplicate nested pack specialization");
    g->next_case = prior->nested_cases;
    prior->nested_cases = g;
    return true;
}

ClassArguments *Parser::pack_arguments(Type *type, bool reference) {
    if (reference || !type || type->kind != RECORD || type->read_only) return nullptr;
    for (ClassArguments *a = unit->class_arguments; a; a = a->next)
        if (a->has_pack && !a->values && !a->source->model_pack && same(a->key, *type->name)) return a;
    return nullptr;
}

static bool same_type_pack(PackItem *a, PackItem *b) {
    while (a && b) {
        if (a->reference != b->reference || a->rvalue != b->rvalue || !same_type(a->type, b->type))
            return false;
        a = a->next;
        b = b->next;
    }
    return !a && !b;
}

// A template argument retains the primary declaration until expansion.
// Its parameter name is local to the nested template head.
bool Parser::template_pack_head(Generic *g) {
    if (!take("<") || (!take("class") && !take("typename")))
        return fail("expected unary type template parameter");
    if (identifier()) next();
    if (!take(">") || (!take("class") && !take("typename")) || !take("..."))
        return fail("expected unary template template parameter pack");
    if (identifier()) {
        if (!g->first_pack && same(tok, g->parameter)) return fail("duplicate template parameter");
        g->pack = tok;
        next();
    } else g->pack = {TK_WORD, tok.at, "$models", 7};
    g->model_pack = true;
    return true;
}

static bool covers(Pattern *broad, Pattern *narrow, Node *raw);

// An explicit specialization shares the primary's substituted signature
// and lookup key, but supplies its own body, constexpr and inline status.
bool Parser::function_specialization() {
    bool constant = false, shared = false;
    while (is("constexpr") || is("inline")) {
        if (!constant && take("constexpr")) constant = true;
        else if (!shared && take("inline")) shared = true;
        else return fail("duplicate function specialization specifier");
    }
    bool ref = false, rv = false;
    Type *result = declaration_type(&ref, &rv);
    if (result && ref) result = pointer(result);
    if (!result) return false;
    Token name = tok;
    Generic *primary = nullptr;
    if (take("operator")) {
        if (!operator_name(&name)) return false;
        operator_lookup(name, &primary);
    } else {
        if (!identifier()) return fail("expected function template name");
        primary = generic(name, true);
        next();
    }
    if (!primary || primary->variable || primary->owner)
        return fail("expected free function template");
    // Read the written function type once. No expression conversions or
    // default function arguments participate in specialization matching.
    Token start = tok, open = {};
    Lexer before = lexer, parameters = {};
    Symbol *written = nullptr;
    Node *operands = nullptr;
    CallCandidate *choices = nullptr;
    for (Generic *g = primary; g; g = g->overload) {
        if (g->replaced || g->placeholder_result) continue;
        tok = start;
        lexer = before;
        CallCandidate *candidate = (CallCandidate *)temporary.alloc(sizeof(CallCandidate));
        if (!candidate) return fail("out of memory");
        candidate->source = g;
        if (!explicit_arguments(g, &candidate->binding)) {
            if (state->error.message && !strcmp(state->error.message, "out of memory")) return false;
            state->error = {};
            continue;
        }
        if (!written) {
            open = tok;
            parameters = lexer;
            Type *signature = callback_signature(result, true);
            if (!signature) return false;
            written = signature->signature;
            Node **tail = &operands;
            for (Parameter *p = written->params; p; p = p->next) {
                Node *argument = node(p->reference && !p->rvalue ? VAR : NUM);
                if (!argument) return false;
                argument->type = p->reference ? p->type->base : p->type;
                *tail = argument;
                tail = &argument->next;
            }
        } else if (!is("(") || lexer.offset != parameters.offset) continue;
        if (!deduce_call(g, &candidate->binding, nullptr, written->params, false) ||
            !candidate_signature(candidate)) {
            if (state->error.message && !strcmp(state->error.message, "out of memory")) return false;
            state->error = {};
            continue;
        }
        if (g->ellipsis != written->variadic) continue;
        Parameter *a = candidate->signature->params, *b = written->params;
        while (a && b && a->reference == b->reference && a->rvalue == b->rvalue &&
               same_unqualified_type(a->type, b->type)) {
            a = a->next;
            b = b->next;
        }
        if (a || b) continue;
        candidate->next = choices;
        choices = candidate;
    }
    if (!choices) return fail("no matching function template for specialization");
    CallCandidate *winner = choices;
    for (CallCandidate *c = choices->next; c; c = c->next)
        if (covers(winner->source->parameters, c->source->parameters, operands) &&
            !covers(c->source->parameters, winner->source->parameters, operands)) winner = c;
    for (CallCandidate *c = choices; c; c = c->next)
        if (c != winner && (!covers(c->source->parameters, winner->source->parameters, operands) ||
            covers(winner->source->parameters, c->source->parameters, operands)))
            return fail("ambiguous function specialization");
    tok = open;
    lexer = parameters;
    primary = winner->source;
    FunctionBinding args = winner->binding;
    Symbol *sym = lookup(args.unique);
    if (sym && !sym->specialization) return fail("specialization after instantiation");
    if (!sym) {
        sym = substitute_function(primary, &args, true);
        if (!sym) return false;
        sym->specialization = true;
        sym->is_constexpr = constant;
        sym->is_inline = false;
    }
    if (!declarator(result, args.unique, nullptr, false, 0, false, false, false, false,
                    constant, shared || constant, false, ref, false, false, false, rv)) return false;
    return lookup(args.unique) == sym || fail("specialization does not match function template");
}

bool Parser::fixed_type_case(Generic *prior, Generic *g, bool first) {
    g->case_first = first;
    g->case_type = type_id(&g->case_reference, &g->case_rvalue);
    if (!g->case_type) return false;
    for (Generic *c = prior->type_cases; c; c = c->next_case)
        if (c->case_first == first && c->case_reference == g->case_reference &&
            c->case_rvalue == g->case_rvalue && same_type(c->case_type, g->case_type))
            return fail("duplicate type partial specialization");
    g->next_case = prior->type_cases;
    prior->type_cases = g;
    return true;
}

bool Parser::type_parameters(Generic *g) {
    TypeParameter **tail = &g->extra_types;
    int index = 2;
    while (take(",")) {
        if (!take("class") && !take("typename")) return fail("expected trailing type parameter");
        if (++index > 256) return fail("too many template parameters");
        if (index == 3 && take("...")) {
            if (identifier()) {
                if (same(tok, g->parameter) || same(tok, g->second)) return fail("repeated template parameter");
                g->pack = tok;
                next();
            } else g->pack = {TK_WORD, tok.at, "$types", 6};
            return true;
        }
        Token name = tok;
        if (identifier()) {
            if (same(name, g->parameter) || same(name, g->second)) return fail("repeated template parameter");
            for (TypeParameter *t = g->extra_types; t; t = t->next)
                if (same(t->name, name)) return fail("repeated template parameter");
            next();
        } else if (is(",") || is(">") || is("=")) {
            name = {TK_WORD, tok.at, "$unnamed", 8};
            if (!value_key(&name, index, nullptr)) return false;
        } else return fail("expected template parameter name");
        *tail = (TypeParameter *)unit->persistent.alloc(sizeof(TypeParameter));
        if (!*tail) return fail("out of memory");
        (*tail)->name = name;
        if (!save_default(&(*tail)->fallback, g)) return false;
        tail = &(*tail)->next;
    }
    return true;
}

bool Parser::trailing_defaults(Generic *g) {
    if (g->first_default && g->second.length && !g->second_default)
        return fail("missing trailing template default");
    bool required = g->second_default != nullptr;
    for (TypeParameter *t = g->extra_types; t; t = t->next) {
        if (required && !t->fallback) return fail("missing trailing template default");
        required = t->fallback != nullptr;
    }
    return true;
}

// The list starts at the second type. During default substitution it
// contains just the prefix preceding the parameter being initialized.
bool Parser::bind_types(Generic *g, PackItem *types) {
    Token name = g->second;
    TypeParameter *t = g->extra_types;
    for (PackItem *p = types; p; p = p->next) {
        if (!type_alias(name, p->type, p->reference, p->rvalue)) return false;
        if (!p->next) break;
        if (!t) return fail("inconsistent template argument count");
        name = t->name;
        t = t->next;
    }
    return true;
}

bool Parser::generic_definition(Type *owner, int access) {
    if (!take("<")) return fail("expected template parameter list");
    Generic *g = (Generic *)unit->persistent.alloc(sizeof(Generic));
    if (!g) return fail("out of memory");
    g->owner = owner;
    if (owner) {
        g->enclosing = instantiating;
        g->enclosing_items = pack;
        g->enclosing_count = pack_size;
    }
    g->access = access;
    if (take(">")) {
        if (owner) return fail("explicit specialization in class scope");
        if (!is("class") && !is("struct") && !is("union")) return function_specialization();
        // A full specialization is a concrete class. Parse its body now,
        // even when the program never refers to this particular type.
        g->first = tok;
        g->cursor = lexer;
        g->area = area;
        g->captured = aliases;
        g->captured_values = enumerators;
        if (!take("class") && !take("struct") && !take("union")) return fail("expected class specialization");
        Generic *primary = generic(tok);
        if (!primary || primary->alias_template) return fail("unknown primary class template");
        if (matches(primary->first, "union") != matches(g->first, "union"))
            return fail("union specialization tag mismatch");
        g->name = tok;
        g->name_end = lexer.offset;
        return instantiate(primary, g) != nullptr;
    }
    Token param = {};
    if (take("template")) {
        g->first_pack = true;
        if (!template_pack_head(g)) return false;
        param = g->pack;
    } else if (!take("class") && !take("typename")) {
        g->value_parameter = true;
        if (!value_parameter_type(g, &param)) return false;
    }
    if (!param.length) {
        g->first_pack = take("...");
        param = tok;
        if (identifier()) next();
        else if (is(">") || is(",") || is("=")) param = {TK_WORD, tok.at, "$first", 6};
        else return fail("expected template parameter name");
    }
    g->parameter = param;
    if (g->first_pack) g->pack = param;
    if (!save_default(&g->first_default, g)) return false;
    if (g->value_parameter && take(",")) {
        if (g->first_pack) return fail("expected trailing template parameter pack");
        if (take("class") || take("typename")) {
            if (identifier()) {
                if (same(tok, param)) return fail("repeated template parameter");
                g->second = tok;
                next();
            } else if (is(">") || is("=")) g->second = {TK_WORD, tok.at, "$second", 7};
            else return fail("expected type parameter after value");
            if (!save_default(&g->second_default, g)) return false;
            if (take(",")) {
                g->inner_bound_type = base_type();
                if (!g->inner_bound_type || g->inner_bound_type->kind >= FLOAT_TYPE || !identifier() ||
                    same(tok, param) || same(tok, g->second))
                    return fail("expected distinct nested integral parameter");
                g->inner_bound = tok;
                next();
            }
        } else {
            // Each fixed parameter or pack has its own conversion rules.
            Generic *tail = (Generic *)unit->persistent.alloc(sizeof(Generic));
            if (!tail) return fail("out of memory");
            tail->value_parameter = true;
            Token name = {};
            if (parameter_decltype(param)) {
                if (g->value_reference) return fail("dependent reference parameter is unsupported");
                tail->dependent_value = true;
            } else if (!value_parameter_type(tail, &name)) return false;
            bool variadic = !name.length && take("...");
            if (variadic && tail->dependent_value) return fail("dependent value pack is unsupported");
            if (!name.length) {
                if (identifier()) {
                    name = tok;
                    next();
                } else if (is(">") || (!variadic && is("="))) name = {TK_WORD, tok.at, "$tail", 5};
                else return fail("expected second non-type parameter");
            }
            if (same(name, param)) return fail("repeated template parameter");
            g->value_tail = tail;
            if (variadic) g->pack = name;
            else {
                g->second = name;
                if (!save_default(&g->second_default, g)) return false;
            }
        }
    } else if (!g->first_pack && take(",")) {
        if (take("template")) {
            if (!template_pack_head(g)) return false;
        } else {
            g->dependent_value = same(tok, param);
            if (g->dependent_value) {
                next();
                g->dependent_pointer = take("*");
            }
            // In typename T::type N, typename starts a dependent type,
            // while typename U introduces a second type parameter.
            if (is("typename")) {
                Lexer look = lexer;
                Token base, sep;
                if (next_token(&look, &base, &state->error) && same(base, param) &&
                    next_token(&look, &sep, &state->error) && matches(sep, "::")) {
                    g->value_alias = tok;
                    g->alias_cursor = lexer;
                    lexer = look;
                    next();
                    if (!identifier()) return fail("expected dependent type name");
                    Token prefix = {TK_WORD, tok.at, "$T::", 4};
                    if (!combine(&g->alias_pattern, prefix, tok)) return false;
                    next();
                }
            }
            g->extent = g->dependent_value || g->value_alias.length || (!take("class") && !take("typename"));
            if (g->extent && !g->dependent_value && !g->value_alias.length &&
                !value_parameter_type(g, &g->second)) return false;
            bool variadic = false;
            if (!g->second.length) {
                variadic = take("...");
                if (identifier()) {
                    g->second = tok;
                    next();
                } else if (is(">") || is("=") || (!g->extent && !variadic && is(","))) {
                    g->second = {TK_WORD, tok.at, "$second", 7};
                } else return fail("invalid second template parameter");
            }
            if (same(g->second, param)) return fail("repeated template parameter");
            if (variadic) {
                g->pack = g->second;
                g->second = {};
            }
            if (!save_default(&g->second_default, g)) return false;
        }
    }
    if (g->has_other_type() && !g->pack.length && !g->value_parameter && !g->extent &&
        is(",") && !type_parameters(g)) return false;
    if (g->extent && !g->pack.length && take(",")) {
        if ((!take("class") && !take("typename")) || !identifier() ||
            same(tok, param) || same(tok, g->second))
            return fail("expected a distinct type parameter after the bound");
        g->trailing_type = tok;
        next();
    }
    // A following parameter can be deduced from a function parameter
    // list or a class partial specialization argument.
    if (!g->value_parameter && !g->extent && !g->model_pack && g->pack.length && take(",")) {
        if (!g->first_pack && same(tok, g->parameter)) {
            if (!signature_pattern(g, true)) return false;
        } else {
            if (!take("bool") || !identifier() || same(tok, g->parameter) || same(tok, g->second) || same(tok, g->pack))
                return fail("expected a distinct boolean parameter after the type pack");
            g->exception_parameter = tok;
            next();
        }
    }
    if (!expect(">", "expected '>' after template parameters")) return false;
    if (g->inner_bound.length && (owner || (!is("class") && !is("struct") && !is("union"))))
        return fail("expected indexed class partial specialization");
    if (g->trailing_type.length && (is("class") || is("struct") || is("union") || is("using")))
        return fail("expected function template after mixed template parameters");
    if (g->model_pack && !is("class") && !is("struct") && !is("union") && !is("using"))
        return fail("expected class or alias template for template pack");
    if (g->callback_parameter.length && !is("class") && !is("struct") && !is("union"))
        return fail("expected class partial specialization for callback");
    if (g->exception_parameter.length && is("using"))
        return fail("alias templates require a trailing pack");
    g->captured = aliases;
    g->captured_values = enumerators;
    g->first = tok;
    g->area = area;
    g->cursor = lexer;
    if (owner) {
        for (Generic *outer = g->enclosing; outer; outer = outer->enclosing) {
            Token inner[6] = {param, g->second, g->pack, g->exception_parameter, g->callback_parameter, g->trailing_type};
            for (int i = 0; i < 6; ++i) {
                Token n = inner[i];
                if (!n.length || n.text[0] == '$') continue;
                if (same(n, outer->parameter) || (outer->second.length && same(n, outer->second)) ||
                    (outer->pack.length && same(n, outer->pack)))
                    return fail("member template shadows enclosing template parameter");
                for (TypeParameter *p = outer->extra_types; p; p = p->next)
                    if (same(n, p->name)) return fail("member template shadows enclosing template parameter");
            }
            for (TypeParameter *p = g->extra_types; p; p = p->next) {
                if (p->name.text[0] == '$') continue;
                if (same(p->name, outer->parameter) || (outer->second.length && same(p->name, outer->second)) ||
                    (outer->pack.length && same(p->name, outer->pack)))
                    return fail("member template shadows enclosing template parameter");
                for (TypeParameter *t = outer->extra_types; t; t = t->next)
                    if (same(p->name, t->name)) return fail("member template shadows enclosing template parameter");
            }
        }
        if (!is("using") && !is("class") && !is("struct") && !is("union")) return function_template(g);
    }
    Generic **table = owner ? &unit->member_type_templates : &generics;
    if (take("using")) {
        if (!trailing_defaults(g)) return false;
        if (!identifier() || (owner ? !valid_member_type(owner, tok) || member_type_template(owner, tok) :
            !qualify() || generic(tok) || alias(tok) || record(tok) || lookup(tok)))
            return fail("invalid alias template name");
        g->alias_template = true;
        g->name = tok;
        next();
        if (!is("=")) return fail("expected '=' in alias template");
        g->cursor = lexer;
        next();
        if (is(";")) return fail("expected alias type");
        while (!is(";")) {
            if (tok.kind == TK_END || state->error.message) return fail("unterminated alias template");
            next();
        }
        g->next = *table;
        *table = g;
        return semi();
    }
    if (!is("struct") && !is("class") && !is("union")) {
        bool direct = take("explicit");
        Generic *primary = generic(tok);
        if (primary) {
            Lexer look = lexer;
            Token open;
            if (next_token(&look, &open, &state->error) && matches(open, "("))
                return written_guide(primary, g, direct);
        }
        if (direct) return fail("expected deduction guide");
        return function_template(g);
    }
    next();
    // Keep dependent alignment tokens in the saved definition. They can
    // only be evaluated when the template arguments have been bound.
    while (take("alignas")) {
        Lexer end = lexer;
        bool expand = false;
        if (!alignment_end(&end, &expand)) return false;
        lexer = end;
        next();
    }
    if (!identifier() || (owner ? !valid_member_type(owner, tok) : !qualify() || record(tok)))
        return fail("invalid class template name");
    g->name = tok;
    g->name_end = lexer.offset;
    Generic *prior = owner ? member_type_template(owner, tok) : generic(tok);
    if (prior && (prior->imported_type || prior->alias_template || prior->access != access ||
                  matches(prior->first, "union") != matches(g->first, "union")))
        return fail("conflicting class template or access");
    next();
    if (g->inner_bound.length && !is("<")) return fail("expected indexed partial specialization");
    if (g->exception_parameter.length && (!is("<") || !prior || prior->value_parameter ||
        prior->pack.length || prior->second.length || g->first_pack))
        return fail("expected unary type partial specialization after template pack");
    if (g->callback_parameter.length && (!is("<") || !prior || !prior->value_parameter ||
        !prior->automatic_value || prior->auto_pointers > 1 || prior->pack.length || prior->second.length))
        return fail("expected unary auto primary for callback specialization");
    if (take("<")) {
        if (g->exception_parameter.length && !same(tok, g->parameter) && !same(tok, g->second))
            return fail("expected function type for noexcept deduction");
        if (prior && prior->model_pack) return fail("unsupported template pack specialization");
        if (g->extra_types || (prior && prior->extra_types)) return fail("unsupported extended partial specialization");
        if (g->first_default || g->second_default) return fail("default on partial specialization");
        if (g->inner_bound.length || (g->extent && !g->dependent_value && !g->pack.length &&
            !g->automatic_value && g->value_type && !g->value_alias.length)) {
            if (!bounded_specialization(prior, g)) return false;
        } else if (g->model_pack) {
            if (!prior || !prior->first_pack || prior->value_parameter || g->first_pack ||
                !same(tok, g->pack) || prior->applied_case)
                return fail("invalid or duplicate applied template pack specialization");
            next();
            if (!take("<") || !same(tok, g->parameter)) return fail("expected shared type argument");
            next();
            if (!take(">") || !take("...")) return fail("expected applied template pack expansion");
            prior->applied_case = g;
        } else if (g->callback_parameter.length) {
            if (!signature_specialization(prior, g)) return false;
        } else if (prior && !prior->value_parameter && !prior->extent && !prior->pack.length &&
            !g->value_parameter && !g->extent && g->pack.length) {
            if (!prior->second.length && !g->first_pack && (same(tok, param) || same(tok, g->second))) {
                if (!signature_specialization(prior, g)) return false;
            } else if (!nested_specialization(prior, g)) return false;
        } else if (prior && prior->value_parameter && prior->automatic_value && !prior->pack.length &&
            !prior->second.length && g->value_parameter && g->auto_pointers > prior->auto_pointers &&
            !g->pack.length && !g->second.length && same(tok, param)) {
            for (Generic *c = prior->address_cases; c; c = c->next_case)
                if (c->auto_pointers == g->auto_pointers) return fail("duplicate pointer value specialization");
            g->next_case = prior->address_cases;
            prior->address_cases = g;
            next();
        } else if (prior && prior->first_pack && prior->value_parameter && g->value_parameter &&
            !g->pack.length && !g->second.length && same(tok, param)) {
            if (prior->single_value || g->auto_pointers != prior->auto_pointers ||
                g->automatic_value != prior->automatic_value ||
                (!g->automatic_value && !same_type(g->value_type, prior->value_type)))
                return fail("invalid single-value pack specialization");
            prior->single_value = g;
            next();
        } else if (prior && !prior->alias_template && !prior->value_parameter && !prior->second.length &&
                   !prior->pack.length && g->dependent_value && !g->dependent_pointer &&
                   !g->dependent_member && !g->pack.length) {
            // C++17 P0127: the nested template's converted value type or
            // the type of the array bound determines the first parameter.
            Generic *inner = generic(tok);
            if (inner && inner->value_parameter && !inner->pack.length && !inner->second.length &&
                !inner->alias_template) {
                g->wrapper = tok;
                next();
                if (!take("<") || !same(tok, g->second)) return fail("expected nested value parameter");
                next();
                if (is(">>")) {
                    ++tok.text;
                    --tok.length;
                    ++tok.at.column;
                } else if (!expect(">", "expected nested template end")) return false;
            } else {
                g->array_element = stars(base_type());
                if (!g->array_element || !g->array_element->size || !take("[") || !same(tok, g->second))
                    return fail("expected dependent array bound");
                next();
                if (!expect("]", "expected array end")) return false;
            }
            for (Generic *c = prior->deduced_cases; c; c = c->next_case)
                if ((g->wrapper.length && same(c->wrapper, g->wrapper)) ||
                    (g->array_element && c->array_element && same_type(c->array_element, g->array_element)))
                    return fail("duplicate dependent value specialization");
            g->next_case = prior->deduced_cases;
            prior->deduced_cases = g;
        } else if (prior && !prior->value_parameter && !prior->pack.length && !prior->second.length &&
                   g->value_parameter && !g->second.length && !g->pack.length &&
                   (g->value_type == &bool_type || (g->automatic_value && !g->auto_pointers))) {
            bool ref = false, rv = false;
            ExceptionPattern condition = {param, false, nullptr, nullptr};
            g->exception_type = type_id(&ref, &rv, &condition);
            if (!g->exception_type || ref || !condition.matched)
                return fail("expected a function type with a deducible noexcept parameter");
            for (Generic *c = prior->deduced_cases; c; c = c->next_case)
                if (c->exception_type && same_type(c->exception_type, g->exception_type))
                    return fail("duplicate exception specification specialization");
            g->next_case = prior->deduced_cases;
            prior->deduced_cases = g;
        } else if (prior && prior->value_parameter && prior->second.length && g->value_parameter) {
            // Select by a fixed second argument while deducing the index.
            // Keep references separate from the underlying type, as in
            // the primary's specialization key.
            if (prior->automatic_value || !prior->value_type || prior->value_type->kind >= FLOAT_TYPE ||
                g->second.length || g->pack.length || !same(tok, param) ||
                !g->value_type || !same_type(g->value_type, prior->value_type))
                return fail("expected matching integral template parameter");
            next();
            if (!expect(",", "expected fixed type argument")) return false;
            if (!fixed_type_case(prior, g, false)) return false;
        } else if (prior && prior->second.length && !prior->value_parameter && !prior->extent &&
                   !prior->pack.length && !g->second.length && !g->value_parameter && !g->pack.length) {
            // The remaining parameter binds to the argument opposite the fixed one.
            if (!same(tok, param)) {
                if (!fixed_type_case(prior, g, true) || !take(",") || !same(tok, param))
                    return fail("expected type parameter after fixed argument");
                next();
            } else {
                next();
                if (!expect(",", "expected second type argument")) return false;
                if (same(tok, param)) {
                    if (prior->equal_types) return fail("duplicate partial specialization");
                    prior->equal_types = g;
                    next();
                } else if (!fixed_type_case(prior, g, false)) return false;
            }
        } else if (prior && prior->value_parameter && prior->second.length) {
            // A fixed integral value followed by the specialization's type
            // parameter, e.g. Gate<true, T>. Normalize to the primary type.
            if (prior->alias_template || prior->automatic_value || !prior->value_type ||
                prior->value_type->kind >= FLOAT_TYPE || g->value_parameter || g->second.length ||
                g->pack.length || !template_value(prior, nullptr, false, &g->case_value, nullptr) ||
                !take(",") || !same(tok, param))
                return fail("expected fixed integral argument and type parameter");
            next();
            for (Generic *c = prior->value_cases; c; c = c->next_case)
                if (c->case_value == g->case_value) return fail("duplicate value partial specialization");
            g->next_case = prior->value_cases;
            prior->value_cases = g;
        } else {
            bool read_only = false, vol = false;
            if (!qualifiers(&read_only, &vol)) return false;
            if (!prior || prior->alias_template || g->value_parameter || g->second.length || g->first_pack || !same(tok, param))
                return fail("unsupported class template specialization");
            next();
            if (read_only || vol || !take(",")) {
                if (prior->value_parameter || prior->second.length ||
                    (prior->pack.length && !prior->first_pack) || g->pack.length)
                    return fail("expected unary type template");
                Generic **slot = nullptr;
                if (!qualifiers(&read_only, &vol)) return false;
                if (read_only || vol) slot = &prior->cv_cases[read_only + 2 * vol];
                else if (take("*")) {
                    if (!qualifiers(&read_only, &vol)) return false;
                    slot = &prior->pointer_cases[read_only + 2 * vol];
                } else if (take("&&")) slot = &prior->rvalue_case;
                else if (take("&")) slot = &prior->lvalue_case;
                if (!slot || !is(">")) return fail("unsupported unary partial specialization");
                // A declaration reserves this pattern without completing it.
                // Reuse pending class identities when the definition follows.
                Lexer look = lexer;
                Token after;
                if (!next_token(&look, &after, &state->error)) return false;
                if (matches(after, ";")) {
                    if (!*slot) *slot = g;
                    g->forward = true;
                    next();
                    return semi();
                }
                if (*slot && !(*slot)->forward) return fail("duplicate partial specialization");
                *slot = g;
            } else if (g->pack.length) {
                // X<Head, Tail...> matches every nonempty type list.
                if (!prior->first_pack || prior->value_parameter || prior->nonempty ||
                    g->extent || !same(tok, g->pack)) return fail("invalid pack specialization");
                next();
                if (!expect("...", "expected pack expansion")) return false;
                prior->nonempty = g;
            } else {
                if ((!prior->second.length && !prior->first_pack) || prior->value_parameter ||
                    prior->extent || prior->equal_types || !same(tok, param))
                    return fail("expected repeated template parameter");
                next();
                prior->equal_types = g;
            }
        }
        if (!is(">")) return fail("expected end of specialization");
        g->after_pattern = lexer;
        next();
    } else {
        if (prior) {
            if (!merge_template(g, prior)) return false;
            g->guides = prior->guides;
            g->equal_types = prior->equal_types;
            g->value_cases = prior->value_cases;
            g->type_cases = prior->type_cases;
            g->bounded_cases = prior->bounded_cases;
            g->deduced_cases = prior->deduced_cases;
            g->nested_cases = prior->nested_cases;
            g->signature_cases = prior->signature_cases;
            g->applied_case = prior->applied_case;
            g->address_cases = prior->address_cases;
            g->single_value = prior->single_value;
            g->nonempty = prior->nonempty;
            for (int i = 0; i < 4; ++i) {
                g->pointer_cases[i] = prior->pointer_cases[i];
                g->cv_cases[i] = prior->cv_cases[i];
            }
            g->lvalue_case = prior->lvalue_case;
            g->rvalue_case = prior->rvalue_case;
        }
        if (!trailing_defaults(g)) return false;
        g->next = *table;
        *table = g;
        if (take(";")) {
            g->forward = true;
            return true;
        }
    }
    // The class head is replayed on instantiation, including contextual final.
    take("final");
    // The dependent base list is parsed in the substitution environment.
    if (take(":")) {
        while (!is("{")) {
            if (is(";") || tok.kind == TK_END || state->error.message)
                return fail("expected class template body after base list");
            next();
        }
    }
    g->member_body = lexer;
    if (!expect("{", "expected class template body")) return false;
    int nesting = 1;
    bool member_start = true, direct = false, variadic = false;
    Token inner = {};
    while (nesting) {
        if (tok.kind == TK_END || state->error.message) return fail("unterminated template");
        // A constructor template contributes its own parameter to the
        // fictional guide, but only class arguments enter the result type.
        if (nesting == 1 && member_start && is("template")) {
            Lexer scan = lexer;
            Token part, name;
            if (next_token(&scan, &part, &state->error) && matches(part, "<") &&
                next_token(&scan, &part, &state->error) &&
                (matches(part, "class") || matches(part, "typename")) &&
                next_token(&scan, &name, &state->error)) {
                variadic = matches(name, "...");
                if (variadic && !next_token(&scan, &name, &state->error)) return false;
                if (name.kind == TK_WORD && next_token(&scan, &part, &state->error) && matches(part, ">")) {
                    inner = name;
                    lexer = scan;
                    next();
                    continue;
                }
            }
        }
        // Save constructor headers without instantiating their class or body.
        if (nesting == 1 && member_start && same(tok, g->name)) {
            Lexer look = lexer;
            Token open;
            if (next_token(&look, &open, &state->error) && matches(open, "(")) {
                Guide *guide = (Guide *)unit->persistent.alloc(sizeof(Guide));
                if (!guide) return fail("out of memory");
                *guide = {lexer, nullptr, g->guides, direct, inner, variadic};
                g->guides = guide;
            }
        }
        if (is("{")) ++nesting;
        if (is("}")) --nesting;
        if (nesting == 1) {
            if (is(";") || is("}") || is(":")) {
                member_start = true;
                inner = {};
                variadic = false;
                direct = false;
            } else if (is("explicit")) direct = true;
            else if (!is("constexpr") && !is("inline")) member_start = false;
        }
        next();
    }
    return semi();
}

// A bare overloaded name has no target type in a boolean context. Diagnose
// unambiguously nondependent uses even when the template is never called.
// If an earlier declaration could hide the name, leave lookup to substitution.
bool Parser::template_condition(Generic *g, Lexer start) {
    Lexer look = lexer;
    Token name, end;
    if (!next_token(&look, &name, &state->error)) return false;
    if (matches(name, "constexpr") && !next_token(&look, &name, &state->error)) return false;
    if (!matches(name, "(")) return true;
    if (!next_token(&look, &name, &state->error)) return false;
    while (matches(name, "!"))
        if (!next_token(&look, &name, &state->error)) return false;
    if (name.kind != TK_WORD || same(name, g->parameter) || same(name, g->second)) return true;
    if (!next_token(&look, &end, &state->error)) return false;
    if (!matches(end, ")") && !matches(end, "&&") && !matches(end, "||")) return true;
    Symbol *sym = lookup(name);
    if (!sym || !sym->overload) return true;
    while (start.offset < lexer.offset) {
        Token prior;
        if (!next_token(&start, &prior, &state->error)) return false;
        if (prior.kind == TK_END || same(prior, name)) return true;
    }
    tok = name;
    return fail("overloaded function used as a condition");
}

// A fixed scalar parameter is never a constant when read directly in a
// constexpr scalar or array initializer. Check the outer function scope
// before replay, leaving dependent types and compound expressions alone.
bool Parser::template_constant(Generic *g) {
    Lexer look = lexer;
    Token t;
    if (!next_token(&look, &t, &state->error)) return false;
    bool scalar_type = false;
    while (matches(t, "int") || matches(t, "char") || matches(t, "bool") ||
           matches(t, "char16_t") || matches(t, "char32_t") || matches(t, "wchar_t") ||
           matches(t, "float") || matches(t, "double") || matches(t, "short") ||
           matches(t, "long") || matches(t, "unsigned") || matches(t, "signed") ||
           matches(t, "auto") || matches(t, "const")) {
        if (!matches(t, "const")) scalar_type = true;
        if (!next_token(&look, &t, &state->error)) return false;
    }
    if (!scalar_type || t.kind != TK_WORD) return true;
    if (!next_token(&look, &t, &state->error)) return false;
    while (matches(t, "[")) {
        if (!next_token(&look, &t, &state->error)) return false;
        if (t.kind == TK_DECIMAL && !next_token(&look, &t, &state->error)) return false;
        if (!matches(t, "]")) return true;
        if (!next_token(&look, &t, &state->error)) return false;
    }
    bool equal = matches(t, "=");
    if (equal && !next_token(&look, &t, &state->error)) return false;
    bool braces = matches(t, "{");
    if (!braces && !equal) return true;
    if (braces && !next_token(&look, &t, &state->error)) return false;
    while (t.kind == TK_WORD || t.kind == TK_DECIMAL) {
        Token item = t;
        if (!next_token(&look, &t, &state->error)) return false;
        if (!(braces ? matches(t, "}") || matches(t, ",") : matches(t, ";") || matches(t, ",")))
            return true;
        for (Pattern *p = g->parameters; p; p = p->next) {
            if (p->name.length && same(item, p->name) && p->fixed && !p->pointer &&
                p->fixed->kind < VOID_TYPE) {
                tok = item;
                return fail("function parameter is not a constant initializer");
            }
        }
        if (!braces || !matches(t, ",")) return true;
        if (!next_token(&look, &t, &state->error)) return false;
    }
    return true;
}

static const Operator *operator_token(Token token);

// A conditional expression must be parenthesized when it is used as a
// fold operand. This syntax error does not depend on substitution.
static bool conditional_fold(Lexer look, Diagnostic *error) {
    int level = 0;
    bool conditional = false;
    Token part = {}, prior = {};
    while (next_token(&look, &part, error)) {
        if (part.kind == TK_END || (!level && (matches(part, ")") || matches(part, ";")))) break;
        if (!level && matches(part, "?")) conditional = true;
        if (!level && matches(part, "...") && conditional && operator_token(prior)) return true;
        if (matches(part, "(") || matches(part, "[") || matches(part, "{")) ++level;
        if (matches(part, ")") || matches(part, "]") || matches(part, "}")) --level;
        prior = part;
    }
    return false;
}

// Recognize the trailing pack in List<Ts...>, List<Head, Ts...>
// and Seq<int, I...>. The full parameter type is checked on replay.
bool Parser::nested_pattern(Generic *g, Pattern *p) {
    Generic *container = generic(tok);
    // Box<N> deduces the converted argument stored by the unary class
    // template, independently of the parameter's own cv/ref qualifiers.
    if ((g->value_parameter || g->extent) && !g->pack.length && container &&
        container->value_parameter && !container->pack.length && !container->second.length &&
        !container->alias_template && !container->value_reference) {
        Lexer look = lexer;
        Token angle, param, end;
        if (next_token(&look, &angle, &state->error) && matches(angle, "<") &&
            next_token(&look, &param, &state->error) &&
            ((g->value_parameter && same(param, g->parameter)) ||
             ((g->extent || g->two_values()) && same(param, g->second))) &&
            next_token(&look, &end, &state->error) && matches(end, ">")) {
            if (container->owner && !accessible(container->owner, container->access)) return false;
            p->wrapper = container->imported_type ? container->imported_type : container;
            p->second = g->two_values() && same(param, g->second);
            lexer = look;
            next();
            return true;
        }
    }
    // A parameter such as Cell<T>& names a particular class template,
    // even if it was made visible through a using-declaration.
    if (!g->value_parameter && !g->pack.length && container &&
        !container->alias_template && !container->value_parameter &&
        !container->pack.length && !container->extent && !container->extra_types) {
        Lexer look = lexer;
        Token angle, param, end;
        if (next_token(&look, &angle, &state->error) && matches(angle, "<") &&
            next_token(&look, &param, &state->error) &&
            (same(param, g->parameter) || (g->has_other_type() && same(param, g->other_type()))) &&
            next_token(&look, &end, &state->error)) {
            if (container->second.length) {
                // Pair<T,U> and Pair<U,T> bind both primary arguments.
                Token other;
                if (!g->has_other_type() || !matches(end, ",") ||
                    !next_token(&look, &other, &state->error) ||
                    !same(other, same(param, g->parameter) ? g->other_type() : g->parameter) ||
                    !next_token(&look, &end, &state->error)) return false;
                p->type_pair = true;
            }
            if (!matches(end, ">")) return false;
            p->second = same(param, g->other_type());
            if (container->owner && !accessible(container->owner, container->access)) return false;
            p->wrapper = container->imported_type ? container->imported_type : container;
            lexer = look;
            next();
            return true;
        }
    }
    if (!g->pack.length || !container || !container->pack.length) return false;
    Lexer probe = lexer;
    Token part;
    if (!next_token(&probe, &part, &state->error) || !matches(part, "<")) return false;
    do {
        if (!next_token(&probe, &part, &state->error) || part.kind == TK_END ||
            matches(part, ">") || matches(part, ">>") || matches(part, ";")) return false;
    } while (!same(part, g->pack));
    if (!next_token(&probe, &part, &state->error) || !matches(part, "...")) return false;
    Token first = tok;
    Lexer saved = lexer;
    next();
    if (take("<")) {
        if (!same(tok, g->pack)) {
            p->deduce_head = !g->first_pack && !g->value_parameter && same(tok, g->parameter);
            p->skip_head = container->first_pack;
            if (p->deduce_head) next();
            else if (!base_type()) return false;
            if (!expect(",", "expected template pack after first argument")) return false;
        }
        if (same(tok, g->pack)) {
            next();
            if (!expect("...", "expected nested pack expansion") ||
                !expect(">", "expected end of nested template arguments")) return false;
            p->nested_pack = true;
            if (g->first_pack && container->first_pack && !container->alias_template && !p->skip_head)
                p->wrapper = container->imported_type ? container->imported_type : container;
            return true;
        }
    }
    tok = first;
    lexer = saved;
    return false;
}

static bool same_value_tail(Generic *a, Generic *b) {
    Generic *x = a->value_tail, *y = b->value_tail;
    if (!x || !y) return x == y;
    return x->value_reference == y->value_reference && x->auto_const == y->auto_const &&
           x->automatic_value == y->automatic_value && x->exact_value == y->exact_value &&
           x->auto_pointers == y->auto_pointers && x->dependent_value == y->dependent_value &&
           (x->automatic_value || x->dependent_value || same_type(x->value_type, y->value_type));
}

bool Parser::merge_template(Generic *g, Generic *prior) {
    if (!prior->forward || prior->model_pack != g->model_pack || prior->value_parameter != g->value_parameter ||
        prior->automatic_value != g->automatic_value || prior->exact_value != g->exact_value ||
        prior->value_reference != g->value_reference || prior->auto_const != g->auto_const ||
        prior->auto_pointers != g->auto_pointers ||
        ((prior->alias_pattern.length || g->alias_pattern.length) && !same(prior->alias_pattern, g->alias_pattern)) ||
        prior->dependent_pointer != g->dependent_pointer || prior->dependent_member != g->dependent_member ||
        (!prior->value_type != !g->value_type) ||
        (g->value_type && !same_type(prior->value_type, g->value_type)) ||
        prior->extent != g->extent || prior->dependent_value != g->dependent_value ||
        prior->first_pack != g->first_pack || !prior->pack.length != !g->pack.length ||
        !prior->second.length != !g->second.length || !prior->trailing_type.length != !g->trailing_type.length ||
        !prior->exception_parameter.length != !g->exception_parameter.length)
        return fail("conflicting template declaration");
    if (!same_value_tail(g, prior)) return fail("conflicting trailing template parameter");
    if ((prior->first_default && g->first_default) || (prior->second_default && g->second_default))
        return fail("repeated default template argument");
    if (!g->first_default) g->first_default = prior->first_default;
    if (!g->second_default) g->second_default = prior->second_default;
    TypeParameter *old = prior->extra_types;
    for (TypeParameter *t = g->extra_types; t; t = t->next) {
        if (!old) return fail("conflicting template parameter count");
        if (old->fallback && t->fallback) return fail("repeated default template argument");
        if (!t->fallback) t->fallback = old->fallback;
        old = old->next;
    }
    return !old || fail("conflicting template parameter count");
}

static bool same_template_head(Generic *a, Generic *b) {
    return same_value_tail(a, b) && !a->trailing_type.length == !b->trailing_type.length &&
           !a->exception_parameter.length == !b->exception_parameter.length &&
           a->ellipsis == b->ellipsis && a->value_parameter == b->value_parameter && a->automatic_value == b->automatic_value &&
           a->value_reference == b->value_reference && a->auto_const == b->auto_const &&
           a->exact_value == b->exact_value && a->auto_pointers == b->auto_pointers && a->extent == b->extent &&
           ((!a->result_pattern && !b->result_pattern) || (a->result_pattern && b->result_pattern &&
             same(a->result_pattern->key, b->result_pattern->key))) &&
           ((!a->alias_pattern.length && !b->alias_pattern.length) || same(a->alias_pattern, b->alias_pattern)) &&
           a->dependent_value == b->dependent_value && a->dependent_pointer == b->dependent_pointer &&
           a->dependent_member == b->dependent_member && a->first_pack == b->first_pack &&
           !a->pack.length == !b->pack.length && !a->second.length == !b->second.length &&
           !a->value_type == !b->value_type && (!a->value_type || same_type(a->value_type, b->value_type));
}

static bool matching_pattern(Pattern *a, Pattern *b) {
    while (a && b) {
        if ((!a->condition != !b->condition) || (a->condition && !same(a->condition->key, b->condition->key)) ||
            a->member_class != b->member_class || a->class_parameter != b->class_parameter ||
            a->type_pair != b->type_pair || a->wrapper != b->wrapper || a->dependent != b->dependent || a->second != b->second ||
            a->reference != b->reference || a->forwarding != b->forwarding ||
            a->pointer != b->pointer || ((a->pointer || a->reference || a->member_class || a->class_parameter) &&
                (a->read_only != b->read_only || a->is_volatile != b->is_volatile)) ||
            a->expansion != b->expansion || a->nested_pack != b->nested_pack || a->array_bound != b->array_bound ||
            a->exception_bound != b->exception_bound || a->callback_pack != b->callback_pack ||
            a->callback_noexcept != b->callback_noexcept || a->callback_const != b->callback_const ||
            a->callback_volatile != b->callback_volatile ||
            a->callback_ref != b->callback_ref || a->callback_variadic != b->callback_variadic ||
            (!a->fixed != !b->fixed) || (a->fixed && !same_type(a->fixed, b->fixed))) return false;
        a = a->next;
        b = b->next;
    }
    return !a && !b;
}

// A function template's signature includes its return type. Unlike a
// by-value parameter, a return type keeps its top-level cv-qualification.
static bool matching_result(Generic *a, Generic *b) {
    return a->placeholder_result == b->placeholder_result && a->result.read_only == b->result.read_only &&
           a->result.is_volatile == b->result.is_volatile &&
           matching_pattern(&a->result, &b->result);
}

bool Parser::match_exception(Token parameter) {
    if (!parameter.length || !is("noexcept")) return false;
    Lexer look = lexer;
    Token open, name, end;
    if (!next_token(&look, &open, &state->error) || !matches(open, "(") ||
        !next_token(&look, &name, &state->error) || !same(name, parameter) ||
        !next_token(&look, &end, &state->error) || !matches(end, ")")) return false;
    lexer = look;
    next();
    return true;
}

bool Parser::fixed_callback(Generic *g, Pattern *p) {
    ExceptionPattern condition = {};
    condition.model = g;
    if ((g->value_parameter || g->extent) && !g->pack.length &&
        (g->value_type == &bool_type || (g->automatic_value && !g->auto_pointers)))
        condition.parameter = g->extent ? g->second : g->parameter;
    Type *result = cv_type(p->fixed, p->read_only || p->fixed->read_only, p->is_volatile || p->fixed->is_volatile);
    if (!result) return true;
    p->read_only = p->is_volatile = false;
    p->fixed = callback_signature(result, p->reference, false, false, false, &condition);
    p->exception_bound = condition.matched;
    p->condition = condition.deferred;
    return true;
}

// A grouped pointer or reference followed by a parameter list is a
// callback. Leave (&name)[N] to array-bound deduction.
bool Parser::template_callback(Generic *g, Pattern *p) {
    if (!is("(") || (!p->fixed && (!p->dependent || p->expansion || p->wrapper))) return false;
    Lexer look = lexer;
    Token op, part;
    if (!next_token(&look, &op, &state->error)) return false;
    int owner = 0;
    Type *fixed_owner = nullptr;
    // A parameter written as R(Args) is adjusted to a function pointer.
    // Retain the original cursor so the selected declaration is replayed.
    if (p->fixed && (matches(op, ")") || matches(op, "...") ||
        (op.kind == TK_WORD && !g->pack.length))) return fixed_callback(g, p);
    if (op.kind == TK_WORD && g->pack.length) {
        if (!next_token(&look, &part, &state->error) || !matches(part, "::")) return false;
        if (!g->value_parameter && same(op, g->parameter)) owner = 1;
        else if (g->has_other_type() && same(op, g->other_type())) owner = 2;
        else {
            fixed_owner = record(op);
            if (!fixed_owner) fixed_owner = alias(op);
            if (!fixed_owner || fixed_owner->kind != RECORD) return false;
        }
        if (!next_token(&look, &op, &state->error) || !matches(op, "*")) return false;
    }
    if ((!matches(op, "*") && !matches(op, "&")) ||
        !next_token(&look, &part, &state->error)) return false;
    Token name = {};
    if (part.kind == TK_WORD) {
        name = part;
        if (!next_token(&look, &part, &state->error)) return false;
    }
    if (!matches(part, ")") || !next_token(&look, &part, &state->error) || !matches(part, "("))
        return false;
    lexer = look;
    tok = part;
    p->name = name;
    p->reference = matches(op, "&");
    if (g->pack.length && !g->value_parameter && !g->extent && !p->read_only && !p->is_volatile) {
        Token item;
        if (next_token(&look, &item, &state->error) && same(item, g->pack)) {
            lexer = look;
            next();
            if (!expect("...", "expected callback parameter pack expansion")) return true;
            if (take(",")) {
                if (!expect("...", "expected trailing ellipsis")) return true;
                p->callback_variadic = true;
            } else p->callback_variadic = take("...");
            if (!close()) return true;
            p->callback_pack = true;
            if (owner || fixed_owner) {
                p->class_parameter = owner;
                p->member_class = fixed_owner;
                if (!qualifiers(&p->callback_const, &p->callback_volatile)) return true;
                if (is("&") || is("&&")) {
                    p->callback_ref = is("&") ? 'R' : 'O';
                    next();
                }
            }
            p->exception_bound = match_exception(g->exception_parameter);
            if (!p->exception_bound && !exception_spec(&p->callback_noexcept)) return true;
            return true;
        }
    }
    if (!p->fixed || owner || fixed_owner) {
        fail("expected a callback with a dependent parameter pack");
        return true;
    }
    return fixed_callback(g, p);
}

static bool member_star(Lexer *look, Diagnostic *error);

bool Parser::template_parameters(Generic *g) {
    if (!expect("(", "expected function template parameters")) return false;
    Pattern **tail = &g->parameters;
    bool default_seen = false;
    if (!take(")")) {
        do {
            if (take("...")) {
                g->ellipsis = true;
                break;
            }
            Pattern *p = (Pattern *)unit->persistent.alloc(sizeof(Pattern));
            if (!p) return fail("out of memory");
            if (!qualifiers(&p->read_only, &p->is_volatile)) return false;
            p->expansion = g->pack.length && !g->value_parameter && !g->extent && same(tok, g->pack);
            p->second = g->has_other_type() && same(tok, g->other_type());
            p->dependent = p->expansion || p->second || (!g->value_parameter && same(tok, g->parameter));
            if (p->dependent) next();
            else if (!nested_pattern(g, p)) {
                p->fixed = base_type();
                if (!p->fixed) return false;
            }
            if (!qualifiers(&p->read_only, &p->is_volatile)) return false;
            Lexer probe = lexer;
            if (identifier() && member_star(&probe, &state->error)) {
                if (!g->value_parameter && same(tok, g->parameter)) p->class_parameter = 1;
                else if (g->has_other_type() && same(tok, g->other_type())) p->class_parameter = 2;
                if (p->class_parameter) {
                    lexer = probe;
                    next();
                } else {
                    p->member_class = method_owner();
                    if (!p->member_class) return fail("expected class in member pointer pattern");
                }
            }
            bool callback = template_callback(g, p);
            if (callback) {
                if (state->error.message || (!p->fixed && !p->callback_pack)) return false;
                if (p->name.length && (same(p->name, g->parameter) || same(p->name, g->second) ||
                    same(p->name, g->pack) || same(p->name, g->exception_parameter)))
                    return fail("callback parameter shadows template parameter");
            } else {
                p->array_bound = (g->value_parameter || g->extent) && !g->pack.length &&
                                 !g->dependent_pointer && !g->dependent_member && take("(");
                p->pointer = !p->array_bound && take("*");
                p->forwarding = !p->array_bound && take("&&");
                p->reference = p->forwarding || take("&");
            }
            if (p->expansion) {
                if (!expect("...", "unexpanded type parameter pack")) return false;
                if (identifier()) {
                    if (same(tok, g->pack)) return fail("parameter shadows template pack");
                    g->pack_argument = tok;
                    next();
                }
                if (!is(")")) return fail("expected trailing function parameter pack");
            } else {
                if (!callback && identifier()) {
                    p->name = tok;
                    next();
                }
                if (p->array_bound) {
                    if (!p->reference || !close() || !take("[") ||
                        !same(tok, g->extent ? g->second : g->parameter))
                        return fail("expected array reference with template bound");
                    next();
                    if (!expect("]", "expected end of array bound")) return false;
                }
                if (take("=")) {
                    if (is(",") || is(")")) return fail("missing default argument");
                    int level = 0;
                    while (level || (!is(",") && !is(")"))) {
                        if (tok.kind == TK_END || is(";") || state->error.message)
                            return fail("unterminated template default argument");
                        if (is("(") || is("[") || is("{")) ++level;
                        if ((is(")") || is("]") || is("}")) && --level < 0)
                            return fail("invalid template default argument");
                        next();
                    }
                    p->has_default = true;
                    default_seen = true;
                } else if (default_seen) return fail("missing trailing default argument");
            }
            if (p->name.length && g->trailing_type.length && same(p->name, g->trailing_type))
                return fail("parameter shadows trailing template type");
            *tail = p;
            tail = &p->next;
        } while (take(","));
        if (!close()) return false;
    }
    return true;
}

bool Parser::skip_member_initializers() {
    if (take(":")) {
        do {
            if (!identifier())
                return fail("expected field initializer");
            Lexer end = lexer;
            bool expand = false;
            if (!base_pattern(true, &end, &expand)) return false;
            lexer = end;
            next();
        } while (take(","));
    }
    return true;
}

// C++17 constexpr static members are inline. A redundant out-of-class
// declaration neither instantiates the primary nor allocates new storage.
// Check the original member tokens even if no specialization is ever used.
bool Parser::array_redeclaration(Generic *owner, Generic *head, Type *element) {
    if (owner->forward || owner->alias_template || owner->owner || !same_template_head(owner, head) ||
        head->second.length || (head->pack.length && !head->first_pack) ||
        head->first_default || head->second_default || !element || element->kind >= VOID_TYPE)
        return fail("mismatched template for static array redeclaration");
    next();
    if (!take("<") || !same(tok, head->parameter)) return fail("expected primary template argument");
    next();
    if ((head->first_pack && !take("...")) || !take(">") || !take("::") || !identifier())
        return fail("invalid static array qualifier");
    Token member = tok;
    next();
    if (!take("[") || !take("]") || !is(";")) return fail("expected an uninitialized array redeclaration");

    Lexer scan = owner->member_body, start = scan;
    Token part;
    int nesting = 1;
    bool is_static = false, required = false;
    while (nesting && next_token(&scan, &part, &state->error) && part.kind != TK_END) {
        if (matches(part, "{")) ++nesting;
        if (matches(part, "}")) --nesting;
        if (nesting != 1) continue;
        if (matches(part, ";") || matches(part, "}") || matches(part, ":")) {
            start = scan;
            is_static = required = false;
        } else if (matches(part, "static")) is_static = true;
        else if (matches(part, "constexpr")) required = true;
        else if (is_static && required && same(part, member)) {
            Parser probe = {};
            probe.state = state;
            probe.unit = unit;
            probe.aliases = owner->captured;
            probe.area = owner->area;
            probe.lexer = start;
            probe.next();
            while (probe.take("inline") || probe.take("static") || probe.take("constexpr")) {}
            Type *original = probe.base_type();
            probe.take("const");
            if (!original || !same_unqualified_type(original, element) || !same(probe.tok, member))
                return fail("conflicting static array element type");
            probe.next();
            if (!probe.is("[")) return fail("expected static constexpr array member");
            return semi();
        }
    }
    return fail("missing static constexpr array member");
}

// Capture a qualified type or template-id without binding its arguments.
// Normalize parameter names and nested closing brackets for redeclarations.
bool Parser::save_result(Generic *g) {
    Token first = tok;
    Lexer cursor = lexer;
    Token key = {TK_WORD, tok.at, g->result.read_only ? "K" : "D", 1};
    bool dependent = false, qualified = false;
    bool named = take("typename");
    for (;;) {
        if (!identifier()) return fail("expected return type name");
        int depth = 0, parens = 0;
        do {
            if (tok.kind == TK_END || state->error.message || is(";") || is("{"))
                return fail("unterminated template return type");
            Token part = tok;
            if (same(tok, g->parameter)) part = {TK_WORD, tok.at, "$T", 2};
            else if (same(tok, g->second)) part = {TK_WORD, tok.at, "$U", 2};
            else if (same(tok, g->pack)) part = {TK_WORD, tok.at, "$P", 2};
            else if (same(tok, g->trailing_type)) part = {TK_WORD, tok.at, "$V", 2};
            else if (same(tok, g->exception_parameter)) part = {TK_WORD, tok.at, "$B", 2};
            if (part.text != tok.text) dependent = true;
            if (is("(")) ++parens;
            if (is(")")) --parens;
            if (!parens && is("<")) ++depth;
            if (!parens && is(">")) --depth;
            if (!parens && is(">>")) {
                depth -= 2;
                part.length = 1;
                if (!combine(&key, key, part)) return false;
            }
            if (depth < 0 || parens < 0) return fail("invalid template return type");
            if (!combine(&key, key, part)) return false;
            next();
        } while (depth || is("<"));
        if (!take("::")) break;
        qualified = true;
        take("template");
    }
    if (named && !qualified) return fail("expected qualified type after typename");
    if (!dependent) {
        tok = first;
        lexer = cursor;
        return true;
    }
    ResultPattern *pattern = (ResultPattern *)unit->persistent.alloc(sizeof(ResultPattern));
    if (!pattern) return fail("out of memory");
    *pattern = {first, key, cursor, 0};
    g->result_pattern = pattern;
    return true;
}

// An ordinary member of a class template has no function template
// arguments. Keep the declaration context and bind its enclosing class
// arguments by position, including specializations already seen.
bool Parser::class_member_definition(Generic *head, Generic *primary) {
    if (primary->alias_template || primary->forward || primary->owner || primary->pack.length ||
        primary->value_parameter || primary->extent || !same_template_head(primary, head) ||
        head->first_default || head->second_default || head->placeholder_result)
        return fail("mismatched class template member definition");
    next();
    if (!take("<") || !same(tok, head->parameter)) return fail("expected primary template argument");
    next();
    if (head->second.length) {
        if (!take(",") || !same(tok, head->second)) return fail("expected second template parameter");
        next();
    }
    TypeParameter *original = primary->extra_types;
    for (TypeParameter *p = head->extra_types; p; p = p->next) {
        if (!original || p->fallback || !take(",") || !same(tok, p->name))
            return fail("mismatched class template argument");
        next();
        original = original->next;
    }
    if (original || !take(">") || !take("::") || !identifier())
        return fail("expected class template member");
    head->name = tok;
    head->after_pattern = lexer;
    next();
    head->class_data = head->class_callback || !is("(");
    // Check the member name even if no use requests this specialization.
    Lexer scan = primary->member_body;
    Token part = {};
    int nesting = 1;
    bool declared = false, storage = false;
    while (nesting && next_token(&scan, &part, &state->error) && part.kind != TK_END) {
        if (matches(part, "{")) ++nesting;
        if (matches(part, "}")) --nesting;
        if (nesting == 1 && matches(part, ";")) storage = false;
        if (nesting == 1 && matches(part, "static")) storage = true;
        if (nesting == 1 && same(part, head->name)) {
            Lexer probe = scan;
            Token open;
            if (!next_token(&probe, &open, &state->error)) return false;
            if (head->class_data ? storage && (matches(open, ")") || matches(open, ";") ||
                matches(open, ",") || matches(open, "=") || matches(open, "{")) : matches(open, "(")) {
                declared = true;
                break;
            }
        }
    }
    if (!declared) return fail("undeclared class template member");
    if (head->class_data) {
        for (Generic *m = primary->class_members; m; m = m->next)
            if (m->class_data && same(m->name, head->name)) return fail("duplicate static member definition");
        if (head->class_callback && (!close() || !is("("))) return fail("expected callback parameters");
        // Do not interpret a semicolon inside the lambda body as the end
        // of the declaration. Substitute the initializer only on use.
        nesting = 0;
        while (nesting || !is(";")) {
            if (tok.kind == TK_END || state->error.message) return fail("unterminated static member");
            if (is("(") || is("[") || is("{")) ++nesting;
            if (is(")") || is("]") || is("}")) --nesting;
            if (nesting < 0) return fail("unbalanced static member");
            next();
        }
        next();
    } else {
        if (!take("(")) return fail("expected member function parameters");
        nesting = 1;
        while (nesting) {
            if (tok.kind == TK_END || is(";") || state->error.message)
                return fail("unterminated class template member parameters");
            if (is("(")) ++nesting;
            if (is(")")) --nesting;
            next();
        }
        bool read_only = false, vol = false;
        if (!qualifiers(&read_only, &vol)) return false;
        if (!take("&")) take("&&");
        if (!skip_exception_spec()) return false;
        bool handlers = take("try");
        if (!take("{")) return fail("expected class template member body");
        nesting = 1;
        while (nesting) {
            if (tok.kind == TK_END || state->error.message) return fail("unterminated class template member");
            if (is("{")) ++nesting;
            if (is("}")) --nesting;
            next();
        }
        if (handlers && !skip_handlers()) return false;
    }
    head->next = primary->class_members;
    primary->class_members = head;
    for (ClassArguments *a = unit->class_arguments; a; a = a->next)
        if (a->source == primary && a->primary_instance && !attach_member(head, a)) return false;
    return true;
}

bool Parser::attach_member(Generic *head, ClassArguments *args) {
    if (template_depth >= 32) return fail("excessive member instantiation depth");
    Parser child = {};
    child.unit = unit;
    child.state = state;
    child.names = names;
    child.imports = imports;
    child.area = head->area;
    child.generics = generics;
    child.aliases = head->captured;
    child.enumerators = head->captured_values;
    child.lexical = head;
    child.template_depth = template_depth + 1;
    if (!child.type_alias(head->parameter, args->first, args->reference, args->rvalue)) return false;
    if (args->second) {
        PackItem second = {};
        second.type = args->second;
        second.reference = args->second_ref;
        second.rvalue = args->second_rv;
        second.next = args->extra;
        if (!child.bind_types(head, &second)) return false;
    }
    child.instantiating = args->source;
    child.instance_name = args->key;
    child.tok = head->first;
    child.lexer = head->cursor;
    while (child.take("inline") || child.take("constexpr")) {}
    bool ref = false, rv = false;
    Type *result = child.declaration_type(&ref, &rv);
    if (!result) return false;
    bool read_only = false, vol = false;
    if (head->class_callback && (!child.take("(") || !child.take("*") ||
        !child.qualifiers(&read_only, &vol))) return child.fail("expected qualified callback");
    child.lexer = head->after_pattern;
    child.next();
    if (head->class_data) {
        Type *owner = args->primary_instance;
        child.class_scope = owner;
        if (head->class_callback) {
            if (!child.close()) return false;
            result = child.cv_type(child.callback_signature(result, false, false, ref, rv), read_only, vol);
        } else if (ref) return child.fail("unsupported static reference definition");
        Symbol *member = child.lookup(head->name, owner);
        if (!result || !member || !member->is_static || member->arity >= 0 || member->object_reference ||
            member->defined || member->deferred_body || !same_type(result, member->type))
            return child.fail("conflicting static member definition");
        member->deferred_body = child.save_context(child.lexer, child.tok, 0);
        return member->deferred_body && (!member->body_requested || child.instantiate_member(member));
    }
    if (ref && !(result = child.pointer(result))) return false;
    child.defer_method = true;
    return child.declarator(result, head->name, args->primary_instance, false, 0, false, false,
                            false, false, head->constant_function, true, false, ref, false, false, false, rv) &&
           child.finish_pending();
}

// Save patterns for deduction. Parse each body on first use of its specialization.
bool Parser::function_template(Generic *g) {
    g->function = true;
    bool shared = false, required = false;
    while (is("inline") || is("constexpr") || (g->owner && (is("static") || is("explicit")))) {
        if (g->owner && !g->direct_only && take("explicit")) g->direct_only = true;
        else if (!shared && take("inline")) shared = true;
        else if (!required && take("constexpr")) required = true;
        else if (g->owner && !g->is_static && take("static")) g->is_static = true;
        else return fail("duplicate template specifier");
    }
    g->constant_function = required;
    Pattern *result = &g->result;
    // Constructors and conversion functions start with the owner in
    // an out-of-class definition. Neither has a leading return type.
    if (!g->owner && record(tok)) {
        Lexer scan = lexer;
        Token sep, name, open;
        if (next_token(&scan, &sep, &state->error) && matches(sep, "::") &&
            next_token(&scan, &name, &state->error) && (matches(name, "operator") ||
            (same(name, tok) && next_token(&scan, &open, &state->error) && matches(open, "(")))) {
            g->owner = record(tok);
            g->outside = true;
            class_scope = g->owner;
            next();
            next();
        }
    }
    Lexer lookahead = lexer;
    Token open;
    if (g->owner && is("operator")) {
        if (g->is_static) return fail("static conversion template");
        g->conversion_template = true;
        g->cursor = lexer;
        g->first = tok;
        next();
        if (!qualifiers(&result->read_only, &result->is_volatile)) return false;
        result->second = g->has_other_type() && same(tok, g->other_type());
        result->dependent = result->second || (!g->value_parameter && same(tok, g->parameter));
        if (result->dependent) next();
        else if (!nested_pattern(g, result)) {
            if (is("auto") || exact_placeholder()) return fail("deduced conversion template result");
            result->fixed = base_type();
            if (!result->fixed) return false;
        }
        if (!qualifiers(&result->read_only, &result->is_volatile)) return false;
        result->pointer = take("*");
        result->forwarding = take("&&");
        result->reference = result->forwarding || take("&");
        if (!is("(")) return fail("expected conversion template parameters");
    } else if (g->owner && same(tok, *g->owner->name) &&
        next_token(&lookahead, &open, &state->error) && matches(open, "(")) {
        if (g->is_static) return fail("static constructor template");
        g->constructor = true;
        result->fixed = &void_type;
        g->cursor = lexer;
    } else {
        if (g->direct_only) return fail("explicit requires a constructor");
        if (!qualifiers(&result->read_only, &result->is_volatile)) return false;
        result->second = g->has_other_type() && same(tok, g->other_type());
        result->dependent = result->second || (!g->value_parameter && same(tok, g->parameter));
        for (TypeParameter *p = g->extra_types; p; p = p->next)
            if (same(tok, p->name)) result->dependent = true;
        if (result->dependent) next();
        else if (take("auto") || exact_placeholder()) g->placeholder_result = true;
        else if ((g->value_parameter || g->extent) && parameter_decltype(g->extent ? g->second : g->parameter)) {
            result->dependent = true;
            result->second = g->extent;
        } else {
            if ((is("typename") || generic(tok)) && !save_result(g)) return false;
            if (!g->result_pattern) {
                result->fixed = base_type();
                if (!result->fixed) return false;
            }
        }
        if (!qualifiers(&result->read_only, &result->is_volatile)) return false;
        result->pointer = take("*");
        result->forwarding = take("&&");
        result->reference = result->forwarding || take("&");
        if (g->result_pattern) {
            ResultPattern *pattern = g->result_pattern;
            pattern->end = lexer.offset;
            Token suffix = {TK_WORD, tok.at, result->pointer ? "P" : "_", 1};
            if (!combine(&pattern->key, pattern->key, suffix)) return false;
            suffix.text = result->forwarding ? "O" : result->reference ? "R" : "_";
            if (!combine(&pattern->key, pattern->key, suffix)) return false;
        }
        if (!g->owner && record(tok)) {
            Lexer look = lexer;
            Token sep;
            if (next_token(&look, &sep, &state->error) && matches(sep, "::")) {
                g->owner = record(tok);
                g->outside = true;
                class_scope = g->owner;
                lexer = look;
                next();
            }
        }
    }
    // A grouped declarator places the class qualifier inside (*C<T>::p).
    // Leave ordinary function patterns and constexpr redeclarations alone.
    if (!g->owner && !required && is("(")) {
        Lexer scan = lexer;
        Token marker;
        if (next_token(&scan, &marker, &state->error) && matches(marker, "*")) {
            while (next_token(&scan, &marker, &state->error) &&
                   (matches(marker, "const") || matches(marker, "volatile"))) {}
            if (marker.kind == TK_WORD && generic(marker)) {
                g->class_callback = true;
                lexer = scan;
                tok = marker;
                return class_member_definition(g, generic(tok));
            }
        }
    }
    if (!g->owner && generic(tok)) {
        Lexer scan = lexer;
        Token marker;
        if (next_token(&scan, &marker, &state->error) && matches(marker, "<")) {
            while (next_token(&scan, &marker, &state->error) &&
                   (marker.kind == TK_WORD || matches(marker, ","))) {}
            if (matches(marker, ">") && next_token(&scan, &marker, &state->error) && matches(marker, "::") &&
                next_token(&scan, &marker, &state->error) && marker.kind == TK_WORD &&
                next_token(&scan, &marker, &state->error) &&
                (matches(marker, "(") || (!required && (matches(marker, "=") || matches(marker, "{") ||
                                                         matches(marker, ";")))))
                return class_member_definition(g, generic(tok));
        }
    }
    if (g->extra_types) return fail("unsupported extended function template parameter list");
    if (!g->owner && required && result->fixed && !result->pointer && !result->reference) {
        Generic *container = generic(tok);
        Lexer look = lexer;
        Token angle;
        if (container && next_token(&look, &angle, &state->error) && matches(angle, "<"))
            return array_redeclaration(container, g, result->fixed);
    }
    Token function_name = tok;
    g->name_end = lexer.offset;
    if (g->conversion_template) {
        // Keep the pattern distinct from ordinary $cv$ symbols even
        // when a specialization has the same concrete result.
        function_name = {TK_WORD, tok.at, "$cast", 5};
        if (!function_pattern_key(g, &function_name)) return false;
    } else if (take("operator")) {
        if (tok.kind == TK_QUOTED) {
            if (g->owner || !g->first_pack || !g->value_parameter || g->value_reference ||
                !g->value_type || g->value_type->kind != CHAR_TYPE)
                return fail("expected a char pack for literal operator template");
            g->literal_template = true;
        } else {
            if (g->is_static || is("new") || is("delete"))
                return fail("invalid operator template");
            g->operator_template = true;
        }
        if (!(g->owner ? operator_name(&function_name) : free_operator_name(&function_name)) || !is("("))
            return fail("expected operator template parameter list");
    } else {
        if (!identifier() || (!g->owner && !qualify())) return fail("invalid function template name");
        function_name = tok;
    }
    Symbol *ordinary = lookup(function_name, g->owner);
    if (ordinary && !g->constructor && (ordinary->arity < 0 ||
        (g->owner && !g->outside && ordinary->is_static != g->is_static)))
        return fail("invalid function template name");
    if (g->owner) {
        if (member_alias(g->owner, tok) || member_type_template(g->owner, tok)) return fail("template conflicts with member type");
        for (Field *f = g->owner->fields; f; f = f->next)
            if (same(tok, f->name)) return fail("template conflicts with member field");
    }
    Generic *prior = g->owner ? nullptr : generic(function_name, true);
    if (prior && prior->variable) return fail("conflicting variable template declaration");
    g->overload = prior;
    g->name = function_name;
    if (!g->literal_template && !g->operator_template && !g->conversion_template) next();
    if (is("=") || is("{") || is(";")) {
        if (g->owner || prior || ordinary || g->trailing_type.length) return fail("conflicting variable template declaration");
        if (g->first_default && g->second.length && !g->second_default)
            return fail("missing trailing template default");
        g->variable = true;
        bool assigned = take("=");
        if (is(";") && (assigned || required || g->placeholder_result))
            return fail("expected variable template initializer");
        int braces = 0;
        while (braces || !is(";")) {
            if (tok.kind == TK_END || state->error.message) return fail("unterminated variable template");
            if (is("{")) ++braces;
            if (is("}") && --braces < 0) return fail("unexpected '}' in variable template");
            next();
        }
        g->next = generics;
        generics = g;
        return semi();
    }
    Lexer start = lexer;
    if (!template_parameters(g)) return false;
    if (g->operator_template && !operator_pattern(g)) return false;
    if (g->conversion_template && (g->parameters || g->ellipsis))
        return fail("conversion template cannot take arguments");
    if (g->literal_template && (g->parameters || g->ellipsis))
        return fail("literal operator template cannot have function parameters");
    if (g->exception_parameter.length) {
        Pattern *p = g->parameters;
        while (p && !p->exception_bound) p = p->next;
        if (!p) return fail("undeducible boolean after template pack");
    }
    if (g->owner && !g->is_static && !g->constructor) {
        if (!qualifiers(&g->is_const, &g->is_volatile)) return false;
        if (is("&") || is("&&")) {
            g->ref_qualifier = is("&") ? 'R' : 'O';
            next();
        }
    }
    if (!skip_exception_spec()) return false;
    if (g->constructor && !skip_member_initializers()) return false;
    if (g->constructor && is("->")) return fail("constructor cannot have a return type");
    if (g->conversion_template && is("->")) return fail("conversion template cannot have a trailing result");
    if (!skip_trailing_result()) return false;
    Generic **members = g->conversion_template ? &unit->conversion_templates : &unit->member_templates;
    if (g->outside) {
        class_scope = nullptr;
        for (Generic *m = *members; m; m = m->next) {
            if (m->owner == g->owner && same(m->name, g->name) && m->is_const == g->is_const && m->is_volatile == g->is_volatile &&
                m->ref_qualifier == g->ref_qualifier && same_template_head(g, m) &&
                matching_result(g, m) && matching_pattern(g->parameters, m->parameters)) {
                prior = m;
                break;
            }
        }
        if (!prior || !prior->forward || is(";")) return fail("no matching member template declaration");
        if (prior->constructor != g->constructor) return fail("conflicting constructor template");
        g->access = prior->access;
        g->is_static = prior->is_static;
        g->direct_only = prior->direct_only;
        g->overload = prior->overload;
    }
    // Merge only a matching declaration. Other same-name templates
    // participate independently in deduction and partial ordering.
    while (prior && (prior->replaced || !same_template_head(g, prior) || !matching_result(g, prior) ||
           !matching_pattern(g->parameters, prior->parameters))) prior = prior->overload;
    if (prior) {
        if (!merge_template(g, prior)) return false;
        prior->replaced = true;
        if (g->constant_function != prior->constant_function)
            return fail("conflicting function template signature");
        g->pending_calls = prior->pending_calls;
    }
    if (take("=")) {
        if (prior || g->outside) return fail("deleted function must be the first declaration");
        if (!expect("delete", "expected deleted function template") || !semi()) return false;
    } else if (take(";")) {
        if (g->placeholder_result) return fail("forward declaration requires explicit result");
        g->forward = true;
    } else {
        bool handlers = !g->constructor && take("try");
        if (!expect("{", "expected function template definition")) return false;
        int nesting = 1;
        while (nesting) {
            if (tok.kind == TK_END || state->error.message) return fail("unterminated function template");
            if (g->pack.length && is("(") && conditional_fold(lexer, &state->error))
                return fail("expected cast-expression in fold");
            if (nesting == 1 && is("constexpr") && !template_constant(g)) return false;
            if ((is("if") || is("while") || is("static_assert")) && !template_condition(g, start))
                return false;
            if (is("{")) ++nesting;
            if (is("}")) --nesting;
            next();
        }
        if (handlers && !skip_handlers()) return false;
    }
    if (g->outside) {
        // Keep the declaration's position in the cv/ref overload set.
        g->next = prior->next;
        *prior = *g;
        g = prior;
    } else if (g->owner) {
        for (Generic *other = *members; other; other = other->next) {
            if (other->owner != g->owner || !same(other->name, g->name)) continue;
            if (g->constructor && other->constructor) {
                if (same_template_head(g, other) && matching_pattern(g->parameters, other->parameters))
                    return fail("duplicate constructor template");
                if (!g->overload) g->overload = other;
                continue;
            }
            if (g->is_static != other->is_static)
                return fail("mixed static and non-static member templates are unsupported");
            if (same_template_head(g, other) && matching_result(g, other) &&
                matching_pattern(g->parameters, other->parameters) &&
                ((!other->ref_qualifier != !g->ref_qualifier) ||
                 (other->ref_qualifier == g->ref_qualifier && other->is_const == g->is_const && other->is_volatile == g->is_volatile)))
                return fail("conflicting member function templates");
            if (!g->overload) g->overload = other;
        }
        g->next = *members;
        *members = g;
        return true;
    } else {
        g->next = generics;
        generics = g;
    }
    if (g->forward) return true;
    // Revisit calls made while only the declaration was visible. A
    // definition can rename template parameters, so bind by position.
    for (FunctionBinding *args = g->pending_calls; args; args = args->next) {
        Symbol *sym = lookup(args->unique, g->owner);
        if (sym && !sym->defined && !sym->extern_template && !sym->specialization &&
            !substitute_function(g, args, false)) return false;
    }
    return true;
}

bool Parser::type_key(Type *type, Token *key) {
    if (!type) return fail("unsupported template type");
    Token part = {TK_WORD, tok.at, "P", 1};
    if (type->is_volatile) {
        part.text = "v";
        if (!combine(key, *key, part)) return false;
        part.text = "P";
    }
    if (type->read_only) {
        part.text = "K";
        if (!combine(key, *key, part)) return false;
        part.text = "P";
    }
    if (type->kind == FUNCTION_TYPE) {
        Symbol *sig = type->signature;
        part.text = sig->nonthrowing ? "Q" : "H";
        if (!combine(key, *key, part)) return false;
        if (sig->is_volatile) {
            part.text = "v";
            if (!combine(key, *key, part)) return false;
        }
        if (sig->is_const) {
            part.text = "K";
            if (!combine(key, *key, part)) return false;
        }
        if (sig->ref_qualifier) {
            part.text = sig->ref_qualifier == 'R' ? "L" : "X";
            if (!combine(key, *key, part)) return false;
        }
        part.text = sig->returns_rvalue ? "O" : sig->returns_reference ? "R" : "V";
        if (!combine(key, *key, part) || !type_key(sig->type, key)) return false;
        for (Parameter *p = sig->params; p; p = p->next) {
            part.text = p->rvalue ? "O" : p->reference ? "R" : "V";
            Type *param = p->reference ? p->type->base : qualified_type(p->type, false);
            if (!combine(key, *key, part) || !type_key(param, key)) return false;
        }
        part.text = sig->variadic ? "Z" : "E";
        return combine(key, *key, part);
    }
    if (type->kind == ARRAY) {
        char dimension[9];
        dimension[0] = 'A';
        int count = type->extent;
        for (int i = 0; i < 8; ++i)
            dimension[i + 1] = "0123456789abcdef"[(count >> (i * 4)) & 15];
        part.text = dimension;
        part.length = 9;
        return combine(key, *key, part) && type_key(type->base, key);
    }
    if (type->kind == MEMBER_POINTER) {
        part.text = "M";
        return combine(key, *key, part) && type_key(type->member_of, key) && type_key(type->base, key);
    }
    if (type->kind == POINTER)
        return combine(key, *key, part) && type_key(type->base, key);
    if (type->name) {
        // Length-prefix nominal types so names such as P cannot alias the
        // pointer marker at a boundary between two template arguments.
        char length[9];
        length[0] = 'N';
        for (int i = 0; i < 8; ++i)
            length[i+1] = "0123456789abcdef"[(type->name->length >> (4*i)) & 15];
        part.text = length;
        part.length = 9;
        return combine(key, *key, part) && combine(key, *key, *type->name);
    }
    part.text = &"0123456789ABwsqUFDCVZ"[(int)type->kind];
    return combine(key, *key, part);
}

// Use the converted integral value rather than its source spelling in
// specialization keys. For auto parameters the deduced type is also part
// of the key, so true, 1 and 1L select distinct specializations.
static void integer_key(int64_t value, char *digits) {
    for (int j = 0; j < 16; ++j)
        digits[j] = "0123456789abcdef"[((uint64_t)value >> (j * 4)) & 15];
}

// Keep symbolic addresses out of the integer evaluator. No host address
// enters a specialization key or a target instruction.
static Node *function_operand(Node *arg) {
    // Dereferencing a function pointer produces a designator. When the
    // designator decays again, it still denotes the same symbolic address.
    while (arg->kind == CONVERT && arg->function_designator && arg->type->signature &&
           arg->type == arg->left->type) arg = arg->left;
    return arg;
}

static bool constant_method(Node *n, Symbol **method, int *adjustment = nullptr);

static bool static_address(Node *arg, Symbol **address) {
    arg = function_operand(arg);
    if (arg->kind == VAR && arg->type->signature && arg->constant_address) {
        *address = arg->constant_address->target;
        return true;
    }
    if (arg->kind == VAR && arg->type->kind == NULLPTR_TYPE) {
        *address = nullptr;
        return true;
    }
    if (arg->kind == NUM && !arg->value && !floating(arg->type) && arg->type->kind != MEMBER_POINTER) {
        *address = nullptr;
        return true;
    }
    Node *object = arg->kind == ADDR ? arg->left : arg->type->kind == ARRAY ? arg : nullptr;
    if (!object || object->kind != VAR || !object->symbol || !object->symbol->link_name || object->symbol->literal) return false;
    *address = object->symbol;
    return true;
}

bool Parser::value_key(Token *key, int64_t value, Symbol *address, bool reference) {
    if (reference) {
        Token marker = {TK_WORD, tok.at, "R", 1};
        if (!combine(key, *key, marker)) return false;
    }
    char digits[16];
    integer_key(address ? strlen(address->link_name) : value, digits);
    Token part = {TK_WORD, tok.at, digits, 16};
    if (!combine(key, *key, part)) return false;
    if (!address) return true;
    Token symbol = {TK_WORD, tok.at, address->link_name, strlen(address->link_name)};
    return combine(key, *key, symbol);
}

static int pointer_depth(Type *type) {
    int count = 0;
    while (type && type->kind == POINTER) {
        ++count;
        type = type->base;
    }
    return count;
}

Type *Parser::substituted_value_type(Generic *g, Type *first, bool reference) {
    if (!first || template_depth >= 16) {
        fail("missing type for dependent template parameter");
        return nullptr;
    }
    Parser child = {};
    child.state = state;
    child.unit = unit;
    child.names = names;
    child.generics = generics;
    child.lexical = g;
    child.aliases = g->captured;
    child.enumerators = g->captured_values;
    child.area = g->area;
    child.template_depth = template_depth + 1;
    if (!child.type_alias(g->parameter, first, reference)) return nullptr;
    child.tok = g->value_alias;
    child.lexer = g->alias_cursor;
    Type *type = child.base_type();
    if (!type || (type->kind >= FLOAT_TYPE && type->kind != SCOPED_ENUM && type->kind != NULLPTR_TYPE && type->kind != POINTER && type->kind != MEMBER_POINTER)) {
        fail("invalid substituted non-type parameter");
        return nullptr;
    }
    return qualified_type(type, false);
}

bool Parser::check_deduced_value(Generic *g, Type *first, bool ref, Type *actual) {
    Type *expected = g->automatic_value ? actual : g->value_type;
    if (g->dependent_value) expected = first;
    if (g->value_alias.length) expected = substituted_value_type(g, first, ref);
    if (!expected || !same_type(expected, actual) || g->value_reference || g->auto_pointers ||
        g->dependent_pointer || g->dependent_member || (g->dependent_value && ref))
        return fail("deduced non-type parameter has incompatible type");
    return true;
}

static Type *expression_type(Node *value, bool *reference, bool *rvalue = nullptr);

Type *Parser::template_value(Generic *g, Type *first, bool reference, int64_t *value, Symbol **address, bool *by_ref) {
    Node *arg = expr(11, g->dependent_value ? first : g->value_type);
    if (!arg) return nullptr;
    Type *type = g->dependent_value ? first :
                 g->automatic_value ? qualified_type(arg->type, false) : g->value_type;
    // Each decltype(auto) argument has its own value category, including
    // elements of the same pack. Never modify the shared template head.
    bool bind = g->value_reference;
    if (g->exact_value) {
        bool rvalue = false;
        Type *declared = expression_type(arg, &bind, &rvalue);
        if (rvalue) {
            fail("rvalue reference template argument");
            return nullptr;
        }
        if (!bind && declared->kind != FUNCTION_TYPE) type = qualified_type(declared, false);
    }
    if (by_ref) *by_ref = bind;
    if (bind) {
        if (arg->function_designator) {
            Type *function = arg->type->base;
            if (g->auto_pointers || (!g->automatic_value && !same_type(type, function)) ||
                !address || !static_address(arg, address) || !*address || (*address)->arity < 0) {
                fail("expected a function with matching reference type");
                return nullptr;
            }
            *value = 0;
            return function;
        }
        // The argument denotes storage. Its current value need not be
        // constant and two equal-valued objects remain distinct keys.
        if (!address || arg->kind != VAR || !arg->symbol || !arg->symbol->link_name ||
            arg->symbol->literal || arg->bits || arg->xvalue || arg->symbol->bound_object) {
            fail("expected a complete object with static storage for template reference");
            return nullptr;
        }
        if (g->automatic_value)
            type = qualified_type(arg->type, g->auto_const || arg->type->read_only);
        if (!type || !same_unqualified_type(type, arg->type) ||
            !retains_cv(type, arg->type) || pointer_depth(type) < g->auto_pointers) {
            fail("incompatible reference template argument");
            return nullptr;
        }
        *address = arg->symbol;
        *value = 0;
        return type;
    }
    if (g->value_alias.length) {
        type = substituted_value_type(g, first, reference);
        if (!type) return nullptr;
    }
    if (g->dependent_pointer) type = pointer(first);
    if (g->dependent_member) {
        if (reference) {
            fail("expected class type for member pointer");
            return nullptr;
        }
        type = member_pointer(first, g->value_type);
    }
    if (type && type->kind == NULLPTR_TYPE && !(g->dependent_value && reference)) {
        if ((arg->type->kind != NULLPTR_TYPE && !arg->zero_literal) || !evaluate(arg, value)) {
            fail("expected constant nullptr_t argument");
            return nullptr;
        }
        return type;
    }
    if (type && type->kind == MEMBER_POINTER && !(g->dependent_value && reference)) {
        if (method_pointer(type)) {
            if (!address || !compatible(type, arg->type) ||
                (arg->type->kind != NULLPTR_TYPE &&
                 (arg->type->name != type->name || !constant_method(arg, address)))) {
                fail("expected constant member function pointer");
                return nullptr;
            }
            if (arg->type->kind == NULLPTR_TYPE) {
                if (!evaluate(arg, value)) {
                    fail("expected constant nullptr argument");
                    return nullptr;
                }
                *address = nullptr;
            }
            *value = 0;
            return type;
        }
        if (!compatible(type, arg->type) || !evaluate(arg, value)) {
            fail("expected compatible constant data member pointer");
            return nullptr;
        }
        if (arg->type->kind == NULLPTR_TYPE) *value = -1;
        return type;
    }
    if (g->automatic_value && !g->exact_value && type && type->kind == ARRAY) type = pointer(type->base);
    if (g->auto_pointers && pointer_depth(type) < g->auto_pointers) {
        fail("expected a matching pointer for auto template parameter");
        return nullptr;
    }
    if (type && type->kind == POINTER && !(g->dependent_value && reference)) {
        if (!address || !static_address(arg, address) ||
            (!*address && arg->type->kind != NULLPTR_TYPE && arg->type->kind != POINTER) ||
            !compatible(type, arg->type) ||
            (*address && type->base->kind == RECORD && type->base->name != arg->type->base->name)) {
            fail("expected a compatible static address or nullptr");
            return nullptr;
        }
        *value = 0;
        return type;
    }
    // Fixed enums are valid C++17 non-type arguments. The parameter
    // and argument must name the same enumeration, even for equal bits.
    if (type && enum_type(type)) {
        if ((g->dependent_value && reference) || !compatible(type, arg->type) || !evaluate(arg, value)) {
            fail("expected constant of the declared enum type");
            return nullptr;
        }
        return type;
    }
    // A converted constant expression may use one non-explicit constexpr
    // conversion. Keep its original width until the narrowing check below.
    if (type && type->kind < UNSCOPED_ENUM && arg->type->kind == RECORD &&
        !(g->dependent_value && reference)) {
        arg = scalar(arg, type);
        if (!arg) return nullptr;
    }
    if (arg->type->kind >= FLOAT_TYPE || !evaluate(arg, value)) {
        fail("expected integral constant template argument");
        return nullptr;
    }
    if (!type || (g->dependent_value && reference) || type->kind >= FLOAT_TYPE ||
        narrowed(type, *value) != *value ||
        (type->size == 8 && unsigned_integer(type) != unsigned_integer(arg->type) && *value < 0)) {
        fail("template argument out of range");
        return nullptr;
    }
    return type;
}

static bool lvalue(Node *n);

// A generic lambda's own parameter pack temporarily hides the active
// expansion cursor, but not differently named packs in enclosing scopes.
Closure *Parser::outer_pack(Token name) {
    if (name.kind != TK_WORD || !name.length || pack_name(name)) return nullptr;
    for (Closure *c = active_lambda; c; c = c->parent)
        if (same(name, c->pack_type) || same(name, c->pack_argument)) return c;
    return nullptr;
}

// A pack argument pattern is replayed once per outer pack element.
// Stop at a nested template-id so it can consume its own ellipsis.
PackItem **Parser::read_pack(Generic *g, Type *first, bool ref, PackItem **tail, int *count) {
    do {
        // GCC-compatible internal range primitive for <utility>. Use the
        // target parameter type so a written and a generated list agree.
        if (take("__integer_pack")) {
            Type *element = g->dependent_value ? first : g->value_type;
            int64_t length = 0;
            if (g->value_reference || g->dependent_pointer || g->dependent_member || !element || element->kind >= FLOAT_TYPE || ref || !take("(") ||
                !evaluate(expr(), &length) || !close() || !take("...") ||
                length < 0 || length > 256 - *count ||
                (length && narrowed(element, length - 1) != length - 1)) {
                fail("invalid integer pack range");
                return nullptr;
            }
            for (int i = 0; i < length; ++i) {
                PackItem *item = (PackItem *)unit->persistent.alloc(sizeof(PackItem));
                if (!item) {
                    fail("out of memory");
                    return nullptr;
                }
                item->type = element;
                item->value = i;
                *tail = item;
                tail = &item->next;
                ++*count;
            }
            continue;
        }
        Lexer start = lexer, end = lexer;
        Token begin = tok;
        bool expand = false;
        Closure *source = nullptr;
        if (!expanding && (pack_type.length || pack_argument.length || active_lambda)) {
            Token part = tok;
            int nesting = 0, angles = 0;
            bool models = pack ? pack->model != nullptr : lexical && lexical->model_pack;
            bool found = false, query = false;
            while (part.kind != TK_END) {
                // For M<T>::type..., M is itself the pack. Only skip
                // template arguments after finding this outer expansion.
                if (!nesting && matches(part, "<") && found && models) ++angles;
                else if (!nesting && angles && (matches(part, ">") || matches(part, ">>"))) {
                    angles -= matches(part, ">>") ? 2 : 1;
                    if (angles < 0) break;
                } else if (!nesting && !angles && (matches(part, ",") || matches(part, ">") ||
                           matches(part, ">>") || matches(part, "<") || matches(part, ";"))) break;
                if (!nesting && !angles && matches(part, "...") && !query) {
                    if (!found) {
                        fail("template expansion requires a parameter pack");
                        return nullptr;
                    }
                    expand = true;
                    break;
                }
                Closure *outer = outer_pack(part);
                if (pack_name(part) || outer) {
                    if (found && source != outer) {
                        fail("simultaneous expansion of distinct lambda packs is unsupported");
                        return nullptr;
                    }
                    source = outer;
                    found = true;
                }
                query = matches(part, "sizeof");
                if (matches(part, "(")) ++nesting;
                if (matches(part, ")") && --nesting < 0) break;
                if (!next_token(&end, &part, &state->error)) return nullptr;
            }
        }
        Token old_type = pack_type, old_argument = pack_argument;
        if (expand && source) {
            pack_type = source->pack_type;
            pack_argument = source->pack_argument;
        }
        PackItem *outer = expand ? (source ? source->pack : pack) : nullptr;
        if (!expand || outer) {
            do {
                if (++*count > 256) {
                    fail("template parameter pack too large");
                    return nullptr;
                }
                if (expand) {
                    expanding = outer;
                    lexer = start;
                    tok = begin;
                    if (same(tok, pack_type)) tok = outer->type_name;
                    else if (same(tok, pack_argument)) tok = outer->argument;
                }
                PackItem *item = (PackItem *)unit->persistent.alloc(sizeof(PackItem));
                if (!item) {
                    fail("out of memory");
                    return nullptr;
                }
                if (g->model_pack) {
                    Generic *model = generic(tok);
                    if (!model || model->value_parameter || model->pack.length || model->second.length ||
                        (model->owner && !accessible(model->owner, model->access))) {
                        fail("expected a unary type template argument");
                        return nullptr;
                    }
                    item->model = model->imported_type ? model->imported_type : model;
                    next();
                } else {
                    if (g->value_parameter || g->extent)
                        item->type = template_value(g, first, ref, &item->value, &item->address, &item->reference);
                    else item->type = type_identity(&item->reference, &item->rvalue);
                    if (!item->type) return nullptr;
                }
                if (expand && (!is("...") || lexer.offset != end.offset)) {
                    fail("invalid template pack pattern");
                    return nullptr;
                }
                *tail = item;
                tail = &item->next;
                if (outer) outer = outer->next;
            } while (outer);
        }
        if (expand) {
            expanding = nullptr;
            pack_type = old_type;
            pack_argument = old_argument;
            lexer = end;
            next();
        }
    } while (take(","));
    return tail;
}

bool Parser::pack_key(Generic *g, PackItem *items, Token *unique) {
    Token tag = {TK_WORD, tok.at, "J", 1};
    if (!combine(unique, *unique, tag)) return false;
    if (g->literal_template) {
        // Encode bytes without punctuation so explicit and implicit
        // specializations share a key, including embedded zero bytes.
        size_t size = 0;
        for (PackItem *item = items; item; item = item->next) size += 2;
        if (!size) return true;
        char *text = (char *)unit->persistent.alloc(size);
        if (!text) return fail("out of memory");
        const char *digits = "0123456789abcdef";
        size_t i = 0;
        for (PackItem *item = items; item; item = item->next) {
            unsigned char c = (unsigned char)item->value;
            text[i++] = digits[c >> 4];
            text[i++] = digits[c & 15];
        }
        Token bytes = {TK_WORD, tok.at, text, size};
        return combine(unique, *unique, bytes);
    }
    if (g->model_pack) {
        for (PackItem *item = items; item; item = item->next) {
            Generic *model = item->model;
            if (!model) return fail("missing template argument");
            char digits[16];
            integer_key(model->name.length, digits);
            Token size = {TK_WORD, tok.at, digits, 16};
            Token scope = {TK_WORD, tok.at, model->owner ? "M" : "F", 1};
            if (!combine(unique, *unique, scope) || (model->owner && !type_key(model->owner, unique)) ||
                !combine(unique, *unique, size) || !combine(unique, *unique, model->name)) return false;
        }
        return true;
    }
    // Encode a homogeneous zero-based range by its type and length. This
    // applies to ordinary argument lists too, preserving type identity.
    if (items && !items->address && items->type->kind != POINTER && items->type->kind != MEMBER_POINTER &&
        (g->value_parameter || g->extent)) {
        int length = 0;
        PackItem *part = items;
        while (part && part->value == length && same_type(part->type, items->type)) {
            ++length;
            part = part->next;
        }
        if (!part) {
            char digits[16];
            integer_key(length, digits);
            Token range = {TK_WORD, tok.at, "I", 1};
            Token size = {TK_WORD, tok.at, digits, 4};
            return combine(unique, *unique, range) && type_key(items->type, unique) &&
                   combine(unique, *unique, size);
        }
    }
    for (PackItem *item = items; item; item = item->next) {
        Token marker = {TK_WORD, tok.at, item->rvalue ? "O" : item->reference ? "R" : "V", 1};
        if (!combine(unique, *unique, marker) || !type_key(item->type, unique)) return false;
        if ((g->value_parameter || g->extent) && !value_key(unique, item->value, item->address)) return false;
    }
    return true;
}

bool Parser::bind_pack(Generic *g, PackItem *items, int count) {
    pack_type = g->pack;
    pack_argument = g->pack_argument;
    pack = items;
    pack_size = count;
    int index = 0;
    for (PackItem *item = items; item; item = item->next) {
        char digits[16];
        integer_key(index++, digits);
        Token suffix = {TK_WORD, tok.at, digits, 4};
        Token hidden = {TK_WORD, tok.at, "$arg", 4};
        if (!combine(&item->type_name, g->pack, suffix) ||
            !combine(&item->argument, hidden, suffix)) return false;
        if (g->model_pack) continue;
        if (g->value_parameter || g->extent) {
            Enumerator *e = (Enumerator *)unit->persistent.alloc(sizeof(Enumerator));
            if (!e) return fail("out of memory");
            *e = {item->type_name, item->value, enumerators, item->type, item->address, item->reference};
            enumerators = e;
        } else if (!type_alias(item->type_name, item->type, item->reference, item->rvalue))
            return false;
    }
    return true;
}

// A member specialization uses the ordinary member declarator, including
// its hidden receiver, parameter slots, access checks and deferred body.
bool Parser::member_instance(Generic *g) {
    class_scope = g->owner;
    if (g->conversion_template) {
        next();
        bool ref = false, rv = false;
        Type *target = conversion_target(nullptr, &ref, &rv);
        if (!target || !declarator(target, instance_name, g->owner, true, g->access,
            false, false, false, false, g->constant_function, true, false, ref, false,
            false, g->direct_only, rv)) return false;
        class_scope = nullptr;
        return true;
    }
    if (g->constructor) {
        next();
        if (!declarator(&void_type, instance_name, g->owner, true, g->access, false, false,
                        false, false, g->constant_function, true, false, false, false,
                        false, g->direct_only)) return false;
        class_scope = nullptr;
        return true;
    }
    while (take("inline") || take("static") || take("constexpr")) {}
    bool exact = exact_placeholder(), infer = exact || take("auto");
    bool reference = false, rv = false;
    Type *result = infer ? &void_type : declaration_type(&reference, &rv);
    if (reference && result) result = pointer(result);
    if (g->outside) {
        if (!same(tok, *g->owner->name)) return fail("expected member template owner");
        next();
        if (!expect("::", "expected qualified template name")) return false;
    }
    if (!result) return false;
    if (g->operator_template) {
        Token op = tok;
        if (!take("operator") || !operator_name(&op) || !same(op, g->name))
            return fail("expected matching operator template");
    } else {
        if (!same(tok, instance_name)) return fail("invalid member template result");
        next();
    }
    if (!is("(") || !declarator(result, instance_name, g->owner, true, g->access,
        false, false, false, false, g->constant_function, true, infer, reference, exact,
        g->is_static, false, rv)) return false;
    class_scope = nullptr;
    return true;
}

bool Parser::prepare_function(Parser &child, Generic *g, FunctionBinding *args) {
    child.state = state;
    child.unit = unit;
    child.lexical = g;
    child.aliases = g->captured;
    if (args->type && !child.type_alias(g->parameter, args->type, args->ref, args->rv)) return false;
    if (args->second && !child.type_alias(g->other_type(), args->second, args->second_ref, args->second_rv))
        return false;
    child.enumerators = g->captured_values;
    if (g->pack.length && !child.bind_pack(g, args->items, args->count)) return false;
    if (args->value_type) {
        Enumerator *param = (Enumerator *)unit->persistent.alloc(sizeof(Enumerator));
        if (!param) {
            fail("out of memory");
            return false;
        }
        Token name = g->exception_parameter.length ? g->exception_parameter : g->extent ? g->second : g->parameter;
        *param = {name, args->value, child.enumerators, args->value_type, args->address, args->value_ref};
        child.enumerators = param;
    }
    if (g->two_values() && !child.bind_second_value(g, args->items)) return false;
    child.names = names;
    child.area = g->area;
    child.generics = generics;
    child.instantiating = g;
    child.instance_name = args->unique;
    child.template_depth = template_depth + 1;
    child.lexer = g->cursor;
    child.tok = g->first;
    return true;
}

// Only the immediate result type participates in substitution. Parsing a
// losing candidate's body here would turn unrelated errors into SFINAE.
bool Parser::valid_result(Generic *g, FunctionBinding *args) {
    Parser child = {};
    if (!prepare_function(child, g, args)) return false;
    child.class_scope = g->owner;
    child.tok = g->result_pattern->first;
    child.lexer = g->result_pattern->cursor;
    bool ref = false, rv = false;
    Type *type = child.declaration_type(&ref, &rv);
    if (!type) return false;
    if (child.lexer.offset != g->result_pattern->end ||
        (!ref && (type->kind == ARRAY || type->kind == FUNCTION_TYPE)))
        return child.fail("invalid substituted return type");
    return true;
}

Symbol *Parser::substitute_function(Generic *g, FunctionBinding *args, bool declare) {
    Parser child = {};
    if (!prepare_function(child, g, args)) return nullptr;
    child.declaration_only = declare && !g->variable;
    if (!(g->owner ? child.member_instance(g) : child.top_level()) || !child.finish_pending())
        return nullptr;
    Symbol *sym = lookup(args->unique, g->owner);
    if (!sym || (!sym->defined && !declare)) {
        fail("missing function specialization");
        return nullptr;
    }
    if (!g->variable) sym->internal = sym->defined;
    else if (!sym->internal) sym->is_inline = true;
    return sym;
}

// Ordinary calls, constructors and operators all share the same instance
// cache. Keep one deferred definition per specialization of a declaration.
Symbol *Parser::materialize_function(Generic *g, FunctionBinding *args, Instantiation *request) {
    Symbol *sym = lookup(args->unique, g->owner);
    bool declare = request ? request->external : discarded || (sym && (sym->extern_template || sym->specialization));
    if (g->forward && request && !request->external) {
        fail("missing function template definition");
        return nullptr;
    }
    if (!sym || (!sym->defined && !declare && !g->forward))
        sym = substitute_function(g, args, declare || g->forward);
    if (sym && g->forward && !declare) {
        for (FunctionBinding *p = g->pending_calls; p; p = p->next)
            if (same(p->unique, args->unique)) return sym;
        FunctionBinding *saved = (FunctionBinding *)unit->persistent.alloc(sizeof(FunctionBinding));
        if (!saved) {
            fail("out of memory");
            return nullptr;
        }
        *saved = *args;
        saved->next = g->pending_calls;
        g->pending_calls = saved;
    }
    return sym;
}

Type *Parser::instance_signature(Instantiation *request, bool method) {
    Type *signature = callback_signature(request->result, true, method);
    if (!signature) return nullptr;
    signature->signature->returns_reference = request->reference;
    signature->signature->returns_rvalue = request->rvalue;
    return signature;
}

// Compare the written parameters without the ABI's implicit receiver.
// A temporary view keeps symbol tables and generated parameter slots intact.
static bool matches_instance(Type *signature, Symbol *sym, bool relax = false) {
    if (sym->arity < 0 || sym->is_const != signature->signature->is_const || sym->is_volatile != signature->signature->is_volatile ||
        sym->ref_qualifier != signature->signature->ref_qualifier) return false;
    Symbol visible = *sym;
    if (sym->owner && !sym->is_static) {
        visible.params = visible.params->next;
        --visible.arity;
    }
    Type actual = *signature;
    actual.signature = &visible;
    return relax ? compatible(signature, &actual) : same_type(signature, &actual);
}

bool Parser::explicit_instantiation(bool external) {
    bool overlap = take("union");
    if (overlap || take("class") || take("struct")) {
        if (external) return fail("extern class instantiation unsupported");
        Generic *g = generic(tok);
        if (!g || g->forward || g->alias_template) return fail("expected defined class template");
        Type *type = instantiate(g);
        if (!type || !semi()) return false;
        if (union_type(type) != overlap) return fail("union instantiation tag mismatch");
        for (Symbol *m = unit->symbols; m; m = m->next)
            if (m->owner == type && m->deferred_body && !instantiate_member(m)) return false;
        for (ExplicitClass *item = explicit_classes; item; item = item->next)
            if (item->type == type) return fail("duplicate explicit class instantiation");
        ExplicitClass *entry = (ExplicitClass *)unit->persistent.alloc(sizeof(ExplicitClass));
        if (!entry) return fail("out of memory");
        *entry = {type, explicit_classes};
        explicit_classes = entry;
        return true;
    }
    Instantiation request = {};
    request.external = external;
    request.result = declaration_type(&request.reference, &request.rvalue);
    // Declarators store reference returns as pointers plus category flags.
    if (request.result && request.reference) request.result = pointer(request.result);
    if (!request.result) return false;
    Generic *primary = generic(tok);
    if (primary || record(tok)) {
        if (primary && primary->alias_template) return fail("expected class template name");
        Type *owner = base_type();
        if (!owner || owner->kind != RECORD || !expect("::", "expected member name")) return false;
        bool dependent = take("template");
        if (!identifier()) return fail("expected member name");
        Token name = tok;
        Generic *method = member_template(owner, name);
        next();
        if (method) return template_call(method, &request) && semi();
        if (!primary || dependent || external) return fail("expected member template");
        Type *signature = instance_signature(&request, true);
        if (!signature || !semi()) return false;
        for (Symbol *s = lookup(name, owner); s; s = s->overload) {
            if (!matches_instance(signature, s)) continue;
            if (!s->defined || s->explicit_definition)
                return fail("missing or repeated member definition");
            s->explicit_definition = true;
            return true;
        }
        return fail("no matching member for explicit instantiation");
    }
    Generic *g = generic(tok, true);
    if (!g || g->variable) return fail("expected function template");
    return template_call(g, &request) && semi();
}

// With two fixed values and no pack, items holds exactly one typed
// argument. Its name is bound directly, without any pack expansion.
PackItem *Parser::second_value(Generic *g, bool omitted, Type *first, int64_t number, Symbol *target, bool target_ref) {
    PackItem *arg = (PackItem *)unit->persistent.alloc(sizeof(PackItem));
    if (!arg) {
        fail("out of memory");
        return nullptr;
    }
    if (omitted)
        arg->type = default_argument(g->second_default, nullptr, false, false, &arg->reference, nullptr,
                                     &arg->value, &arg->address, first, number, target, target_ref);
    else arg->type = template_value(g->value_tail, first, false, &arg->value, &arg->address, &arg->reference);
    return arg->type ? arg : nullptr;
}

bool Parser::bind_second_value(Generic *g, PackItem *item) {
    if (!item || item->next) return fail("expected a second template value");
    Enumerator *e = (Enumerator *)unit->persistent.alloc(sizeof(Enumerator));
    if (!e) return fail("out of memory");
    *e = {g->second, item->value, enumerators, item->type, item->address, item->reference};
    enumerators = e;
    return true;
}

bool Parser::explicit_arguments(Generic *g, FunctionBinding *args) {
    Type *type = nullptr, *second = nullptr;
    Type *value_type = nullptr;
    int64_t value = 0;
    Symbol *address = nullptr;
    bool value_ref = false;
    bool ref = false, second_ref = false, rv = false, second_rv = false;
    PackItem *items = nullptr;
    PackItem **append = &items;
    int count = 0;
    if (take("<")) {
        if (!g->first_pack && !is(">") && !is(">>") && !g->value_parameter) {
            type = type_identity(&ref, &rv);
            if (!type) return false;
        }
        if (g->value_tail && g->pack.length && !is(">") && !is(">>")) {
            value_type = template_value(g, type, ref, &value, &address, &value_ref);
            if (!value_type) return false;
        }
        if (g->pack.length && g->has_other_type() && !g->extent && take(",")) {
            second = type_identity(&second_ref, &second_rv);
            if (!second) return false;
        }
        if (g->pack.length && (g->first_pack ? !is(">") && !is(">>") : take(","))) {
            ++template_depth;
            append = read_pack(g->value_tail ? g->value_tail : g, type, ref, append, &count);
            --template_depth;
            if (!append) return false;
        } else if (!g->pack.length && ((g->value_parameter && !is(">") && !is(">>")) || (g->second.length && take(",")))) {
            if (g->value_parameter || g->extent) {
                value_type = template_value(g, type, ref, &value, &address, &value_ref);
                if (!value_type) return false;
                if (g->two_values() && take(",")) {
                    items = second_value(g, false, value_type, value, address, value_ref);
                    if (!items) return false;
                } else if (g->has_other_type() && take(",")) {
                    second = type_identity(&second_ref, &second_rv);
                    if (!second) return false;
                }
            } else {
                second = type_identity(&second_ref, &second_rv);
                if (!second) return false;
            }
        }
        if (is(">>")) {
            ++tok.text;
            --tok.length;
            ++tok.at.column;
        } else if (!expect(">", "expected '>' after template argument")) return false;
    } else if (g->variable) return fail("expected variable template arguments");
    *args = {{}, type, second, value_type, ref, rv, second_ref, second_rv,
             items, count, value, address, nullptr, value_ref};
    return true;
}

// Encode the pattern as well as its arguments. For example f<int>(T)
// and f<int>(T*) can both be used in the same translation unit. Declaration
// order and parameter spelling must not affect explicit instantiation keys.
bool Parser::function_pattern_key(Generic *g, Token *key) {
    char head[5];
    head[0] = g->value_parameter ? 'N' : 'T';
    head[1] = g->extent || g->two_values() ? 'N' : g->second.length ? 'T' : '_';
    head[2] = g->trailing_type.length ? 'T' : g->exception_parameter.length ? 'B' : g->first_pack ? 'P' : g->pack.length ? 'p' : '_';
    head[3] = g->value_reference ? (g->auto_const ? 'K' : 'R') :
              g->exact_value ? 'D' : g->automatic_value ? 'A' : '_';
    head[4] = g->dependent_member ? 'M' : g->dependent_pointer ? 'P' : g->dependent_value ? 'V' : '_';
    Token part = {TK_WORD, tok.at, head, 5};
    if (!combine(key, *key, part) || (g->value_type && !type_key(g->value_type, key)) ||
        (g->alias_pattern.length && !combine(key, *key, g->alias_pattern)) ||
        (g->result_pattern && !combine(key, *key, g->result_pattern->key))) return false;
    if (g->auto_pointers && !value_key(key, g->auto_pointers, nullptr)) return false;
    if (g->two_values()) {
        Generic *tail = g->value_tail;
        Token mode = {TK_WORD, tok.at, tail->value_reference ? (tail->auto_const ? "K" : "R") : tail->exact_value ? "D" : tail->dependent_value ? "V" : tail->automatic_value ? "A" : "N", 1};
        if (!combine(key, *key, mode) || (tail->value_type && !type_key(tail->value_type, key)) ||
            (tail->auto_pointers && !value_key(key, tail->auto_pointers, nullptr))) return false;
    }
    if (!g->conversion_template && !g->constructor) {
        Pattern *result = &g->result;
        head[0] = 'R';
        head[1] = g->placeholder_result ? 'A' : result->fixed ? 'F' : result->second ? 'U' : 'T';
        head[2] = result->is_volatile ? (result->read_only ? 'B' : 'V') : result->read_only ? 'K' : '_';
        head[3] = result->pointer ? 'P' : '_';
        head[4] = result->forwarding ? 'O' : result->reference ? 'R' : '_';
        if (!combine(key, *key, part) || (result->fixed && !type_key(result->fixed, key))) return false;
    }
    for (Pattern *p = g->conversion_template ? &g->result : g->parameters; p; p = p->next) {
        head[0] = p->fixed ? 'F' : p->nested_pack ? 'N' : p->type_pair ? (p->second ? 'Y' : 'X') : p->wrapper ? (p->second ? 'W' : 'C') :
                  p->second ? 'U' : 'T';
        head[1] = p->exception_bound ? 'E' : p->array_bound ? 'A' : p->pointer ? 'P' : '_';
        head[2] = p->forwarding ? 'O' : p->reference ? 'R' : '_';
        head[3] = '_';
        if (p->pointer || p->reference || p->member_class || p->class_parameter)
            head[3] = p->is_volatile ? (p->read_only ? 'B' : 'V') : p->read_only ? 'K' : '_';
        head[4] = p->callback_pack ? (p->callback_noexcept ? 'Q' : 'H') : p->expansion ? 'Z' : '_';
        if (!combine(key, *key, part) || (p->fixed && !type_key(p->fixed, key))) return false;
        if (p->member_class || p->class_parameter) {
            Token owner = {TK_WORD, tok.at, p->member_class ? "M" : p->class_parameter == 1 ? "M1" : "M2",
                           p->member_class ? 1u : 2u};
            if (!combine(key, *key, owner) || (p->member_class && !type_key(p->member_class, key))) return false;
        }
        if (p->condition && !combine(key, *key, p->condition->key)) return false;
        if (p->callback_pack && (p->member_class || p->class_parameter || p->callback_variadic)) {
            head[0] = p->callback_volatile ? (p->callback_const ? 'B' : 'V') : p->callback_const ? 'K' : '_';
            head[1] = p->callback_ref ? p->callback_ref : '_';
            head[2] = p->callback_variadic ? 'Z' : '_';
            Token qualifiers = {TK_WORD, tok.at, head, 3};
            if (!combine(key, *key, qualifiers)) return false;
        }
        if (p->wrapper && ((p->wrapper->owner && !type_key(p->wrapper->owner, key)) ||
                           !combine(key, *key, p->wrapper->name))) return false;
    }
    part.text = g->ellipsis ? "Z" : "E";
    part.length = 1;
    return combine(key, *key, part);
}

// Compare the entire function pattern except for the one deduced bit.
// The adjusted signature is a temporary view, never a mutation of a type.
static bool matches_exception_pattern(Type *pattern, Type *actual) {
    if (!actual->signature || pattern->kind != actual->kind) return false;
    Type view = *actual;
    Symbol signature = *actual->signature;
    signature.nonthrowing = false;
    view.signature = &signature;
    return same_type(pattern, &view);
}

// Consume an explicit prefix, or compare the complete pack when an
// earlier argument already bound it. Only by-value parameters lose cv.
bool Parser::signature_pack(Symbol *signature, PackItem **items, int *count, bool bound) {
    for (Parameter *q = signature->params; q; q = q->next) {
        Type *part = q->reference ? q->type->base : qualified_type(q->type, false);
        if (!part) return false;
        if (*items) {
            if ((*items)->reference != q->reference || (*items)->rvalue != q->rvalue ||
                !same_type((*items)->type, part)) return fail("inconsistent callback parameter pack");
        } else {
            if (bound || ++*count > 256) return fail("inconsistent or excessive callback arity");
            *items = (PackItem *)unit->persistent.alloc(sizeof(PackItem));
            if (!*items) return fail("out of memory");
            (*items)->type = part;
            (*items)->reference = q->reference;
            (*items)->rvalue = q->rvalue;
        }
        items = &(*items)->next;
    }
    return !*items || fail("too many callback parameter types");
}

bool Parser::deduce_call(Generic *g, FunctionBinding *args, Node *raw, Parameter *declared, bool taking_address,
                         Symbol *address_type) {
    Type *type = args->type, *second = args->second, *value_type = args->value_type;
    bool ref = args->ref, rv = args->rv, second_ref = args->second_ref, second_rv = args->second_rv;
    int64_t value = args->value;
    Symbol *address = args->address;
    bool value_ref = args->value_ref;
    int count = args->count;
    PackItem *items = args->items;
    PackItem **append = &items;
    while (*append) append = &(*append)->next;
    bool explicit_type = type != nullptr, explicit_second = second != nullptr;
    int array_length = 0;
    bool deduced_value = false, deduced_tail = false;
    bool pack_bound = false;
    int explicit_remaining = args->count;
    // [temp.deduct.conv] compares the result pattern with the requested
    // target. The synthetic argument has no expression value category.
    Pattern *p = g->conversion_template ? &g->result : g->parameters;
    PackItem *specified = items;
    // Explicit instantiation deduces from a function type. Never build
    // a call or apply implicit argument conversions to a declaration.
    Node *arg = raw;
    while (arg || declared) {
        if (!p && arg && g->ellipsis) break;
        if (!p) return fail("invalid function template arguments");
        Type *argument = nullptr;
        bool lval = false;
        if (declared) {
            argument = declared->reference ? declared->type->base : declared->type;
            lval = declared->reference && !declared->rvalue;
            declared = declared->next;
        } else {
            argument = arg->type;
            lval = lvalue(arg);
            arg = arg->next;
        }
        if (p->member_class || p->class_parameter) {
            if (argument->kind != MEMBER_POINTER) return fail("expected pointer to member argument");
            Type *owner = argument->member_of;
            if (p->member_class) {
                if (owner->name != p->member_class->name) return fail("mismatched member pointer class");
            } else {
                Type **slot = p->class_parameter == 1 ? &type : &second;
                if (*slot && ((*slot)->kind != RECORD || (*slot)->name != owner->name ||
                    (p->class_parameter == 1 ? ref : second_ref))) return fail("inconsistent member pointer class");
                *slot = owner;
            }
            argument = argument->base;
        }
        if (p->callback_pack) {
            Symbol *sig = argument->signature;
            if (!sig || sig->variadic != p->callback_variadic || sig->is_const != p->callback_const ||
                sig->is_volatile != p->callback_volatile ||
                sig->ref_qualifier != p->callback_ref || (p->callback_noexcept && !sig->nonthrowing) ||
                ((p->member_class || p->class_parameter) && argument->kind != FUNCTION_TYPE))
                return fail("expected compatible function for callback pack");
            if (p->exception_bound) {
                if (value_type && value != sig->nonthrowing) return fail("inconsistent noexcept deduction");
                value_type = &bool_type;
                value = sig->nonthrowing;
            }
            Type *result = sig->returns_reference ? sig->type->base : sig->type;
            if (p->fixed) {
                if (sig->returns_reference || !same_type(p->fixed, result))
                    return fail("incompatible fixed callback result");
            } else {
                Type **slot = p->second ? &second : &type;
                bool *by_ref = p->second ? &second_ref : &ref;
                bool *by_rv = p->second ? &second_rv : &rv;
                if (*slot && (*by_ref != sig->returns_reference || *by_rv != sig->returns_rvalue ||
                    !same_type(*slot, result))) return fail("inconsistent callback result");
                *slot = result;
                *by_ref = sig->returns_reference;
                *by_rv = sig->returns_rvalue;
            }
            if (!signature_pack(sig, &items, &count, pack_bound)) return false;
            while (*append) append = &(*append)->next;
            pack_bound = true;
            specified = items;
            p = p->next;
            continue;
        }
        if (p->exception_bound && !args->value_type) {
            if (p->reference && argument->kind == POINTER) argument = argument->base;
            if (!p->reference) argument = qualified_type(argument, false);
            if (!argument || !matches_exception_pattern(p->fixed, argument))
                return fail("incompatible callback in noexcept deduction");
            bool flag = argument->signature->nonthrowing;
            if ((value_type && value != flag) || (array_length && array_length != flag))
                return fail("inconsistent noexcept deduction");
            value_type = &bool_type;
            value = flag;
        }
        if (p->array_bound) {
            if (!lval || argument->kind != ARRAY) return fail("expected array lvalue");
            int length = argument->size / argument->base->size;
            if ((array_length && array_length != length) || (value_type && value != length))
                return fail("inconsistent deduced array bounds");
            array_length = length;
            argument = argument->base;
        }
        if (p->wrapper && !p->nested_pack) {
            Type *actual = argument;
            if (p->pointer) {
                if (!pointer_like(actual)) return fail("expected pointer to class template");
                actual = actual->base;
            }
            if (actual->kind != RECORD) return fail("expected class template argument");
            ClassArguments *list = unit->class_arguments;
            while (list && !same(list->key, *actual->name)) list = list->next;
            if (p->wrapper->value_parameter) {
                if (!list || list->source != p->wrapper || !list->value_type ||
                    list->value_type->kind >= FLOAT_TYPE || list->address)
                    return fail("expected integral class template argument");
                if (p->second) {
                    if (items && (items->value != list->value || !same_type(items->type, list->value_type)))
                        return fail("inconsistent trailing class template value");
                    if (!items) {
                        items = (PackItem *)unit->persistent.alloc(sizeof(PackItem));
                        if (!items) return fail("out of memory");
                        items->type = list->value_type;
                        items->value = list->value;
                        deduced_tail = true;
                    }
                } else {
                    if (value_type && (value != list->value || !same_type(value_type, list->value_type)))
                        return fail("inconsistent class template value");
                    if (!value_type) {
                        value_type = list->value_type;
                        value = list->value;
                        deduced_value = true;
                    }
                    if (g->dependent_value && !type) type = value_type;
                }
                p = p->next;
                continue;
            }
            Type **inner = p->second ? &second : &type;
            bool *inner_ref = p->second ? &second_ref : &ref;
            bool *inner_rv = p->second ? &second_rv : &rv;
            if (!list || list->source != p->wrapper || !list->first ||
                (*inner && (*inner_ref != list->reference || *inner_rv != list->rvalue ||
                            !same_type(*inner, list->first))))
                return fail("inconsistent class template argument");
            *inner = list->first;
            *inner_ref = list->reference;
            *inner_rv = list->rvalue;
            if (p->type_pair) {
                inner = p->second ? &type : &second;
                inner_ref = p->second ? &ref : &second_ref;
                inner_rv = p->second ? &rv : &second_rv;
                if (!list->second || (*inner && (*inner_ref != list->second_ref ||
                    *inner_rv != list->second_rv || !same_type(*inner, list->second))))
                    return fail("inconsistent second class template argument");
                *inner = list->second;
                *inner_ref = list->second_ref;
                *inner_rv = list->second_rv;
            }
            p = p->next;
            continue;
        }
        if (p->nested_pack) {
            Type *actual = argument;
            if (p->pointer && actual->kind == POINTER) actual = actual->base;
            if (actual->kind != RECORD) return fail("expected a class template argument");
            ClassArguments *list = unit->class_arguments;
            while (list && !same(list->key, *actual->name)) list = list->next;
            if (!list || !list->has_pack || (p->wrapper && list->source != p->wrapper) ||
                list->source->model_pack || list->values != (g->value_parameter || g->extent))
                return fail("incompatible class template pack");
            PackItem *source = list->items;
            if (p->skip_head && !source) return fail("missing leading class template argument");
            if (p->deduce_head) {
                Type *head = p->skip_head ? source->type : list->first;
                bool head_ref = p->skip_head ? source->reference : list->reference;
                bool head_rv = p->skip_head ? source->rvalue : list->rvalue;
                if (!head || (type && (ref != head_ref || rv != head_rv || !same_type(type, head))))
                    return fail("inconsistent class template head");
                type = head;
                ref = head_ref;
                rv = head_rv;
            }
            if (p->skip_head) source = source->next;
            PackItem *prior = items;
            while (source) {
                if (prior) {
                    if (!same_type(prior->type, source->type) || prior->reference != source->reference ||
                        prior->rvalue != source->rvalue || prior->value != source->value ||
                        prior->address != source->address)
                        return fail("inconsistent class template pack deduction");
                    prior = prior->next;
                } else {
                    PackItem *item = (PackItem *)unit->persistent.alloc(sizeof(PackItem));
                    if (!item) return fail("out of memory");
                    *item = *source;
                    item->next = nullptr;
                    *append = item;
                    append = &item->next;
                    ++count;
                }
                source = source->next;
            }
            if (prior) return fail("too many explicit pack arguments");
            specified = items;
            p = p->next;
            continue;
        }
        if (p->expansion && specified && (!pack_bound || explicit_remaining)) {
            specified = specified->next;
            if (explicit_remaining) --explicit_remaining;
            continue;
        }
        if (p->expansion || (p->dependent && !(p->second ? explicit_second : explicit_type))) {
            Type *part = argument;
            if (!p->reference && part->kind == ARRAY) part = pointer(part->base);
            if (!part) return false;
            if (p->pointer) {
                if (part->kind != POINTER) return fail("expected pointer argument");
                part = part->base;
            }
            if (!p->reference && !p->pointer && !p->member_class && !p->class_parameter)
                part = qualified_type(part, false);
            else if (p->read_only || p->is_volatile)
                part = cv_type(part, !p->read_only && part->read_only, !p->is_volatile && part->is_volatile);
            if (!part) return false;
            bool function_parameter = g->function || (g->constructor_guide && (p->second || p->expansion));
            bool folded = function_parameter && p->forwarding && !p->read_only && !p->is_volatile && !p->pointer && lval;
            if (p->expansion && pack_bound) {
                if (!specified || specified->reference != folded || specified->rvalue ||
                    !same_type(specified->type, part)) return fail("conflicting deduction from callback and arguments");
                specified = specified->next;
                continue;
            }
            if (p->expansion) {
                if (++count > 256) return fail("template parameter pack too large");
                PackItem *item = (PackItem *)unit->persistent.alloc(sizeof(PackItem));
                if (!item) return fail("out of memory");
                item->type = part;
                item->reference = folded;
                *append = item;
                append = &item->next;
                continue;
            }
            Type **binding = p->second ? &second : &type;
            bool *by_ref = p->second ? &second_ref : &ref;
            if (*binding && (*by_ref != folded || !same_type(*binding, part)))
                return fail("inconsistent function template deduction");
            *by_ref = folded;
            *binding = part;
        }
        p = p->next;
    }
    // An ordinary parameter can deduce T before or after int (&)[N].
    // Only fall back to size_t when T has no other deduction source.
    if (array_length && !value_type) {
        if (g->dependent_value && !type) type = &ulong_type;
        value_type = g->dependent_value ? type : g->automatic_value ? &ulong_type : g->value_type;
        if (!value_type || (g->dependent_value && ref) || value_type->kind >= FLOAT_TYPE ||
            narrowed(value_type, array_length) != array_length)
            return fail("invalid deduced array bound type");
        value = array_length;
    }
    // [temp.deduct.funcaddr] uses the whole target function type. A
    // return-only parameter can be supplied by the target before defaults.
    if (address_type && g->result.dependent && !g->placeholder_result) {
        Pattern *result = &g->result;
        Type **slot = result->second ? &second : &type;
        if (!*slot) {
            Type *part = address_type->returns_reference ? address_type->type->base : address_type->type;
            if (result->pointer) {
                if (part->kind != POINTER) return fail("expected pointer result");
                part = part->base;
            }
            if (result->read_only || result->is_volatile)
                part = cv_type(part, !result->read_only && part->read_only, !result->is_volatile && part->is_volatile);
            if (!part) return false;
            *slot = part;
            if (address_type->returns_reference && !result->reference && !result->pointer) {
                if (result->second) {
                    second_ref = true;
                    second_rv = address_type->returns_rvalue;
                } else {
                    ref = true;
                    rv = address_type->returns_rvalue;
                }
            }
        }
    }
    if (taking_address) p = nullptr;
    while (p && p->has_default) p = p->next;
    if (!type && !g->value_parameter && g->first_default) {
        type = default_argument(g->first_default, nullptr, false, false, &ref, &rv);
        if (!type) return false;
    }
    TemplateDefault *fallback = g->value_parameter ? g->first_default : g->second_default;
    if (!value_type && (g->value_parameter || g->extent) && fallback) {
        value_type = default_argument(fallback, type, ref, rv, &value_ref, nullptr, &value, &address);
        if (!value_type) return false;
    }
    // Dependent parameter types may only become known after a later
    // function argument or a default has supplied the first parameter.
    if (deduced_value && !check_deduced_value(g, type, ref, value_type)) return false;
    if (deduced_tail && !check_deduced_value(g->value_tail, value_type, false, items->type)) return false;
    if (g->two_values() && !items) {
        if (!value_type || !g->second_default) return fail("missing second non-type template argument");
        items = second_value(g, true, value_type, value, address, value_ref);
        if (!items) return false;
    }
    if (!second && g->has_other_type() && g->second_default && !g->extent) {
        second = default_argument(g->second_default, type, ref, rv, &second_ref, &second_rv,
                                  nullptr, nullptr, value_type, value, address, value_ref);
        if (!second) return false;
    }
    if ((p && (!p->expansion || specified)) || (g->exception_parameter.length && !value_type) ||
        (!g->first_pack && ((!g->value_parameter && !type) ||
         ((g->value_parameter || (g->extent && !g->pack.length)) && !value_type))) ||
        (g->has_other_type() && !second)) return fail("cannot deduce function template argument");
    Token unique = g->name;
    Token tag = {TK_WORD, tok.at, "fn", 2};
    if (g->owner) {
        if (g->is_volatile) {
            Token vol = {TK_WORD, tok.at, "v", 1};
            if (!combine(&unique, unique, vol)) return false;
        }
        tag.text = g->is_const ? (g->ref_qualifier == 'O' ? "KO" : g->ref_qualifier ? "KR" : "KM") :
                   g->ref_qualifier == 'O' ? "MO" : g->ref_qualifier ? "MR" : "MM";
    }
    Token reference_tag = {TK_WORD, tok.at, rv ? "O" : "R", 1};
    Token second_tag = {TK_WORD, tok.at, second_rv ? "O" : "R", 1};
    if (!combine(&unique, unique, tag) ||
        (!g->variable && !g->conversion_template && !function_pattern_key(g, &unique)) ||
        (ref && !combine(&unique, unique, reference_tag)) ||
        (type && !type_key(type, &unique)) || (second_ref && !combine(&unique, unique, second_tag)) ||
        (second && !type_key(second, &unique))) return false;
    if (value_type) {
        if (!type_key(value_type, &unique) || !value_key(&unique, value, address, value_ref))
            return false;
    }
    if (g->two_values() && (!type_key(items->type, &unique) ||
        !value_key(&unique, items->value, items->address, items->reference))) return false;
    if (g->pack.length && !pack_key(g, items, &unique)) return false;
    *args = {unique, type, second, value_type, ref, rv, second_ref, second_rv,
             items, count, value, address, nullptr, value_ref};
    return !g->result_pattern || valid_result(g, args);
}

// Construct just the type needed for overload ranking. The selected
// specialization will parse its declarator with the original type aliases.
Type *Parser::packed_signature(Pattern *pattern, FunctionBinding *args) {
    Symbol *sig = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
    if (!sig) {
        fail("out of memory");
        return nullptr;
    }
    sig->nonthrowing = pattern->exception_bound ? args->value != 0 : pattern->callback_noexcept;
    sig->is_const = pattern->callback_const;
    sig->is_volatile = pattern->callback_volatile;
    sig->ref_qualifier = pattern->callback_ref;
    sig->variadic = pattern->callback_variadic;
    Type *result = pattern->second ? args->second : args->type;
    sig->returns_reference = !pattern->fixed && (pattern->second ? args->second_ref : args->ref);
    sig->returns_rvalue = !pattern->fixed && (pattern->second ? args->second_rv : args->rv);
    sig->type = pattern->fixed ? pattern->fixed : sig->returns_reference ? pointer(result) : result;
    if (!sig->type) return nullptr;
    PackItem *saved = pack;
    pack = args->items;
    Pattern expansion = {};
    bool ok = expand_parameters(&expansion, &sig->params, &sig->arity);
    pack = saved;
    if (!ok) return nullptr;
    Type *type = function_type(sig);
    // candidate_signature wraps a bare method type in C::* exactly once.
    return !type || pattern->reference || pattern->class_parameter || pattern->member_class ? type : pointer(type);
}

// Form parameter types without replaying a candidate's body. In particular,
// an unselected auto result must never force body instantiation.
bool Parser::candidate_signature(CallCandidate *choice) {
    FunctionBinding *args = &choice->binding;
    Symbol *view = (Symbol *)temporary.alloc(sizeof(Symbol));
    if (!view) return fail("out of memory");
    choice->signature = view;
    view->variadic = choice->source->ellipsis;
    Parameter **tail = &view->params;
    PackItem *item = args->items;
    Pattern *p = choice->source->parameters;
    while (p && (!p->expansion || item)) {
        Type *type = p->fixed;
        bool ref = false, rv = false;
        if (p->nested_pack) {
            if (!p->wrapper) return false;
            type = instantiate(p->wrapper, nullptr, nullptr, nullptr, nullptr, args);
        } else if (p->callback_pack) {
            type = packed_signature(p, args);
        } else if (p->wrapper && p->wrapper->value_parameter) {
            FunctionBinding inner = {};
            inner.value_type = p->second ? args->items->type : args->value_type;
            inner.value = p->second ? args->items->value : args->value;
            if (!inner.value_type) return false;
            type = instantiate(p->wrapper, nullptr, nullptr, nullptr, nullptr, &inner);
        } else if (p->wrapper) {
            // A reference inside Wrapper<int&> belongs to its type argument,
            // independently of the parameter's own reference qualifier.
            FunctionBinding inner = {};
            inner.type = p->second ? args->second : args->type;
            inner.ref = p->second ? args->second_ref : args->ref;
            inner.rv = p->second ? args->second_rv : args->rv;
            if (p->type_pair) {
                inner.second = p->second ? args->type : args->second;
                inner.second_ref = p->second ? args->ref : args->second_ref;
                inner.second_rv = p->second ? args->rv : args->second_rv;
                if (!inner.second) return false;
            }
            if (!inner.type) return false;
            type = instantiate(p->wrapper, nullptr, nullptr, nullptr, nullptr, &inner);
        } else if (p->expansion) {
            type = item->type;
            ref = item->reference;
            rv = item->rvalue;
            item = item->next;
        } else if (p->dependent) {
            type = p->second ? args->second : args->type;
            ref = p->second ? args->second_ref : args->ref;
            rv = p->second ? args->second_rv : args->rv;
        }
        if (!type || (ref && p->pointer)) return false;
        bool nonthrowing = p->exception_bound && args->value;
        if (p->condition && !callback_condition(choice->source, args, p->condition, &nonthrowing)) {
            if (state->error.message && !strcmp(state->error.message, "out of memory")) return false;
            state->error = {};
            return false;
        }
        if (!p->callback_pack && nonthrowing) {
            Symbol *sig = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
            if (!sig) return fail("out of memory");
            *sig = *type->signature;
            sig->nonthrowing = true;
            type = function_type(sig);
            if (!p->reference) type = pointer(type);
            if (!type) return false;
        }
        if ((p->read_only || p->is_volatile) && !ref)
            type = cv_type(type, p->read_only || type->read_only, p->is_volatile || type->is_volatile);
        if (p->member_class || p->class_parameter) {
            Type *owner = p->member_class ? p->member_class :
                          p->class_parameter == 1 ? args->type : args->second;
            if (!owner || owner->kind != RECORD || !type || type->kind == VOID_TYPE || ref) return false;
            type = member_pointer(owner, type);
        }
        if (p->pointer) type = pointer(type);
        if (p->array_bound) {
            if (ref || args->value <= 0 || args->value > 16777216) return false;
            type = bounded_array(type, (int)args->value);
        }
        if (!type || type->kind == VOID_TYPE) return false;
        Parameter *param = (Parameter *)temporary.alloc(sizeof(Parameter));
        if (!param) return fail("out of memory");
        param->reference = p->reference || ref;
        param->rvalue = p->reference ? p->forwarding && (!ref || rv) : rv;
        param->type = param->reference || type->kind == FUNCTION_TYPE ? pointer(type) : type;
        if (!param->type) return false;
        param->has_default = p->has_default;
        *tail = param;
        tail = &param->next;
        ++view->arity;
        if (!p->expansion) p = p->next;
    }
    return true;
}

// Deduce the broader pattern from the narrower one. Each repeated type
// parameter must bind the same symbolic type at every argument position.
static bool covers(Pattern *broad, Pattern *narrow, Node *raw) {
    Pattern *seen[2] = {};
    while (raw) {
        if (!broad || !narrow) return false;
        if (narrow->expansion && !broad->expansion) return false;
        if (broad->array_bound && !narrow->array_bound) return false;
        if (broad->callback_pack && (!narrow->callback_pack ||
            broad->callback_const != narrow->callback_const || broad->callback_volatile != narrow->callback_volatile || broad->callback_ref != narrow->callback_ref ||
            broad->callback_variadic != narrow->callback_variadic)) return false;
        if (broad->callback_noexcept && !narrow->callback_noexcept) return false;
        if (broad->wrapper && (broad->wrapper != narrow->wrapper || broad->type_pair != narrow->type_pair)) return false;
        if (broad->member_class && broad->member_class != narrow->member_class) return false;
        if (broad->class_parameter && !narrow->member_class && !narrow->class_parameter) return false;
        if (broad->pointer && !narrow->pointer) return false;
        if ((broad->pointer || broad->member_class || broad->class_parameter) &&
            ((broad->read_only && !narrow->read_only) || (broad->is_volatile && !narrow->is_volatile))) return false;
        if (broad->reference && narrow->reference) {
            if ((broad->read_only && !narrow->read_only) || (broad->is_volatile && !narrow->is_volatile)) return false;
            if (!broad->forwarding && narrow->forwarding && lvalue(raw)) return false;
        }
        if (broad->fixed) {
            if (!narrow->fixed || broad->pointer != narrow->pointer ||
                !same_type(broad->fixed, narrow->fixed)) return false;
        } else if (!broad->expansion) {
            int index = broad->second ? 1 : 0;
            Pattern *old = seen[index];
            if (old && (old->second != narrow->second || old->wrapper != narrow->wrapper ||
                old->pointer != narrow->pointer ||
                old->expansion || narrow->expansion || !old->fixed != !narrow->fixed ||
                (old->fixed && !same_type(old->fixed, narrow->fixed)))) return false;
            seen[index] = narrow;
        }
        if (!broad->expansion) broad = broad->next;
        if (!narrow->expansion) narrow = narrow->next;
        raw = raw->next;
    }
    return !(narrow && narrow->expansion && !broad);
}

bool Parser::preferred(CallCandidate *a, CallCandidate *b, Node *raw, Node *object) {
    bool tied = true;
    if (better(a->signature, b->signature, object, raw, &tied)) return true;
    if (!tied || !b->source) return false;
    if (!a->source) return true;
    Pattern *left = a->source->parameters, *right = b->source->parameters;
    return covers(right, left, raw) && !covers(left, right, raw);
}

// A deduction guide chooses a specialization. It never emits a function.
bool Parser::written_guide(Generic *primary, Generic *model, bool direct) {
    if (primary->alias_template || primary->owner || ((primary->area.length || area.length) && !same(primary->area, area)))
        return fail("deduction guide must be in the class template scope");
    model->name = tok;
    model->function = true;
    next();
    if (!template_parameters(model) || !expect("->", "expected deduction guide result") ||
        !same(tok, primary->name)) return fail("expected a specialization of this class template");
    Lexer result = lexer;
    next();
    if (!expect("<", "expected deduction guide template arguments")) return false;
    int depth = 1;
    do {
        if (is(";") || is("{") || tok.kind == TK_END) return fail("invalid deduction guide result");
        if (is("<")) ++depth;
        if (is(">")) --depth;
        if (is(">>")) depth -= 2;
        next();
    } while (depth > 0);
    if (depth) return fail("unmatched deduction guide template end");
    if (!semi()) return false;
    for (Guide *other = primary->guides; other; other = other->next)
        if (other->written && same_template_head(model, other->written) &&
            matching_pattern(model->parameters, other->written->parameters))
            return fail("duplicate deduction guide");
    Guide *guide = (Guide *)unit->persistent.alloc(sizeof(Guide));
    if (!guide) return fail("out of memory");
    *guide = {result, model, primary->guides, direct, {}, false};
    primary->guides = guide;
    return true;
}

// Only instantiate a qualifier when the following member has the shape
// of a placeholder. Other template-ids belong to the normal type parser.
static bool nested_placeholder(Lexer scan, bool declaration, Diagnostic *error) {
    Token part;
    if (!next_token(&scan, &part, error)) return false;
    if (matches(part, "<")) {
        int level = 1;
        while (level > 0) {
            if (!next_token(&scan, &part, error) || part.kind == TK_END || matches(part, ";")) return false;
            if (matches(part, "<")) ++level;
            if (matches(part, ">")) --level;
            if (matches(part, ">>")) level -= 2;
        }
        if (level || !next_token(&scan, &part, error)) return false;
    }
    if (!matches(part, "::") || !next_token(&scan, &part, error) || part.kind != TK_WORD ||
        !next_token(&scan, &part, error)) return false;
    return declaration ? part.kind == TK_WORD : matches(part, "(") || matches(part, "{");
}

Generic *Parser::class_placeholder(bool *read_only) {
    Lexer saved = lexer;
    Token first = tok;
    bool prefix = read_only && take("const");
    Generic *g = generic(tok);
    if (nested_placeholder(lexer, read_only != nullptr, &state->error)) {
        Type *outer = g ? instantiate(g) : alias(tok);
        if (!g) {
            if (!outer) outer = record(tok);
            if (outer) next();
        }
        if (outer && take("::")) {
            Type *declaring = member_owner(outer, tok);
            g = member_type_template(declaring, tok);
            if (g && !check_base(outer, declaring)) return nullptr;
        } else g = nullptr;
    }
    if (g && !g->alias_template) {
        next();
        if ((read_only && identifier()) || (!read_only && (is("(") || is("{")))) {
            if (read_only) *read_only = prefix;
            return g;
        }
    }
    lexer = saved;
    tok = first;
    return nullptr;
}

// The copy deduction candidate also matches a unique specialization in
// the base graph. Accessibility is checked when binding the actual source.
Type *Parser::copy_candidate(Generic *g, Type *type, bool *ambiguous) {
    if (type->kind != RECORD) return nullptr;
    for (ClassArguments *a = unit->class_arguments; a; a = a->next)
        if (a->source == g && same(a->key, *type->name)) return qualified_type(type, false);
    Type *result = nullptr;
    for (Field *f = type->fields; f; f = f->next) {
        if (f->name.length) continue;
        Type *base = copy_candidate(g, f->type, ambiguous);
        if (!base) continue;
        if (result && result->name != base->name) *ambiguous = true;
        result = base;
    }
    return result;
}

Type *Parser::guide_result(Generic *g, CallCandidate *choice) {
    FunctionBinding *args = &choice->binding;
    if (!choice->guide->written) return instantiate(g, nullptr, nullptr, nullptr, nullptr, args);
    Generic *model = choice->source;
    Parser child = {};
    child.state = state;
    child.unit = unit;
    child.generics = generics;
    child.names = names;
    child.area = model->area;
    child.aliases = model->captured;
    child.enumerators = model->captured_values;
    child.template_depth = template_depth;
    if (args->type && !child.type_alias(model->parameter, args->type, args->ref, args->rv)) return nullptr;
    if (args->second && !child.type_alias(model->second, args->second, args->second_ref, args->second_rv))
        return nullptr;
    if (model->pack.length && !child.bind_pack(model, args->items, args->count)) return nullptr;
    child.lexer = choice->guide->cursor;
    child.tok = g->name;
    Type *result = child.instantiate(g);
    return result && child.semi() ? result : nullptr;
}

bool Parser::better_guide(CallCandidate *a, CallCandidate *b, Node *args) {
    if (preferred(a, b, args)) return true;
    if (preferred(b, a, args)) return false;
    bool tied = true;
    better(a->signature, b->signature, nullptr, args, &tied);
    if (!tied) return false;
    if (!a->source->parameter.length && b->source->parameter.length) return true;
    if (!a->guide->written != !b->guide->written) return a->guide->written != nullptr;
    return !a->guide->inner.length && b->guide->inner.length;
}

Type *Parser::deduce_class(Generic *g, ClassInit *init, Token *name) {
    if (name) {
        *name = tok;
        next();
        init->copy = take("=");
    }
    init->braces = take("{");
    bool implicit = init->copy && !init->braces;
    if (implicit) {
        init->args = expr();
        if (!init->args) return nullptr;
    } else if (name && !init->braces && is(";")) {
        init->default_init = true;
    } else {
        if (!init->braces && !expect("(", "expected class initializer")) return nullptr;
        if (name && is(")")) {
            fail("deduced class cannot be a function return type");
            return nullptr;
        }
        if (!arguments(&init->args, init->braces ? "}" : ")", nullptr, nullptr)) return nullptr;
    }
    Node *raw = init->args;
    bool ambiguous = false;
    Type *copied = raw && !raw->next ? copy_candidate(g, raw->type, &ambiguous) : nullptr;
    // First consider list candidates with the whole braced list as one
    // argument. Keep the actual nodes untouched until construction.
    Node *list = nullptr;
    CallCandidate *candidates = nullptr, *lists = nullptr;
    bool has_constructor = false;
    for (Guide *guide = g->guides; guide; guide = guide->next) {
        if (!guide->written) has_constructor = true;
        if (implicit && guide->direct_only) continue;
        Generic *model = guide->written;
        if (!model) {
            if (g->value_parameter || g->extent) continue;
            model = (Generic *)temporary.alloc(sizeof(Generic));
            if (!model) {
                fail("out of memory");
                return nullptr;
            }
            *model = *g;
            if (guide->inner.length) {
                if (g->second.length || g->pack.length) continue;
                model->constructor_guide = true;
                if (guide->pack) model->pack = guide->inner;
                else model->second = guide->inner;
            }
            Parser header = {};
            header.unit = unit;
            header.state = state;
            header.aliases = g->captured;
            header.enumerators = g->captured_values;
            header.generics = generics;
            header.names = names;
            header.area = g->area;
            header.lexer = guide->cursor;
            header.next();
            if (!header.template_parameters(model)) {
                if (state->error.message && !strcmp(state->error.message, "out of memory")) return nullptr;
                state->error = {};
                continue;
            }
        }
        Node *input = raw;
        Pattern *first = model->parameters;
        bool use_list = init->braces && raw && !copied && first && first->wrapper &&
                        matches(first->wrapper->name, "std$initializer_list") &&
                        (!first->next || first->next->has_default);
        if (use_list) {
            if (!list) {
                Type *element = deduce(raw, false, false, false);
                if (!element) return nullptr;
                bool uniform = true;
                for (Node *v = raw->next; v; v = v->next) {
                    Type *other = deduce(v, false, false, false);
                    if (!other) return nullptr;
                    if (!same_type(element, other)) uniform = false;
                }
                if (!uniform) continue;
                list = node(NUM);
                if (!list || !(list->type = instantiate(first->wrapper, nullptr, nullptr, nullptr, element)))
                    return nullptr;
            }
            input = list;
        }
        CallCandidate *entry = (CallCandidate *)temporary.alloc(sizeof(CallCandidate));
        if (!entry) {
            fail("out of memory");
            return nullptr;
        }
        entry->source = model;
        entry->guide = guide;
        if (model->parameter.length && !deduce_call(model, &entry->binding, input, nullptr, false)) {
            if (state->error.message && !strcmp(state->error.message, "out of memory")) return nullptr;
            state->error = {};
            continue;
        }
        if (!candidate_signature(entry)) {
            if (state->error.message) return nullptr;
            continue;
        }
        if (!viable(entry->signature, nullptr, input)) continue;
        if (use_list) {
            entry->next = lists;
            lists = entry;
        } else {
            entry->next = candidates;
            candidates = entry;
        }
    }
    if (lists) {
        candidates = lists;
        raw = list;
    }
    if (!candidates && !raw && !has_constructor && !g->value_parameter && !g->extent &&
        (g->first_default || g->first_pack)) {
        FunctionBinding defaults = {};
        if (!deduce_call(g, &defaults, nullptr, nullptr, false)) return nullptr;
        return instantiate(g, nullptr, nullptr, nullptr, nullptr, &defaults);
    }
    CallCandidate *best = candidates;
    for (CallCandidate *c = candidates; c; c = c->next)
        if (c != best && better_guide(c, best, raw)) best = c;
    if (copied && !ambiguous && (!best || (!best->guide->written && copied->name == raw->type->name))) {
        init->args = base_object(raw, copied);
        return init->args ? copied : nullptr;
    }
    if (!best) {
        fail("cannot deduce class template arguments");
        return nullptr;
    }
    for (CallCandidate *c = candidates; c; c = c->next) {
        if (c != best && !better_guide(best, c, raw)) {
            fail("ambiguous class template argument deduction");
            return nullptr;
        }
    }
    if (init->copy && best->guide->direct_only) {
        fail("explicit deduction guide in copy-list-initialization");
        return nullptr;
    }
    return guide_result(g, best);
}

// A function reference, ordinary pointer and member pointer all supply
// the same prototype. The kind of address is checked separately.
static Type *address_signature(Type *expected) {
    if (!expected) return nullptr;
    if (expected->kind == FUNCTION_TYPE) return expected;
    if (method_pointer(expected) || (expected->kind == POINTER && expected->signature)) return expected->base;
    return nullptr;
}

static Symbol *select_address(Symbol *list, Type *expected, bool *ambiguous) {
    Type *signature = address_signature(expected);
    Symbol *match = nullptr;
    for (Symbol *s = list; s; s = s->overload) {
        if (signature && ((s->owner && !s->is_static) != method_pointer(expected) ||
            !matches_instance(signature, s, true))) continue;
        if (match) {
            *ambiguous = true;
            return nullptr;
        }
        match = s;
    }
    return match;
}

// Do not turn a non-selected address into a call, a definition or an
// undefined ELF symbol. The winner's concrete noexcept is checked below.
bool Parser::address_match(CallCandidate *entry, Type *signature) {
    Generic *g = entry->source;
    Symbol *target = signature ? signature->signature : nullptr;
    if (target && (target->is_const != g->is_const || target->is_volatile != g->is_volatile || target->ref_qualifier != g->ref_qualifier ||
                   target->variadic != g->ellipsis)) return false;
    if (!deduce_call(g, &entry->binding, nullptr, target ? target->params : nullptr, true, target))
        return false;
    if (!target) return true;
    if (!candidate_signature(entry)) return false;
    Symbol *view = entry->signature;
    view->is_const = g->is_const;
    view->is_volatile = g->is_volatile;
    view->ref_qualifier = g->ref_qualifier;
    view->nonthrowing = target->nonthrowing;
    if (g->placeholder_result) {
        view->type = target->type;
        view->returns_reference = target->returns_reference;
        view->returns_rvalue = target->returns_rvalue;
    } else {
        Parser child = {};
        if (!prepare_function(child, g, &entry->binding)) return false;
        child.class_scope = g->owner;
        while (child.take("inline") || child.take("static") || child.take("constexpr")) {}
        view->type = child.declaration_type(&view->returns_reference, &view->returns_rvalue);
        if (view->returns_reference) view->type = pointer(view->type);
        if (!view->type) return false;
    }
    Type actual = *signature;
    actual.signature = view;
    return same_type(signature, &actual);
}

static bool more_specific_address(CallCandidate *a, CallCandidate *b, Node *operands) {
    Pattern *left = a->source->parameters, *right = b->source->parameters;
    return covers(right, left, operands) && !covers(left, right, operands);
}

Node *Parser::template_address(CallCandidate *pending_choices, Symbol *ordinary,
                               Type *expected, Type *qualifier) {
    Type *signature = address_signature(expected);
    if (ordinary && signature) {
        bool ambiguous = false;
        Symbol *selected = select_address(ordinary, expected, &ambiguous);
        if (ambiguous) return bad("ambiguous overloaded function address");
        if (selected) return function_address(selected, qualifier);
    }
    CallCandidate *candidates = nullptr;
    while (pending_choices) {
        CallCandidate *entry = pending_choices;
        pending_choices = entry->next;
        Generic *g = entry->source;
        if (signature && (g->owner && !g->is_static) != method_pointer(expected)) continue;
        if (!address_match(entry, signature)) {
            if (state->error.message && !strcmp(state->error.message, "out of memory")) return nullptr;
            state->error = {};
            continue;
        }
        entry->next = candidates;
        candidates = entry;
    }
    if (!candidates) return bad("no matching function template address");
    CallCandidate *winner = candidates;
    if (candidates->next) {
        if (!signature) return bad("ambiguous function template address");
        Node *operands = nullptr;
        Node **tail = &operands;
        for (Parameter *p = signature->signature->params; p; p = p->next) {
            Node *operand = node(p->reference && !p->rvalue ? VAR : NUM);
            if (!operand) return nullptr;
            operand->type = p->reference ? p->type->base : p->type;
            *tail = operand;
            tail = &operand->next;
        }
        for (CallCandidate *c = candidates->next; c; c = c->next)
            if (more_specific_address(c, winner, operands)) winner = c;
        for (CallCandidate *c = candidates; c; c = c->next)
            if (c != winner && !more_specific_address(winner, c, operands))
                return bad("ambiguous function template address");
    }
    Symbol *sym = materialize_function(winner->source, &winner->binding);
    if (!sym) return nullptr;
    if (signature && !matches_instance(signature, sym, true)) return bad("incompatible function template address");
    return function_address(sym, qualifier);
}

// A synthesized get<I> supplies its index and operand directly. It must
// leave the lexer's current token (usually a semicolon or ')') untouched.
Node *Parser::template_call(Generic *g, Instantiation *request, Node *object, int index, Node *argument,
                            Token *spelling, Type *expected, Type *qualifier) {
    if (template_depth >= 16) return bad("template nesting limit exceeded");
    if (!g->owner && index < 0 && !g->literal_template && !g->operator_template) next();
    bool written = index >= 0 || spelling || is("<");
    Node *receiver_arg = g->owner && !g->is_static ? object : nullptr;
    Symbol *ordinary = written || request || g->variable ? nullptr : lookup(g->name, g->owner);
    if (ordinary && (ordinary->block_only || ordinary->arity < 0)) ordinary = nullptr;
    Lexer before = lexer, after = lexer;
    Token first_token = tok, following = tok;
    CallCandidate *pending_choices = nullptr;
    int choices = 0;
    for (Generic *candidate = g; candidate; candidate = candidate->overload) {
        if (candidate->replaced) continue;
        CallCandidate *entry = (CallCandidate *)temporary.alloc(sizeof(CallCandidate));
        if (!entry) return bad("out of memory");
        entry->source = candidate;
        lexer = before;
        tok = first_token;
        if (spelling) {
            PackItem **tail = &entry->binding.items;
            for (size_t i = 0; i < spelling->length; ++i) {
                PackItem *item = (PackItem *)unit->persistent.alloc(sizeof(PackItem));
                if (!item) return bad("out of memory");
                item->type = &char_type;
                item->value = spelling->text[i];
                *tail = item;
                tail = &item->next;
                ++entry->binding.count;
            }
        } else if (index >= 0) {
            Type *target = candidate->automatic_value ? &ulong_type : candidate->value_type;
            if (!candidate->value_parameter || candidate->first_pack || !target ||
                target->kind >= FLOAT_TYPE || narrowed(target, index) != index) continue;
            entry->binding.value_type = target;
            entry->binding.value = index;
        } else if (!explicit_arguments(candidate, &entry->binding)) {
            if (!g->overload || (state->error.message && !strcmp(state->error.message, "out of memory")))
                return nullptr;
            state->error = {};
            continue;
        }
        after = lexer;
        following = tok;
        entry->next = pending_choices;
        pending_choices = entry;
        ++choices;
    }
    if (!pending_choices) return bad("no template accepts these explicit arguments");
    // The last attempted candidate may have rejected the explicit arguments.
    lexer = after;
    tok = following;
    if (!request && !spelling && index < 0 && !g->variable && !is("(") &&
        !matches(g->name, "@ix") && (qualifier || ((!g->owner || g->is_static) &&
        (written || address_signature(expected)))))
        return template_address(pending_choices, ordinary, expected, qualifier);
    Node *raw = argument;
    bool expanded = false;
    Type *signature = nullptr;
    Parameter *declared = nullptr;
    if (request) {
        signature = instance_signature(request, g->owner != nullptr);
        if (!signature) return nullptr;
        declared = signature->signature->params;
    } else if (!spelling && index < 0 && !g->variable) {
        bool subscript = matches(g->name, "@ix") && take("[");
        if (!subscript && !expect("(", "expected template call")) return nullptr;
        if (!arguments(&raw, subscript ? "]" : ")", nullptr, nullptr, &expanded)) return nullptr;
    }
    // Pack expansion makes the call dependent, even when substitution
    // yields zero arguments. A discarded branch never instantiates it.
    if (discarded && expanded && instantiating) return node(NUM);
    bool competing = choices > 1 || ordinary;
    CallCandidate *candidates = nullptr;
    while (pending_choices) {
        CallCandidate *entry = pending_choices;
        pending_choices = entry->next;
        Generic *method = entry->source;
        if (request && method->owner && (method->is_const != signature->signature->is_const || method->is_volatile != signature->signature->is_volatile ||
            method->ref_qualifier != signature->signature->ref_qualifier)) continue;
        if (!deduce_call(entry->source, &entry->binding, raw, declared, false)) {
            if (!competing || (state->error.message && !strcmp(state->error.message, "out of memory")))
                return nullptr;
            state->error = {};
            continue;
        }
        if (competing) {
            if (!candidate_signature(entry)) {
                if (state->error.message) return nullptr;
                continue;
            }
            if (request) {
                Parameter *a = entry->signature->params, *b = declared;
                while (a && b && a->reference == b->reference && a->rvalue == b->rvalue &&
                       same_type(a->type, b->type)) {
                    a = a->next;
                    b = b->next;
                }
                if (a || b) continue;
            } else {
                if (receiver_arg) {
                    // Match the shape of an ordinary member for ranking only.
                    // Instantiation supplies the actual receiver and ABI slots.
                    Parameter *self = (Parameter *)temporary.alloc(sizeof(Parameter));
                    if (!self) return bad("out of memory");
                    self->next = entry->signature->params;
                    entry->signature->params = self;
                    entry->signature->is_const = entry->source->is_const;
                    entry->signature->is_volatile = entry->source->is_volatile;
                    entry->signature->ref_qualifier = entry->source->ref_qualifier;
                }
                if (!viable(entry->signature, receiver_arg, raw)) continue;
            }
        }
        entry->next = candidates;
        candidates = entry;
    }
    for (Symbol *s = ordinary; s; s = s->overload) {
        if (!viable(s, receiver_arg, raw)) continue;
        CallCandidate *entry = (CallCandidate *)temporary.alloc(sizeof(CallCandidate));
        if (!entry) return bad("out of memory");
        entry->signature = s;
        entry->next = candidates;
        candidates = entry;
    }
    if (!candidates) return bad("no viable function template overload");
    CallCandidate *winner = candidates;
    for (CallCandidate *c = candidates->next; c; c = c->next)
        if (preferred(c, winner, raw, receiver_arg)) winner = c;
    for (CallCandidate *c = candidates; c; c = c->next)
        if (c != winner && !preferred(winner, c, raw, receiver_arg)) return bad("ambiguous function template overload");
    if (!winner->source) {
        Node *result = finish_call(winner->signature, receiver_arg, raw, false, false, true);
        return g->is_static ? sequence_receiver(object, result) : result;
    }
    g = winner->source;
    Symbol *sym = materialize_function(g, &winner->binding, request);
    if (!sym) return nullptr;
    if (request) {
        if (!matches_instance(signature, sym))
            return bad("explicit instantiation does not match function type");
        if (sym->explicit_definition) return bad("repeated explicit instantiation");
        if (request->external && sym->defined) return bad("late extern template declaration");
        sym->extern_template = request->external;
        sym->explicit_definition = !request->external;
        sym->internal = false;
        sym->is_inline = !request->external;
        Node *entry = node(VAR);
        if (!entry) return nullptr;
        entry->symbol = sym;
        entry->type = signature;
        return entry;
    }
    if (g->variable) {
        if (sym->arity >= 0) return bad("expected variable template");
        Node *n = node(VAR);
        if (!n) return nullptr;
        n->symbol = sym;
        n->type = sym->type;
        n->declared_type = sym->type;
        n->constant_value = sym->constant_value;
        return n;
    }
    if (g->is_static) return sequence_receiver(object, finish_call(sym, nullptr, raw));
    return finish_call(sym, object, raw);
}

// Match List<F<T>...>. An empty list cannot supply the common T.
// A forward-declared class still has its primary and type arguments.
ClassArguments *Parser::applied_argument(PackItem *item) {
    Type *type = item->type;
    if (!type || item->reference || type->kind != RECORD || type->read_only) return nullptr;
    for (ClassArguments *a = unit->class_arguments; a; a = a->next)
        if (!a->values && !a->has_pack && a->first && !a->source->second.length &&
            same(a->key, *type->name)) return a;
    return nullptr;
}

bool Parser::applied_pack(PackItem *items, FunctionBinding *args) {
    PackItem **tail = &args->items;
    for (PackItem *item = items; item; item = item->next) {
        ClassArguments *a = applied_argument(item);
        if (!a || (args->type && (args->ref != a->reference || args->rv != a->rvalue ||
            !same_type(args->type, a->first)))) return false;
        args->type = a->first;
        args->ref = a->reference;
        args->rv = a->rvalue;
        *tail = (PackItem *)unit->persistent.alloc(sizeof(PackItem));
        if (!*tail) return fail("out of memory");
        (*tail)->model = a->source;
        tail = &(*tail)->next;
    }
    return args->type != nullptr;
}

// Reparse one saved class definition in a fresh function arena. Only the
// unit-level symbols and types survive the temporary parser.
Type *Parser::instantiate(Generic *g, Generic *definition, bool *reference, bool *rvalue, Type *deduced, FunctionBinding *binding) {
    bool supplied = deduced || binding;
    if (!supplied) next();
    if ((!supplied && !expect("<", "expected template argument")) || template_depth >= 16) {
        fail("template nesting limit exceeded");
        return nullptr;
    }
    if (g->owner && !accessible(g->owner, g->access)) return nullptr;
    // Keep the original scope, defaults and specializations after access checking.
    if (g->imported_type) g = g->imported_type;
    Token unique = g->name;
    if (g->owner && !combine(&unique, *g->owner->name, g->name)) return nullptr;
    Type *arg = nullptr, *second = nullptr, *value_type = nullptr;
    bool ref = false, second_ref = false, rv = false, second_rv = false;
    int64_t bound = 0;
    Symbol *address = nullptr;
    bool value_ref = false;
    Token reference_tag = {TK_WORD, tok.at, "R", 1};
    PackItem *items = nullptr;
    int count = 0;
    if (!g->value_parameter && !g->first_pack) {
        ++template_depth;
        if (binding) {
            arg = binding->type;
            ref = binding->ref;
            rv = binding->rv;
        } else if (deduced) arg = deduced;
        else if (is(">") || is(">>")) arg = default_argument(g->first_default, nullptr, false, false, &ref, &rv);
        else arg = type_identity(&ref, &rv);
        reference_tag.text = rv ? "O" : "R";
        --template_depth;
        if (!arg || (ref && !combine(&unique, unique, reference_tag)) || !type_key(arg, &unique))
            return nullptr;
    }
    bool omitted = is(">") || is(">>");
    if (g->value_parameter && g->second.length) {
        if (binding) {
            value_type = binding->value_type;
            bound = binding->value;
            address = binding->address;
            value_ref = binding->value_ref;
        } else if (omitted) value_type = default_argument(g->first_default, nullptr, false, false,
                                                         &value_ref, nullptr, &bound, &address);
        else value_type = template_value(g, nullptr, false, &bound, &address, &value_ref);
        if (!value_type || !type_key(value_type, &unique) || !value_key(&unique, bound, address, value_ref))
            return nullptr;
        omitted = is(">") || is(">>");
    }
    if (!supplied && g->second.length && !omitted && !expect(",", "missing second template argument")) return nullptr;
    if (g->has_other_type() && !g->extent) {
        ++template_depth;
        if (binding) {
            second = binding->second;
            second_ref = binding->second_ref;
            second_rv = binding->second_rv;
        } else if (omitted) second = default_argument(g->second_default, arg, ref, rv, &second_ref, &second_rv,
                                               nullptr, nullptr, value_type, bound, address, value_ref);
        else second = type_identity(&second_ref, &second_rv);
        reference_tag.text = second_rv ? "O" : "R";
        --template_depth;
        if (!second || (second_ref && !combine(&unique, unique, reference_tag)) ||
            !type_key(second, &unique)) return nullptr;
    }
    if (g->pack.length) {
        if (g->value_tail) {
            if (omitted) value_type = default_argument(g->first_default, nullptr, false, false,
                                                       &value_ref, nullptr, &bound, &address);
            else value_type = template_value(g, nullptr, false, &bound, &address, &value_ref);
            if (!value_type || !type_key(value_type, &unique) || !value_key(&unique, bound, address, value_ref))
                return nullptr;
        }
        if (binding) {
            items = binding->items;
            count = binding->count;
        } else if (g->first_pack ? !is(">") && !is(">>") : take(",")) {
            ++template_depth;
            PackItem **end = read_pack(g->value_tail ? g->value_tail : g, arg, ref, &items, &count);
            --template_depth;
            if (!end) return nullptr;
        }
        if (!pack_key(g, items, &unique)) return nullptr;
    } else if (g->two_values()) {
        items = binding && binding->items ? binding->items :
                second_value(g, omitted || binding, value_type, bound, address, value_ref);
        if (!items || !type_key(items->type, &unique) || !value_key(&unique, items->value, items->address, items->reference))
            return nullptr;
    } else if ((g->value_parameter && !g->second.length) || g->extent) {
        if (binding && binding->value_type) {
            value_type = binding->value_type;
            bound = binding->value;
            address = binding->address;
            value_ref = binding->value_ref;
        } else if (omitted) {
            TemplateDefault *fallback = g->value_parameter ? g->first_default : g->second_default;
            value_type = default_argument(fallback, arg, ref, rv, &value_ref, nullptr, &bound, &address);
        } else value_type = template_value(g, arg, ref, &bound, &address, &value_ref);
        if (!value_type) return nullptr;
        if (!type_key(value_type, &unique) || !value_key(&unique, bound, address, value_ref)) return nullptr;
    }
    PackItem second_arg = {};
    if (g->extra_types) {
        second_arg.type = second;
        second_arg.reference = second_ref;
        second_arg.rvalue = second_rv;
        PackItem **tail = &second_arg.next;
        for (TypeParameter *t = g->extra_types; t; t = t->next) {
            PackItem *item = (PackItem *)unit->persistent.alloc(sizeof(PackItem));
            if (!item) {
                fail("out of memory");
                return nullptr;
            }
            if (!supplied && take(",")) {
                ++template_depth;
                item->type = type_identity(&item->reference, &item->rvalue);
                --template_depth;
            } else item->type = default_argument(t->fallback, arg, ref, rv, &item->reference, &item->rvalue,
                                                 nullptr, nullptr, nullptr, 0, nullptr, false, &second_arg);
            reference_tag.text = item->rvalue ? "O" : "R";
            if (!item->type || (item->reference && !combine(&unique, unique, reference_tag)) ||
                !type_key(item->type, &unique)) return nullptr;
            *tail = item;
            tail = &item->next;
        }
    }
    if (definition) definition->after_pattern = lexer;
    if (!supplied && is(">>") && !definition) {
        ++tok.text;
        --tok.length;
        ++tok.at.column;
    } else if (!supplied && !expect(">", "expected '>' after template arguments")) {
        return nullptr;
    }
    Type *known = record(unique);
    ClassArguments *list = nullptr;
    if (known && !known->size) {
        // A placeholder may now have a definition. A class currently
        // parsing its own body must instead reuse its unfinished record.
        for (list = unit->class_arguments; list; list = list->next)
            if (list->pending_type == known) break;
        if (list) {
            list->source = g;
            known = nullptr;
        }
    }
    if (!known && !list && !g->alias_template) {
        list = (ClassArguments *)unit->persistent.alloc(sizeof(ClassArguments));
        if (!list) {
            fail("out of memory");
            return nullptr;
        }
        *list = {unique, arg, ref, rv, g->value_parameter || g->extent, items, unit->class_arguments,
                 g->name, g, g->pack.length != 0, nullptr, value_type, bound, address, value_ref,
                 second, second_ref, second_rv, second_arg.next, nullptr};
        unit->class_arguments = list;
    }
    // Keep the full argument in the key, but bind T to the type left
    // after matching a pointer, reference or top-level cv pattern.
    FunctionBinding applied = {};
    bool use_applied = !known && !definition && g->applied_case && applied_pack(items, &applied);
    if (state->error.message) return nullptr;
    Generic *unary_case = nullptr;
    bool strip_pointer = false;
    int strip_cv = 0;
    Type *subject = g->first_pack && count == 1 ? items->type : arg;
    if (subject) {
        bool by_ref = g->first_pack ? items->reference : ref;
        bool rvalue = g->first_pack ? items->rvalue : rv;
        if (by_ref) unary_case = rvalue ? g->rvalue_case : g->lvalue_case;
        else {
            int cv = subject->read_only + 2 * subject->is_volatile;
            if (subject->kind == POINTER && g->pointer_cases[cv]) {
                strip_pointer = true;
                unary_case = g->pointer_cases[cv];
            } else if (cv) {
                if (g->cv_cases[cv]) strip_cv = cv;
                else if (cv == 3) {
                    if (g->cv_cases[1] && g->cv_cases[2] && !known && !definition) {
                        fail("ambiguous cv partial specialization");
                        return nullptr;
                    }
                    strip_cv = g->cv_cases[1] ? 1 : 2;
                }
                unary_case = g->cv_cases[strip_cv];
            }
        }
    }
    Generic *signature_case = nullptr;
    // A value specialization decomposes the declared pointer type, not
    // the target symbol. A constexpr pointer may have dropped noexcept.
    Type *signature_type = g->value_parameter ? value_type : arg;
    bool member_signature = method_pointer(signature_type);
    Type *signature_base = member_signature ? signature_type->base : signature_type;
    if (!known && !definition && signature_base && signature_base->signature &&
        (signature_base->kind == FUNCTION_TYPE || signature_base->kind == POINTER)) {
        Symbol *sig = signature_base->signature;
        for (Generic *c = g->signature_cases; c; c = c->next_case) {
            Pattern *pattern = &c->result;
            if ((pattern->class_parameter != 0) != member_signature ||
                pattern->pointer != (signature_type->kind == POINTER) || pattern->read_only != signature_type->read_only ||
                pattern->is_volatile != signature_type->is_volatile ||
                pattern->reference != ref || (ref && pattern->forwarding != rv) ||
                c->is_const != sig->is_const || c->is_volatile != sig->is_volatile || c->ref_qualifier != sig->ref_qualifier ||
                c->ellipsis != sig->variadic ||
                (!pattern->exception_bound && pattern->callback_noexcept != sig->nonthrowing)) continue;
            signature_case = c;
            if (!pattern->exception_bound) break;
        }
    }
    Generic *nested = nullptr;
    if (!known && !definition && g->nested_cases) {
        ClassArguments *left = pack_arguments(arg, ref), *right = pack_arguments(second, second_ref);
        bool ambiguous = false;
        for (Generic *c = g->nested_cases; c; c = c->next_case) {
            if (c->left_pack && (!left || left->source != c->left_pack)) continue;
            if (c->right_pack && (!right || right->source != c->right_pack)) continue;
            // A repeated pack constrains both arguments, including empty lists.
            if (c->left_pack && c->right_pack) {
                if (!same_type_pack(left->items, right->items)) continue;
                nested = c;
                ambiguous = false;
                break;
            }
            if (nested) ambiguous = true;
            nested = c;
        }
        if (ambiguous || (nested && !nested->first_pack && g->equal_types && ref == second_ref &&
                          rv == second_rv && same_type(arg, second))) {
            fail("ambiguous nested pack specialization");
            return nullptr;
        }
        if (nested) {
            // bind_pack assigns local names. Keep the primary's list intact.
            PackItem **tail = &items;
            for (PackItem *source = (nested->left_pack ? left : right)->items; source; source = source->next) {
                PackItem *item = (PackItem *)unit->persistent.alloc(sizeof(PackItem));
                if (!item) {
                    fail("out of memory");
                    return nullptr;
                }
                *item = *source;
                item->next = nullptr;
                *tail = item;
                tail = &item->next;
                ++count;
            }
        }
    }
    Generic *bounded = nullptr;
    ClassArguments *inner_args = nullptr;
    if (!known && !definition && g->bounded_cases) {
        Type *subject_type = g->value_parameter ? second : arg;
        bool reference_type = g->value_parameter ? second_ref : ref;
        if (subject_type && !reference_type && subject_type->kind == RECORD) {
            inner_args = unit->class_arguments;
            while (inner_args && !same(*subject_type->name, inner_args->key)) inner_args = inner_args->next;
            if (inner_args && inner_args->first && inner_args->value_type) {
                for (Generic *c = g->bounded_cases; c; c = c->next_case)
                    if (c->wrapper_const == subject_type->read_only && same(c->wrapper, inner_args->primary))
                        bounded = c;
            }
        }
    }
    Generic *matched = nullptr;
    if (!known && !definition && !nested && arg && !ref && g->deduced_cases) {
        ClassArguments *inner = unit->class_arguments;
        if (arg->kind == RECORD)
            while (inner && !same(*arg->name, inner->key)) inner = inner->next;
        for (Generic *c = g->deduced_cases; c; c = c->next_case) {
            if (c->exception_type && matches_exception_pattern(c->exception_type, arg)) {
                value_type = &bool_type;
                bound = arg->signature->nonthrowing;
                matched = c;
                break;
            }
            if (c->wrapper.length && arg->kind == RECORD && !arg->read_only &&
                inner && inner->value_type && same(inner->primary, c->wrapper)) {
                value_type = inner->value_type;
                bound = inner->value;
                address = inner->address;
                value_ref = inner->value_ref;
                matched = c;
                break;
            }
            if (c->array_element && arg->kind == ARRAY && same_type(c->array_element, arg->base)) {
                value_type = &ulong_type;
                bound = arg->size / arg->base->size;
                matched = c;
                break;
            }
        }
    }
    if (definition) {
        if (known || (!is("{") && !is(":"))) {
            fail("duplicate, late or incomplete explicit specialization");
            return nullptr;
        }
        g = definition;
        arg = nullptr;
        second = nullptr;
        value_type = nullptr;
    } else if (known) return known;
    else if (bounded) {
        if (g->value_parameter) {
            // A fixed second argument is more specific than a pattern.
            // A fixed index alone does not order the two candidates.
            Generic *fixed = g->type_cases;
            while (fixed && (fixed->case_reference || !same_type(fixed->case_type, second)))
                fixed = fixed->next_case;
            for (Generic *c = g->value_cases; c; c = c->next_case)
                if (c->case_value == bound) {
                    fail("ambiguous indexed partial specializations");
                    return nullptr;
                }
            if (fixed) {
                g = fixed;
                second = nullptr;
            } else {
                g = bounded;
                second = inner_args->first;
                second_ref = inner_args->reference;
                second_rv = inner_args->rvalue;
            }
        } else {
            g = bounded;
            arg = inner_args->first;
            ref = inner_args->reference;
            rv = inner_args->rvalue;
            value_type = inner_args->value_type;
            bound = inner_args->value;
        }
    } else if (use_applied) {
        g = g->applied_case;
        arg = applied.type;
        ref = applied.ref;
        rv = applied.rv;
        items = applied.items;
    } else if (signature_case) {
        if (matched) {
            fail("ambiguous function type specialization");
            return nullptr;
        }
        g = signature_case;
        Symbol *sig = signature_base->signature;
        if (!signature_pack(sig, &items, &count, false)) return nullptr;
        if (g->result.exception_bound) {
            value_type = &bool_type;
            bound = sig->nonthrowing;
        }
        ref = sig->returns_reference;
        rv = sig->returns_rvalue;
        arg = ref ? sig->type->base : sig->type;
        if (member_signature) {
            second = signature_type->member_of;
            if (g->result.second) {
                second = arg;
                second_ref = ref;
                second_rv = rv;
                arg = signature_type->member_of;
                ref = rv = false;
            }
        }
    } else if (nested) {
        g = nested;
        if (g->first_pack) arg = nullptr;
        else if (g->left_pack) {
            arg = second;
            ref = second_ref;
            rv = second_rv;
        }
        second = nullptr;
    } else if (matched) {
        g = matched;
        arg = g->exception_type ? nullptr : value_type;
    } else if (g->address_cases && value_type) {
        // All viable auto*... cases form a chain ordered by pointer depth.
        int levels = pointer_depth(value_type);
        Generic *best = g;
        for (Generic *c = g->address_cases; c; c = c->next_case)
            if (c->auto_pointers <= levels && c->auto_pointers > best->auto_pointers) best = c;
        g = best;
    } else if (g->single_value && count == 1) {
        g = g->single_value;
        value_type = items->type;
        bound = items->value;
        address = items->address;
        value_ref = items->reference;
    } else if (g->value_parameter && second) {
        Generic *choice = g->value_cases;
        while (choice && choice->case_value != bound) choice = choice->next_case;
        Generic *fixed = g->type_cases;
        while (fixed && (fixed->case_reference != second_ref || fixed->case_rvalue != second_rv ||
                         !same_type(fixed->case_type, second))) fixed = fixed->next_case;
        if (fixed && choice) {
            fail("ambiguous value and type partial specializations");
            return nullptr;
        }
        if (fixed) {
            g = fixed;
            second = nullptr;
        } else if (choice) {
            g = choice;
            arg = second;
            ref = second_ref;
            rv = second_rv;
            second = nullptr;
            value_type = nullptr;
        }
    } else if (arg && second && g->type_cases) {
        Generic *choice = g->equal_types && ref == second_ref && rv == second_rv &&
                          same_type(arg, second) ? g->equal_types : nullptr;
        for (Generic *c = g->type_cases; c; c = c->next_case) {
            if (c->case_reference != (c->case_first ? ref : second_ref) ||
                c->case_rvalue != (c->case_first ? rv : second_rv) ||
                !same_type(c->case_type, c->case_first ? arg : second)) continue;
            if (choice) {
                fail("ambiguous type partial specializations");
                return nullptr;
            }
            choice = c;
        }
        if (choice) {
            if (choice->case_first) {
                arg = second;
                ref = second_ref;
                rv = second_rv;
            }
            g = choice;
            second = nullptr;
        }
    } else if (unary_case) {
        arg = subject;
        if (strip_pointer) arg = subject->base;
        if (strip_cv) arg = cv_type(subject, subject->read_only && !(strip_cv & 1),
                                    subject->is_volatile && !(strip_cv & 2));
        if (!arg) return nullptr;
        ref = rv = false;
        g = unary_case;
    } else if (g->first_pack && count == 2 && g->equal_types &&
             items->reference == items->next->reference && items->rvalue == items->next->rvalue &&
             same_type(items->type, items->next->type)) {
        g = g->equal_types;
        arg = items->type;
        ref = items->reference;
        rv = items->rvalue;
    } else if (g->nonempty && count) {
        g = g->nonempty;
        arg = items->type;
        ref = items->reference;
        rv = items->rvalue;
        items = items->next;
        --count;
    } else if (g->equal_types && second && ref == second_ref && rv == second_rv && same_type(arg, second)) {
        g = g->equal_types;
        second = nullptr;
    }
    if (g->forward) {
        if (!list) {
            fail("missing class template arguments");
            return nullptr;
        }
        if (list->pending_type) return list->pending_type;
        Type *pending = (Type *)unit->persistent.alloc(sizeof(Type));
        if (!pending) {
            fail("out of memory");
            return nullptr;
        }
        *pending = {RECORD, 0, 1, nullptr, &list->key, nullptr, unit->records, false, false, nullptr, nullptr, nullptr, 0, nullptr};
        if (matches(g->first, "union")) {
            pending->info = (ClassInfo *)unit->persistent.alloc(sizeof(ClassInfo));
            if (!pending->info) {
                fail("out of memory");
                return nullptr;
            }
            pending->info->is_union = true;
        }
        unit->records = list->pending_type = pending;
        return pending;
    }
    if (list) list->pending_type = nullptr;
    Parser child = {};
    child.state = state;
    child.unit = unit;
    child.lexical = g;
    child.aliases = g->captured;
    child.enumerators = g->captured_values;
    child.names = names;
    child.area = g->area;
    child.generics = generics;
    child.instantiating = g;
    child.instance_name = unique;
    child.template_depth = template_depth + 1;
    child.lexer = g->cursor;
    child.tok = g->first;
    if (value_type) {
        Enumerator *count = (Enumerator *)unit->persistent.alloc(sizeof(Enumerator));
        if (!count) {
            fail("out of memory");
            return nullptr;
        }
        Token name = g->callback_parameter.length ? g->callback_parameter :
                     g->exception_parameter.length ? g->exception_parameter :
                     g->extent ? g->second : g->parameter;
        *count = {name, bound, g->captured_values, value_type, address, value_ref};
        child.enumerators = count;
    }
    if (g->inner_bound.length) {
        Enumerator *extent = (Enumerator *)unit->persistent.alloc(sizeof(Enumerator));
        if (!extent || !inner_args) {
            fail("missing nested class bound");
            return nullptr;
        }
        *extent = {g->inner_bound, inner_args->value, child.enumerators, inner_args->value_type, nullptr, false};
        child.enumerators = extent;
    }
    if (g->two_values() && !child.bind_second_value(g, items)) return nullptr;
    if (g->extra_types) {
        if (!child.bind_types(g, &second_arg)) return nullptr;
    } else if (second && !child.type_alias(g->second, second, second_ref, second_rv)) return nullptr;
    if (arg && !child.type_alias(g->parameter, arg, ref, rv)) return nullptr;
    if (g->pack.length && !child.bind_pack(g, items, count)) return nullptr;
    if (g->alias_template) {
        // An alias denotes the substituted type itself, including references.
        child.instantiating = nullptr;
        child.class_scope = g->owner;
        child.next();
        bool ref_result = false, rv_result = false;
        Type *result = child.type_identity(&ref_result, &rv_result);
        if (!result || !child.semi()) return nullptr;
        if (ref_result && !reference) {
            fail("reference alias unsupported here");
            return nullptr;
        }
        if (reference) *reference = ref_result;
        if (rvalue) *rvalue = rv_result;
        return result;
    }
    if (!child.top_level()) return nullptr;
    if (list && list->source == g && !definition) {
        list->primary_instance = record(unique);
        if (!list->primary_instance) {
            fail("missing class template instance");
            return nullptr;
        }
        for (Generic *m = g->class_members; m; m = m->next)
            if (!attach_member(m, list)) return nullptr;
    }
    if (!child.finish_pending()) return nullptr;
    if (definition) {
        lexer = child.lexer;
        tok = child.tok;
    }
    known = record(unique);
    if (!known) fail("missing template specialization");
    return known;
}

Type *Parser::record(Token name) {
    for (Type *t = unit->records; t; t = t->next)
        if (same(name, *t->name))
            return t;
    return nullptr;
}

bool Parser::starts_type() {
    // Ordinary names hide class names. "struct stat" remains available even
    // when an expression starts with a call to the POSIX stat function.
    if (record(tok)) {
        if (lookup(tok)) return false;
        for (Local *l = locals; l; l = l->next)
            if (same(l->name, tok)) return false;
        return true;
    }
    return is("enum") || is("__builtin_va_list") || is("__underlying_type") || is("__remove_extent") || is("__remove_all_extents") || is("typename") || is("decltype") || is("auto") || is("constexpr") || is("float") || is("double") || is("long") || is("short") || is("signed") || is("unsigned") || is("void") || is("const") || is("volatile") || is("int") || is("bool") || is("char") || is("wchar_t") || is("char16_t") || is("char32_t") || is("struct") || is("class") || is("union") || alias(tok) || generic(tok);
}

// Only a known nested type can turn a qualified name into a declaration.
// Resolve the owner under normal substitution rules and restore the cursor.
bool Parser::qualified_expression() {
    if (!unit->member_aliases && !unit->member_type_templates && !generic(tok)) {
        Type *owner = record(tok);
        if (!owner || !owner->fields || owner->fields->name.length) return true;
    }
    Lexer saved = lexer;
    Token first = tok;
    // The final member may be a deduced class, so do not force '<'
    // while deciding whether a block statement is a declaration.
    bool ref = false, rv = false;
    bool declaration = nested_placeholder(lexer, true, &state->error);
    if ((declaration || nested_placeholder(lexer, false, &state->error)) &&
        class_placeholder(declaration ? &ref : nullptr)) {
        lexer = saved;
        tok = first;
        return !declaration;
    }
    Type *type = base_type(&ref, &rv);
    bool expression = type && (is("::") || is("(") || is("{"));
    lexer = saved;
    tok = first;
    return expression;
}

// Look ahead from the owner name without instantiating a class in an
// expression. A successful probe leaves the cursor immediately after *.
static bool member_star(Lexer *look, Diagnostic *error) {
    Token part;
    if (!next_token(look, &part, error)) return false;
    if (matches(part, "<")) {
        int depth = 1;
        while (depth > 0) {
            if (!next_token(look, &part, error) || part.kind == TK_END || matches(part, ";")) return false;
            if (matches(part, "<")) ++depth;
            if (matches(part, ">")) --depth;
            if (matches(part, ">>")) depth -= 2;
        }
        if (depth || !next_token(look, &part, error)) return false;
    }
    return matches(part, "::") && next_token(look, &part, error) && matches(part, "*");
}

// Disambiguate a simple type followed by a functional cast from a
// declaration. Leave grouped pointer and reference declarators intact.
bool Parser::type_expression(bool expression_only) {
    if (is("decltype") || is("auto") || is("const") || is("volatile") || is("constexpr") || is("enum") || is("struct") || is("class") || is("union")) return false;
    Lexer look = lexer;
    Token marker;
    if (!next_token(&look, &marker, &state->error)) return false;
    if (matches(marker, "{") || (matches(marker, "(") && generic(tok))) return true;
    if (matches(marker, "::")) return qualified_expression();
    // Distinguish a nested type from a qualified value after a template-id.
    if (generic(tok) && matches(marker, "<")) {
        int nesting = 1;
        while (nesting > 0 && next_token(&look, &marker, &state->error)) {
            if (marker.kind == TK_END || matches(marker, ";")) return false;
            if (matches(marker, "<")) ++nesting;
            if (matches(marker, ">")) --nesting;
            if (matches(marker, ">>")) nesting -= 2;
        }
        if (nesting || !next_token(&look, &marker, &state->error)) return false;
        if (matches(marker, "::")) return qualified_expression();
        if (!matches(marker, "(")) return matches(marker, "{");
    }
    if (!matches(marker, "(") || !next_token(&look, &marker, &state->error)) return false;
    // T(C::*p)(Args...) starts a declaration, unlike T(C::value).
    // In an expression-only context the unnamed form is a cast type-id.
    if (marker.kind == TK_WORD) {
        Token after;
        if (member_star(&look, &state->error)) {
            if (!expression_only || !next_token(&look, &after, &state->error)) return false;
            while (matches(after, "const") || matches(after, "volatile"))
                if (!next_token(&look, &after, &state->error)) return false;
            return !matches(after, ")");
        }
    }
    // T(*)(Args...) can be a cast type-id, while T(*p) is a value.
    if (expression_only && matches(marker, "*")) {
        Token after;
        if (!next_token(&look, &after, &state->error)) return false;
        while (matches(after, "const") || matches(after, "volatile"))
            if (!next_token(&look, &after, &state->error)) return false;
        if (matches(after, ")") && next_token(&look, &after, &state->error) && matches(after, "("))
            return false;
    }
    // After an operator, T(*p) and T(&x) cannot declare a pointer or reference.
    return expression_only || (!matches(marker, "*") && !matches(marker, "&") && !matches(marker, "&&"));
}

static bool qualified_function(Type *type) {
    return type && type->kind == FUNCTION_TYPE &&
           (type->signature->is_const || type->signature->is_volatile || type->signature->ref_qualifier);
}

Type *Parser::pointer(Type *base) {
    if (!base) return nullptr;
    if (qualified_function(base)) {
        fail("cannot form a pointer or reference to a qualified function type");
        return nullptr;
    }
    Type *type = (Type *)unit->persistent.alloc(sizeof(Type));
    if (!type) {
        fail("out of memory");
        return nullptr;
    }
    *type = {POINTER, 8, 8, base, {}, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
    if (base->kind == FUNCTION_TYPE) type->signature = base->signature;
    return type;
}

// Probe C::* only after a grouped declarator's opening parenthesis.
// Leave ordinary argument lists and function pointers untouched.
Type *Parser::method_owner() {
    if (!identifier()) return nullptr;
    Lexer look = lexer;
    if (!member_star(&look, &state->error)) return nullptr;
    if (generic(tok)) {
        Type *specialization = base_type();
        if (!specialization || specialization->kind != RECORD || !take("::") || !take("*")) {
            fail("expected class in member pointer");
            return nullptr;
        }
        return specialization;
    }
    Type *owner = record(tok);
    if (!owner) owner = alias(tok);
    if (!owner || owner->kind != RECORD) return nullptr;
    lexer = look;
    next();
    return owner;
}

Type *Parser::member_pointer(Type *owner, Type *field) {
    if (!owner || owner->kind != RECORD || !field || field->kind == VOID_TYPE) {
        fail("expected class and member type");
        return nullptr;
    }
    Type *type = (Type *)unit->persistent.alloc(sizeof(Type));
    if (!type) {
        fail("out of memory");
        return nullptr;
    }
    *type = {MEMBER_POINTER, field->kind == FUNCTION_TYPE ? 16 : 8, 8, field, owner->name, nullptr, nullptr, false, false, nullptr, owner, nullptr, 0, nullptr};
    return type;
}

Type *Parser::stars(Type *base, Generic *parameter) {
    int count = 0;
    while (base) {
        Type *owner = nullptr;
        if (!take("*")) {
            // Leave an ordinary qualified declarator (A::f) untouched.
            if (!identifier()) break;
            Lexer look = lexer;
            if (!member_star(&look, &state->error)) break;
            if (parameter && parameter->parameter.length && same(tok, parameter->parameter)) {
                parameter->dependent_member = true;
                lexer = look;
                next();
                take("const");
                return base;
            }
            owner = method_owner();
            if (!owner) {
                fail("expected class in member pointer");
                return nullptr;
            }
        }
        if (++count > 64) {
            fail("too many pointer levels");
            return nullptr;
        }
        base = owner ? member_pointer(owner, base) : pointer(base);
        bool read_only = false, vol = false;
        if (!qualifiers(&read_only, &vol)) return nullptr;
        if (read_only || vol) base = cv_type(base, read_only, vol);
    }
    return base;
}

int Parser::expansion_source(Token part) {
    if (pack_name(part)) return 1;
    Generic *outer = instantiating ? instantiating->enclosing : nullptr;
    return outer && outer->pack.length && same(part, outer->pack) ? 2 : 0;
}

// A written pack pattern counts as one clause in an unsized array.
// Adjust that count before allocating storage, without evaluating the
// expressions. A sizeof... query and an inner call own their ellipses.
bool Parser::array_expansions(int *extra) {
    if (!is("{") || expanding || expanding_outer ||
        (!pack_type.length && !pack_argument.length &&
         (!instantiating || !instantiating->enclosing || !instantiating->enclosing->pack.length))) return false;
    Lexer scan = lexer;
    Token part = {}, prior = {};
    bool found = false;
    int depth = 0, used = 0;
    while (next_token(&scan, &part, &state->error) && part.kind != TK_END) {
        if (!depth && (matches(part, "}") || matches(part, ";"))) break;
        if (!depth && matches(part, ",")) used = 0;
        if (!depth && matches(part, "...") && !matches(prior, "sizeof") && used) {
            Lexer look = scan;
            Token after;
            if (!next_token(&look, &after, &state->error)) return false;
            if (matches(after, ",") || matches(after, "}")) {
                found = true;
                int length = used & 1 ? pack_size : instantiating->enclosing_count;
                if (extra) *extra += length - 1;
            }
        }
        used |= expansion_source(part);
        if (matches(part, "(") || matches(part, "[") || matches(part, "{")) ++depth;
        if (matches(part, ")") || matches(part, "]") || matches(part, "}")) --depth;
        if (depth < 0) break;
        prior = part;
    }
    return found;
}

// Brace elision for a row of public scalar fields. Nested aggregates
// and constructors have their own initializer boundaries.
int Parser::flat_fields(Type *type) {
    if (type->kind != RECORD || union_type(type) || has_vptr(type) ||
        special(type, true) || constructor_template(type)) return 0;
    int count = 0;
    for (Field *f = type->fields; f; f = f->next) {
        if (!f->name.length || f->access || f->reference ||
            f->type->kind == RECORD || f->type->kind == ARRAY) return 0;
        ++count;
    }
    return count;
}

// The bound scan cannot evaluate an initializer twice. Use the same
// conservative rule when consuming an unbraced row. Unknown expressions
// still go through whole-object initialization.
bool Parser::scalar_start() {
    if (tok.kind == TK_QUOTED || tok.kind == TK_DECIMAL || is("true") || is("false") ||
        is("nullptr") || is("&") || is("-") || is("+")) return true;
    if (!identifier()) return false;
    for (Local *local = locals; local; local = local->next)
        if (same(local->name, tok)) return local->type->kind < VOID_TYPE;
    Symbol *sym = lookup(tok);
    return sym && sym->type && sym->type->kind < VOID_TYPE;
}

Type *Parser::array(Type *base, int level, bool identity) {
    if (!base) return nullptr;
    // Each definition completes its own array. Never overwrite the type
    // shared by another declarator or by the alias itself.
    bool complete_alias = !level && !identity && base->kind == ARRAY && !base->extent &&
                          (is("=") || is("{"));
    if (!complete_alias && !take("[")) return base;
    if (level >= 32) {
        fail("too many array dimensions");
        return nullptr;
    }
    int32_t count = 0;
    bool inferred = complete_alias || take("]");
    if (inferred && level) {
        fail("only the outer array bound may be omitted");
        return nullptr;
    }
    if (!inferred && (!constant(expr(), &count) || !expect("]", "expected ']'"))) {
        fail("expected constant array bound");
        return nullptr;
    }
    base = complete_alias ? base->base : array(base, level + 1, identity);
    // Aliases, template arguments and type queries do not allocate storage.
    // Only the outermost dimension can have an unknown bound.
    if (base && base->kind == ARRAY && !base->extent) {
        fail("array element has unknown bound");
        return nullptr;
    }
    if (identity && (inferred || count > 0)) return bounded_array(base, count, true);
    if (!base || !base->size) {
        fail("invalid array element type");
        return nullptr;
    }
    if (inferred) {
        Lexer saved = lexer;
        Token mark = tok;
        take("=");
        if (base->kind != ARRAY) array_expansions(&count);
        if (character_type(base) && tok.kind == TK_QUOTED && tok.text[tok.length - 1] == '"') {
            ObjectImage bytes = {};
            Type *element = nullptr;
            if (!strings(&bytes, &element) || element->kind != base->kind || bytes.size > 16777216) {
                fail("invalid character array initializer");
                return nullptr;
            }
            count = (int)bytes.size / base->size;
        } else if (take("{")) {
            Type *scalar = base;
            while (scalar->kind == ARRAY) scalar = scalar->base;
            int width = base->size / scalar->size;
            int fields = flat_fields(base);
            int remaining = 0;
            int nesting = 0;
            bool start = true;
            while (nesting || !is("}")) {
                if (tok.kind == TK_END || state->error.message || nesting < 0) {
                    fail("unterminated array initializer");
                    return nullptr;
                }
                if (!nesting && is(",")) {
                    start = true;
                } else if (start) {
                    if (!remaining) {
                        ++count;
                        bool row_string = base->kind == ARRAY && character_type(base->base) &&
                                          tok.kind == TK_QUOTED && tok.text[tok.length - 1] == '"';
                        remaining = is("{") || row_string ? 1 : width;
                        if (fields && scalar_start()) remaining = fields;
                    }
                    --remaining;
                    start = false;
                }
                if (is("{") || is("(") || is("["))
                    ++nesting;
                if (is("}") || is(")") || is("]"))
                    --nesting;
                next();
            }
        } else {
            fail("unsized array requires an initializer");
            return nullptr;
        }
        lexer = saved;
        tok = mark;
    }
    return bounded_array(base, count);
}

Type *Parser::bounded_array(Type *base, int count, bool identity) {
    if (!base || (!identity && (!base->size || !count)) || count < 0 ||
        (!base->size && base->kind != RECORD && base->kind != ARRAY) ||
        (base->size && count > 16777216 / base->size)) {
        fail("invalid array length");
        return nullptr;
    }
    Type *type = (Type *)unit->persistent.alloc(sizeof(Type));
    if (!type) {
        fail("out of memory");
        return nullptr;
    }
    // An array has the cv-qualification of its element type.
    *type = {ARRAY, count * base->size, base->align, base, {}, nullptr, nullptr, base->read_only, base->is_volatile, nullptr, nullptr, nullptr, count, nullptr};
    return type;
}

// Parenthesized pointer declarators can also enclose array bounds.
// Build the dimensions first and attach the signature at the innermost pointer.
Type *Parser::callback(Type *result, Token *name, bool global, bool result_ref, bool result_rv, Type **scope) {
    Type *owner = method_owner();
    if (!owner && !expect("*", "expected function pointer")) return nullptr;
    bool read_only = false, vol = false;
    if (!qualifiers(&read_only, &vol)) return nullptr;
    if (!identifier() || (global && !qualify())) {
        fail("expected function pointer name");
        return nullptr;
    }
    *name = tok;
    next();
    if (scope && !owner && take("::")) {
        *scope = record(*name);
        if (!*scope || !identifier()) {
            fail("expected qualified static callback");
            return nullptr;
        }
        *name = tok;
        next();
    }
    Type *element = pointer(&void_type);
    if (!element) return nullptr;
    if (owner) element->size = 16;
    Type *type = array(element);
    if (!type || !close()) return nullptr;
    Type *fn = callback_signature(result, owner != nullptr, owner != nullptr, result_ref, result_rv);
    if (owner) fn = member_pointer(owner, fn);
    if (!fn) return nullptr;
    *element = *fn;
    element->read_only = read_only;
    element->is_volatile = vol;
    return type;
}

// Each member or function type may name the same type pack differently.
bool Parser::parameter_pattern(Pattern *pattern, Token *name) {
    if (pack_type.length && (!instantiating ||
        (!instantiating->value_parameter && !instantiating->extent && !instantiating->model_pack))) {
        Lexer saved = lexer;
        Token first = tok;
        if (!qualifiers(&pattern->read_only, &pattern->is_volatile)) return false;
        if (same(tok, pack_type)) {
            next();
            if (!qualifiers(&pattern->read_only, &pattern->is_volatile)) return false;
            pattern->pointer = take("*");
            pattern->forwarding = take("&&");
            pattern->reference = pattern->forwarding || take("&");
            if (!expect("...", "unexpanded type parameter pack")) return false;
            if (identifier()) {
                if (same(tok, pack_type)) return fail("parameter shadows template pack");
                *name = tok;
                next();
            }
            pattern->expansion = true;
        } else {
            lexer = saved;
            tok = first;
        }
    }
    return true;
}

bool Parser::expand_parameters(Pattern *pattern, Parameter **tail, int *arity) {
    for (PackItem *item = pack; item; item = item->next) {
        Type *pt = item->type;
        if (!pt) return fail("expected type pack in function parameters");
        if ((pattern->read_only || pattern->is_volatile) && !item->reference)
            pt = cv_type(pt, pt->read_only || pattern->read_only, pt->is_volatile || pattern->is_volatile);
        if (pattern->pointer) {
            if (item->reference) return fail("cannot form pointer to reference");
            pt = pointer(pt);
        }
        bool ref = pattern->reference || item->reference;
        if (!pt || pt->kind == VOID_TYPE || (!ref && pt->kind == RECORD &&
            !pt->size)) return fail("invalid expanded parameter type");
        if (++*arity > 1024) return fail("too many parameters");
        *tail = (Parameter *)unit->persistent.alloc(sizeof(Parameter));
        if (!*tail) return fail("out of memory");
        (*tail)->type = ref || pt->kind == FUNCTION_TYPE ? pointer(pt) : pt;
        if (!(*tail)->type) return false;
        (*tail)->reference = ref;
        (*tail)->rvalue = pattern->reference ?
            pattern->forwarding && (!item->reference || item->rvalue) : item->rvalue;
        (*tail)->name = item->argument;
        tail = &(*tail)->next;
    }
    return true;
}

Type *Parser::function_type(Symbol *signature) {
    Type *t = (Type *)unit->persistent.alloc(sizeof(Type));
    if (!t) {
        fail("out of memory");
        return nullptr;
    }
    *t = {FUNCTION_TYPE, 0, 1, nullptr, nullptr, nullptr, nullptr, false, false, signature, nullptr, nullptr, 0, nullptr};
    return t;
}

// A type-id has no declarator name. Keep R(Args...) distinct from R(*)(Args...).
Type *Parser::type_id(bool *reference, bool *rvalue, ExceptionPattern *condition,
                      bool alignment_query, bool identity_query) {
    Type *result = declaration_type(reference, rvalue);
    if (result && is("[")) {
        if (*reference) {
            fail("array of references");
            return nullptr;
        }
        // The outer extent is unnecessary for an alignment query. Do
        // not make an incomplete array usable for sizeof or allocation.
        if (alignment_query) {
            Lexer look = lexer;
            Token bound;
            if (!next_token(&look, &bound, &state->error)) return nullptr;
            if (matches(bound, "]")) {
                lexer = look;
                next();
            }
        }
        return array(result, identity_query ? 0 : 1, identity_query);
    }
    if (!result || !is("(")) return result;
    bool result_ref = *reference, result_rv = rvalue && *rvalue;
    *reference = false;
    if (rvalue) *rvalue = false;
    Lexer save = lexer;
    Token first = tok;
    next();
    Type *owner = method_owner();
    if (owner) {
        bool read_only = false, vol = false;
        if (!qualifiers(&read_only, &vol)) return nullptr;
        if (!close()) return nullptr;
        Type *sig = callback_signature(result, true, true, result_ref, result_rv, condition);
        return cv_type(member_pointer(owner, sig), read_only, vol);
    }
    if (take("*")) {
        bool read_only = false, vol = false;
        if (!qualifiers(&read_only, &vol)) return nullptr;
        if (!close()) return nullptr;
        if (is("[")) {
            if (result_ref) {
                fail("array of references");
                return nullptr;
            }
            Type *row = array(result, identity_query ? 0 : 1, identity_query);
            return row ? cv_type(pointer(row), read_only, vol) : nullptr;
        }
        return cv_type(callback_signature(result, false, false, result_ref, result_rv, condition), read_only, vol);
    }
    if (is("&") || is("&&")) {
        *reference = true;
        if (rvalue) *rvalue = is("&&");
        next();
        if (!close()) return nullptr;
        if (is("[")) {
            if (result_ref) {
                fail("array of references");
                return nullptr;
            }
            return array(result, identity_query ? 0 : 1, identity_query);
        }
        return callback_signature(result, true, false, result_ref, result_rv, condition);
    }
    tok = first;
    lexer = save;
    return callback_signature(result, true, true, result_ref, result_rv, condition);
}

// A prototype has a name scope but never allocates real stack slots.
bool Parser::signature_parameter(Parameter *param) {
    if (!param->name.length) return true;
    Local *item = (Local *)temporary.alloc(sizeof(Local));
    if (!item) return fail("out of memory");
    item->name = param->name;
    item->scope = prototype_scope;
    item->type = param->type;
    item->reference = param->reference;
    item->rvalue = param->rvalue;
    item->next = locals;
    locals = item;
    return true;
}

Type *Parser::callback_signature(Type *result, bool bare, bool method, bool result_ref, bool result_rv, ExceptionPattern *condition) {
    if (!expect("(", "expected callback parameters")) return nullptr;
    if (result_ref) result = pointer(result);
    if (!result) return nullptr;
    if ((result->kind == RECORD && !result->size) || result->kind == FUNCTION_TYPE || result->kind == ARRAY) {
        fail("unsupported callback return type");
        return nullptr;
    }
    Symbol *sym = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
    if (!sym) {
        fail("out of memory");
        return nullptr;
    }
    sym->type = result;
    sym->returns_reference = result_ref;
    sym->returns_rvalue = result_rv;
    Local *saved = locals;
    Parameter **tail = &sym->params;
    if (!take(")")) {
        do {
            if (take("...")) {
                sym->variadic = true;
                break;
            }
            Pattern pattern = {};
            Token ignored = {};
            if (!parameter_pattern(&pattern, &ignored)) return nullptr;
            if (pattern.expansion) {
                if (!expand_parameters(&pattern, tail, &sym->arity)) return nullptr;
                if (take(",")) {
                    if (!expect("...", "expected trailing ellipsis")) return nullptr;
                    sym->variadic = true;
                } else sym->variadic = take("...");
                break;
            }
            bool ref = false, rv = false;
            Type *pt = declaration_type(&ref, &rv);
            if (pt == &void_type && !sym->arity && is(")")) break;
            if (!pt || (pt->kind == VOID_TYPE && !is("(")) || (!ref && pt->kind == RECORD &&
                !pt->size) || sym->arity >= 1024) {
                fail("invalid callback parameter");
                return nullptr;
            }
            Token name = {};
            bool grouped = take("(");
            Type *owner = grouped ? method_owner() : nullptr;
            if (owner) take("const");
            bool by_ref = grouped && !owner && take("&");
            if (grouped && !owner && !by_ref && !expect("*", "expected callback pointer or reference")) return nullptr;
            if (identifier()) {
                name = tok;
                for (Parameter *q = sym->params; q; q = q->next)
                    if (same(q->name, name)) {
                        fail("duplicate parameter name");
                        return nullptr;
                    }
                next();
            }
            if (grouped) {
                if (!close()) return nullptr;
                pt = callback_signature(pt, owner != nullptr, owner != nullptr, ref, rv);
                if (owner) pt = member_pointer(owner, pt);
                if (!pt) return nullptr;
                ref = by_ref;
                rv = false;
            } else if (!ref && pt->kind == ARRAY) {
                pt = pointer(pt->base);
                if (!pt) return nullptr;
            }
            *tail = (Parameter *)unit->persistent.alloc(sizeof(Parameter));
            if (!*tail) {
                fail("out of memory");
                return nullptr;
            }
            (*tail)->name = name;
            (*tail)->type = !grouped && (ref || pt->kind == FUNCTION_TYPE) ? pointer(pt) : pt;
            if (!(*tail)->type) return nullptr;
            (*tail)->reference = ref;
            (*tail)->rvalue = rv;
            if (!signature_parameter(*tail)) return nullptr;
            // Keep the declared cv type visible until the end of the
            // prototype, but discard top-level cv in the function type.
            (*tail)->type = qualified_type((*tail)->type, false);
            if (!(*tail)->type) return nullptr;
            ++sym->arity;
            tail = &(*tail)->next;
            if (take("...")) {
                sym->variadic = true;
                break;
            }
        } while (take(","));
        if (!close()) return nullptr;
    }
    if (method) {
        if (!qualifiers(&sym->is_const, &sym->is_volatile)) return nullptr;
        if (is("&") || is("&&")) {
            sym->ref_qualifier = is("&") ? 'R' : 'O';
            next();
        }
    }
    if (condition) {
        condition->matched = match_exception(condition->parameter);
        if (!condition->matched && condition->model && is("noexcept") && !save_condition(condition)) return nullptr;
    }
    if (!parameter_slots(sym) || (!(condition && (condition->matched || condition->deferred)) &&
        !exception_spec(&sym->nonthrowing))) return nullptr;
    locals = saved;
    Type *type = function_type(sym);
    return bare ? type : pointer(type);
}

bool Parser::qualifiers(bool *read_only, bool *vol) {
    while (is("const") || is("volatile")) {
        bool *flag = is("const") ? read_only : vol;
        if (*flag) return fail("duplicate type qualifier");
        *flag = true;
        next();
    }
    return true;
}

// Adding const preserves volatile. Value deduction strips both top-level
// qualifiers. Use cv_type explicitly to remove only one of the two.
Type *Parser::qualified_type(Type *type, bool read_only) {
    return cv_type(type, read_only, type && read_only && type->is_volatile);
}

Type *Parser::cv_type(Type *type, bool read_only, bool vol) {
    if (!type || (type->read_only == read_only && type->is_volatile == vol) || type->kind == FUNCTION_TYPE) return type;
    if (!vol && type->kind == INT_TYPE) return read_only ? &const_int_type : &int_type;
    if (!vol && type->kind == CHAR_TYPE) return read_only ? &const_char_type : &char_type;
    Type *qualified = (Type *)unit->persistent.alloc(sizeof(Type));
    if (!qualified) {
        fail("out of memory");
        return nullptr;
    }
    *qualified = *type;
    qualified->read_only = read_only;
    qualified->is_volatile = vol;
    if (type->kind == ARRAY) {
        qualified->base = cv_type(type->base, read_only, vol);
        if (!qualified->base) return nullptr;
    }
    if (type->kind == RECORD && !type->size) {
        QualifiedRecord *entry = (QualifiedRecord *)unit->persistent.alloc(sizeof(QualifiedRecord));
        if (!entry) {
            fail("out of memory");
            return nullptr;
        }
        *entry = {qualified, unit->incomplete};
        unit->incomplete = entry;
    }
    return qualified;
}

static Type *expression_type(Node *value, bool *reference, bool *rvalue) {
    if (!value) return nullptr;
    if (value->function_designator) {
        *reference = !value->declared_type || value->declared_reference;
        if (rvalue) *rvalue = false;
        return value->type->base;
    }
    if (rvalue) *rvalue = value->declared_type ? value->declared_rvalue : value->xvalue;
    if (value->declared_type) {
        *reference = value->declared_reference;
        return value->declared_type;
    }
    *reference = lvalue(value) || value->xvalue;
    return value->type;
}

bool Parser::parameter_decltype(Token name) {
    if (!is("decltype")) return false;
    Lexer saved = lexer;
    Token start = tok;
    next();
    if (take("(") && same(tok, name)) {
        next();
        if (take(")")) return true;
    }
    lexer = saved;
    tok = start;
    return false;
}

bool Parser::exact_placeholder() {
    if (!is("decltype")) return false;
    Lexer saved = lexer;
    Token start = tok;
    next();
    if (take("(") && take("auto") && close()) return true;
    lexer = saved;
    tok = start;
    return false;
}

Type *Parser::declaration_type(bool *reference, bool *rvalue) {
    Type *type = base_type(reference, rvalue);
    if (!type) return nullptr;
    if (*reference && is("*")) {
        fail("cannot form pointer to reference");
        return nullptr;
    }
    if (take("const") && !*reference) type = qualified_type(type, true);
    type = stars(type);
    if (take("&&")) {
        if (rvalue && !*reference) *rvalue = true;
        *reference = true;
    } else if (take("&")) {
        if (rvalue) *rvalue = false;
        *reference = true;
    }
    if (*reference && qualified_function(type)) {
        fail("reference to a qualified function type");
        return nullptr;
    }
    if (type && *reference && type->kind == VOID_TYPE) {
        fail("cannot form void reference");
        return nullptr;
    }
    return type;
}

MemberAlias *Parser::member_alias(Type *owner, Token name) {
    if (!owner || owner->kind != RECORD) return nullptr;
    for (MemberAlias *m = unit->member_aliases; m; m = m->next)
        if (m->owner->name == owner->name && same(m->info.name, name)) return m;
    return nullptr;
}

MemberAlias *Parser::visible_member_alias(Token name) {
    Type *owner = class_scope ? class_scope : fn.symbol ? fn.symbol->owner : nullptr;
    if (!owner && fn.symbol && fn.symbol->friends) owner = fn.symbol->friends->grantor;
    MemberAlias *m = nullptr;
    while (owner && !m) {
        m = member_alias(owner, name);
        if (m) break;
        // Only probe inherited names when a type with this spelling exists.
        // A local variable can hide otherwise ambiguous base data members.
        for (MemberAlias *candidate = unit->member_aliases; candidate; candidate = candidate->next) {
            if (!same(candidate->info.name, name) || base_offset(owner, candidate->owner) == -1) continue;
            Type *declaring = member_owner(owner, name);
            m = member_alias(declaring, name);
            if (m && (!check_base(owner, declaring) || !accessible(declaring, m->access))) return nullptr;
            break;
        }
        if (m) break;
        MemberAlias *outer = unit->member_aliases;
        while (outer && (!outer->nested_class || outer->info.type->name != owner->name))
            outer = outer->next;
        if (!outer) break;
        if (same(outer->info.name, name)) return outer;
        owner = outer->owner;
    }
    for (Generic *g = lexical; !m && g; g = g->enclosing) m = member_alias(g->owner, name);
    return m;
}

MemberUsing *Parser::introduced(Type *owner, Token name) {
    if (!owner) return nullptr;
    for (MemberUsing *m = unit->member_usings; m; m = m->next)
        if (m->owner->name == owner->name && same(m->name, name)) return m;
    return nullptr;
}

bool Parser::using_item(Type *owner, int access, bool require_type) {
    Type *base = unqualified_name(nullptr, nullptr);
    if (!base || !expect("::", "expected a base qualifier") || !identifier())
        return fail("expected base member name");
    Token name = tok;
    next();
    return operator_name(&name, true) && introduce_member(owner, access, base, name, require_type);
}

bool Parser::introduce(Type *owner, int access) {
    do {
        bool require_type = take("typename");
        Lexer start = lexer, end = lexer;
        Token first = tok;
        bool expand = false;
        if (pack_type.length && !base_pattern(false, &end, &expand, true)) return false;
        if (!expand) {
            if (!using_item(owner, access, require_type)) return false;
            continue;
        }
        for (PackItem *item = pack; item; item = item->next) {
            expanding = item;
            lexer = start;
            tok = first;
            if (same(first, pack_type)) tok = item->type_name;
            if (!using_item(owner, access, require_type)) return false;
            if (!is("...") || lexer.offset != end.offset) return fail("invalid using pack pattern");
        }
        expanding = nullptr;
        lexer = end;
        next();
    } while (take(","));
    return semi();
}

bool Parser::introduce_member(Type *owner, int access, Type *base, Token name, bool require_type) {
    if (!base || base->kind != RECORD || base->name == owner->name || !check_base(owner, base))
        return fail("expected an accessible base class");
    Type *declaring = member_owner(base, name);
    if (!declaring || !check_base(base, declaring)) return fail("unknown base member");
    for (Field *f = owner->fields; f; f = f->next)
        if (same(f->name, name)) return fail("using conflicts with member field");
    if (member_alias(owner, name) || member_template(owner, name) || member_type_template(owner, name))
        return fail("conflicting member using declaration");
    MemberUsing *prior = introduced(owner, name);
    Symbol *local = lookup(name, owner);
    MemberAlias *alias = member_alias(declaring, name);
    if (alias) {
        if (local || prior || !accessible(declaring, alias->access))
            return fail("cannot introduce base type");
        MemberAlias *m = (MemberAlias *)unit->persistent.alloc(sizeof(MemberAlias));
        if (!m) return fail("out of memory");
        m->info = alias->info;
        m->owner = owner;
        m->access = access;
        m->next = unit->member_aliases;
        unit->member_aliases = m;
        return true;
    }
    Generic *inner = member_type_template(declaring, name);
    if (inner) {
        if (require_type || prior || local || !accessible(declaring, inner->access))
            return fail("cannot introduce base type template");
        Generic *view = (Generic *)unit->persistent.alloc(sizeof(Generic));
        if (!view) return fail("out of memory");
        *view = *inner;
        view->owner = owner;
        view->access = access;
        view->imported_type = inner->imported_type ? inner->imported_type : inner;
        view->next = unit->member_type_templates;
        unit->member_type_templates = view;
        return true;
    }
    if (require_type) return fail("expected base member type");
    Symbol *method = lookup(name, declaring);
    Field *field = declaring->fields;
    while (field && !same(field->name, name)) field = field->next;
    MemberUsing *source = introduced(declaring, name);
    if (source) {
        if (method) return fail("cannot reintroduce mixed local and imported overloads");
        for (; source; source = source->overload) {
            if (!accessible(declaring, source->access, owner) ||
                !bind_member(owner, access, source->declaring, name, source->field, source->functions))
                return false;
        }
        return true;
    }
    if (!method && !field) return fail("expected base field or function");
    if (field && !accessible(declaring, field->access, owner)) return false;
    for (Symbol *s = method; s; s = s->overload) {
        if (s->constructor || s->destructor) return fail("unsupported inherited special member");
        if (!accessible(declaring, s->access, s->is_static ? nullptr : owner)) return false;
    }
    return bind_member(owner, access, declaring, name, field, method);
}

static bool mixed_members(Symbol *head) {
    if (!head || !head->owner || head->arity < 0) return false;
    for (Symbol *s = head->overload; s; s = s->overload)
        if (s->is_static != head->is_static) return true;
    return false;
}

bool Parser::bind_member(Type *owner, int access, Type *declaring, Token name, Field *field, Symbol *method) {
    MemberUsing *prior = introduced(owner, name);
    Symbol *local = lookup(name, owner);
    if (mixed_members(method) || mixed_members(local))
        return fail("using a mixed static and non-static overload set is unsupported");
    if (local && (!method || method->arity < 0 || local->arity < 0 ||
                  local->is_static != method->is_static)) return fail("conflicting local member");
    for (MemberUsing *m = prior; m; m = m->overload) {
        if (declaring->name == m->declaring->name || !method || !m->functions ||
            method->arity < 0 || m->functions->arity < 0 || method->is_static != m->functions->is_static)
            return fail("duplicate or conflicting member using declaration");
    }
    MemberUsing *entry = (MemberUsing *)unit->persistent.alloc(sizeof(MemberUsing));
    if (!entry) return fail("out of memory");
    *entry = {owner, declaring, name, access, field, method, unit->member_usings, prior};
    unit->member_usings = entry;
    return true;
}

// Keep a reference on the return type of a function typedef, and
// distinguish it from a typedef that is itself a reference.
Type *Parser::typedef_declarator(Type *type, Token *name, bool *reference, bool *rvalue, bool global) {
    if (!type) return nullptr;
    bool grouped = take("(");
    if (!grouped) {
        if (!identifier() || (global && !qualify())) {
            fail("invalid typedef");
            return nullptr;
        }
        *name = tok;
        next();
        if (is("[") && !*reference) return array(type, 0, true);
        if (!is("(")) return type;
    }
    bool ref = *reference, rv = *rvalue;
    *reference = false;
    *rvalue = false;
    return grouped ? callback(type, name, global, ref, rv) :
                     callback_signature(type, true, true, ref, rv);
}

bool Parser::declare_member_alias(Type *owner, int access) {
    bool using_name = is("using");
    next();
    Token name = tok;
    if (using_name) {
        Lexer look = lexer;
        Token marker;
        if (!next_token(&look, &marker, &state->error)) return false;
        if (!matches(marker, "=")) return introduce(owner, access);
        if (!identifier()) return fail("expected nested type name");
        next();
        if (!expect("=", "expected '=' in member alias")) return false;
    }
    bool ref = false, rv = false;
    Type *target = using_name ? type_identity(&ref, &rv) : declaration_type(&ref, &rv);
    if (!using_name) target = typedef_declarator(target, &name, &ref, &rv, false);
    if (!target || !semi()) return false;
    if (same(*owner->name, name) || lookup(name, owner) || member_enumerator(owner, name) ||
        introduced(owner, name) || member_alias(owner, name) ||
        member_template(owner, name) || member_type_template(owner, name))
        return fail("conflicting nested type");
    for (Field *f = owner->fields; f; f = f->next)
        if (same(f->name, name)) return fail("nested type conflicts with field");
    MemberAlias *m = (MemberAlias *)unit->persistent.alloc(sizeof(MemberAlias));
    if (!m) return fail("out of memory");
    m->info = {name, target, nullptr, ref, rv, nullptr, 0};
    m->owner = owner;
    m->access = access;
    m->next = unit->member_aliases;
    unit->member_aliases = m;
    return true;
}

Type *Parser::base_type(bool *reference, bool *rvalue) {
    bool read_only = false, vol = false;
    if (!qualifiers(&read_only, &vol)) return nullptr;
    bool dependent = take("typename");
    Type *type = unqualified_name(reference, rvalue, nullptr, 0, &read_only, &vol);
    bool nested = false;
    while (type && type->kind == RECORD && is("::")) {
        Lexer saved = lexer;
        Token sep = tok;
        next();
        bool disambiguator = take("template");
        Type *declaring = member_owner(type, tok);
        Generic *inner = member_type_template(declaring, tok);
        if (inner) {
            if (!check_base(type, declaring)) return nullptr;
            if (reference && *reference) {
                fail("cannot qualify a reference type");
                return nullptr;
            }
            type = instantiate(inner, nullptr, reference, rvalue);
            nested = true;
            continue;
        }
        MemberAlias *m = disambiguator ? nullptr : member_alias(declaring, tok);
        // In D::B::f the intermediate name may be an injected base class
        // name. A declaration hiding that name still wins ordinary lookup.
        if (!m && !disambiguator && identifier()) {
            Type *injected = record(tok);
            if (injected && type->name != injected->name &&
                (!declaring || declaring->name == injected->name) &&
                base_offset(type, injected) != -1) {
                if (!check_base(type, injected)) return nullptr;
                type = injected;
                nested = true;
                next();
                continue;
            }
        }
        if (!m) {
            lexer = saved;
            tok = sep;
            break;
        }
        if (!check_base(type, declaring) || !accessible(m->owner, m->access)) return nullptr;
        if ((reference && *reference) || (m->info.reference && !reference)) {
            fail("invalid reference in qualified type");
            return nullptr;
        }
        if (reference) *reference = m->info.reference;
        if (rvalue) *rvalue = m->info.rvalue;
        type = m->info.type;
        nested = true;
        next();
    }
    if (dependent && !nested) {
        fail("expected qualified type after typename");
        return nullptr;
    }
    if (!type || !qualifiers(&read_only, &vol)) return nullptr;
    if ((read_only || vol) && !(reference && *reference))
        return cv_type(type, read_only || type->read_only, vol || type->is_volatile);
    return type;
}

static bool contains_at(Type *type, Type *target, int offset) {
    if (offset < 0 || offset >= type->size) return false;
    if (type->kind == ARRAY) return contains_at(type->base, target, offset % type->base->size);
    if (type->kind != RECORD) return false;
    if (!offset && type->name == target->name) return true;
    for (Field *f = type->fields; f; f = f->next)
        if (contains_at(f->type, target, offset - f->offset)) return true;
    return false;
}

static bool address_conflict(Type *a, int x, Type *b, int y) {
    if (x + a->size <= y || y + b->size <= x) return false;
    if (a->kind == ARRAY) {
        int start = x >= y ? 0 : (y - x) / a->base->size * a->base->size;
        for (int i = start; i < a->size && x + i < y + b->size; i += a->base->size)
            if (address_conflict(a->base, x + i, b, y)) return true;
        return false;
    }
    if (a->kind != RECORD) return false;
    if (contains_at(b, a, x - y)) return true;
    for (Field *f = a->fields; f; f = f->next)
        if (address_conflict(f->type, x + f->offset, b, y)) return true;
    return false;
}

static int class_offset(Type *owner, Type *part, int start, int alignment, Field *primary = nullptr) {
    int pos = align_to(start, alignment);
    for (;;) {
        Field *f = owner->fields;
        while (f && (f->sharing < 0 || !address_conflict(f->type, f->offset, part, pos))) f = f->next;
        if (!f && (!primary || !address_conflict(primary->type, 0, part, pos))) return pos;
        pos += alignment;
    }
}

// Itanium leaves POD tail padding intact. For a derived class the next
// subobject may start immediately after the last data-bearing member.
int Parser::base_bytes(Type *type) {
    if (empty_class(type)) return 0;
    if (type->info && type->info->virtuals) return type->info->nonvirtual_size;
    if (type->fields && type->fields->name.length && !nontrivial(type, 0)) return type->size;
    int end = has_vptr(type) ? 8 : 0;
    if (type->info && type->info->bit_extent > end) end = type->info->bit_extent;
    for (Field *f = type->fields; f; f = f->next) {
        if (f->bit_width) continue;
        int n = f->name.length ? f->type->size : base_bytes(f->type);
        if (n && f->offset + n > end) end = f->offset + n;
    }
    return end;
}

// Find the outer ellipsis without consuming an inner expansion such as
// Holder<T...>. During the first pass over a constructor, the same scan
// skips the initializer before the complete class scope is available.
bool Parser::base_pattern(bool initializer, Lexer *end, bool *expand, bool importing) {
    Lexer scan = lexer;
    Token part = tok;
    int angle = 0, nesting = 0;
    bool args = false, found = false;
    *expand = false;
    for (;;) {
        if (importing && !angle && !nesting && matches(part, ";")) return true;
        if (part.kind == TK_END || matches(part, ";")) return fail("incomplete base or initializer");
        if (!nesting && !angle) {
            if (matches(part, "...")) {
                if (!found && (!initializer || fn.symbol)) return fail("expected a parameter pack");
                *expand = true;
                *end = scan;
                return true;
            }
            if (args || matches(part, ",") || (!initializer && matches(part, "{"))) {
                if (initializer && !args) return fail("expected subobject initializer");
                return true;
            }
            if (initializer && (matches(part, "(") || matches(part, "{"))) args = true;
        }
        if (pack_name(part)) found = true;
        if (matches(part, "(") || matches(part, "{") || matches(part, "[")) ++nesting;
        else if (matches(part, ")") || matches(part, "}") || matches(part, "]")) --nesting;
        else if (!nesting) {
            if (matches(part, "<")) ++angle;
            else if (matches(part, ">")) --angle;
            else if (matches(part, ">>")) angle -= 2;
        }
        if (nesting < 0 || angle < 0) return fail("invalid base or initializer");
        if (args && !nesting) *end = scan;
        if (!next_token(&scan, &part, &state->error)) return false;
    }
}

bool Parser::add_base(Type *type, int access, bool shared, int *size, int *extent) {
    Type *base = base_type();
    if (!base || base->kind != RECORD || !base->size || base->read_only)
        return fail("expected a complete base class");
    if (union_type(base)) return fail("a union cannot be a base class");
    if (base->info && base->info->sealed) return fail("cannot derive from a final class");
    for (Field *f = type->fields; f; f = f->next)
        if (base->name == f->type->name) return fail("duplicate direct base class");
    int bytes = shared ? 0 : base_bytes(base);
    int offset = shared ? 0 : class_offset(type, base, bytes ? *size : 0, base->align);
    if (offset > 16777216 - base->size) return fail("base class layout too large");
    Field *part = (Field *)unit->persistent.alloc(sizeof(Field));
    if (!part) return fail("out of memory");
    *part = {{}, base, offset, type->fields, access, false, false, false, false, 0, nullptr, nullptr, 0, 0, 0, 0};
    part->sharing = shared ? -1 : 0;
    type->fields = part;
    if (base->align > type->align) type->align = base->align;
    if (bytes) *size = offset + bytes;
    if (!shared && offset + base->size > *extent) *extent = offset + base->size;
    return true;
}

static Field *lifetime_fields(Type *type) {
    return type->info && type->info->virtuals ? type->info->virtuals : type->fields;
}

// Construction order is depth-first, left to right. A primary base must
// retain its original vbase slot numbers even when it is declared later.
bool Parser::add_shared(Type *owner, Type *base, Type *primary) {
    if (virtual_base(owner, base)) return true;
    ClassInfo *info = owner->info;
    Field **tail = &info->virtuals;
    while (*tail) tail = &(*tail)->next;
    Field *part = (Field *)unit->persistent.alloc(sizeof(Field));
    if (!part) return fail("out of memory");
    part->type = base;
    Field *known = primary ? virtual_base(primary, base) : nullptr;
    part->sharing = known ? known->sharing : ++info->virtual_count;
    *tail = part;
    return true;
}

// Clone only the nonvirtual portion of each subobject. The virtual
// regions are added separately, exactly once for the whole object.
bool Parser::inherit_tables(Type *owner, Field *base, DispatchTable **last) {
    if (!has_vptr(base->type)) return true;
    Type *region = base->sharing > 0 ? base->type : nullptr;
    for (DispatchTable *src = &base->type->info->primary; src; src = src->next) {
        if (src->region) continue;
        int offset = base->offset + src->offset;
        DispatchTable *dest = &owner->info->primary;
        if (region || offset) {
            dest = (DispatchTable *)unit->persistent.alloc(sizeof(DispatchTable));
            if (!dest) return fail("out of memory");
            (*last)->next = dest;
            *last = dest;
            dest->view = src->view;
        }
        dest->offset = offset;
        dest->region = region;
        dest->count = src->count;
        VirtualSlot **tail = &dest->slots;
        for (VirtualSlot *v = src->slots; v; v = v->next) {
            *tail = (VirtualSlot *)unit->persistent.alloc(sizeof(VirtualSlot));
            if (!*tail) return fail("out of memory");
            **tail = *v;
            (*tail)->next = nullptr;
            (*tail)->region = region;
            (*tail)->adjustment += base->offset;
            tail = &(*tail)->next;
        }
    }
    return true;
}

// Compare the final overriders arriving along every path to a shared
// vptr. Distinct occurrences of the same method still need a unique this.
static void merge_overrides(Type *type, Field *base) {
    if (!has_vptr(base->type)) return;
    for (DispatchTable *src = &base->type->info->primary; src; src = src->next) {
        if (!src->region) continue;
        DispatchTable *table = &type->info->primary;
        while (table && (table->region != src->region || table->offset != src->offset)) table = table->next;
        if (!table) continue;
        VirtualSlot *to = table->slots;
        for (VirtualSlot *v = src->slots; v; v = v->next) {
            Type *region = v->region ? v->region : base->sharing > 0 ? base->type : nullptr;
            int delta = v->adjustment + (v->region ? 0 : base->offset);
            if (v->method == to->method) {
                if (region != to->region || delta != to->adjustment) to->conflict = true;
            } else if (base_offset(v->method->owner, to->method->owner) != -1) {
                to->method = v->method;
                to->region = region;
                to->adjustment = delta;
                to->result_delta = v->result_delta;
            } else if (base_offset(to->method->owner, v->method->owner) == -1) to->conflict = true;
            to = to->next;
        }
    }
}

bool Parser::finish_layout(Type *type, int size) {
    ClassInfo *info = type->info;
    if (info && info->virtuals) {
        info->nonvirtual_size = size;
        Field *last = nullptr;
        for (Field *f = info->virtuals; f; f = f->next) {
            size = align_to(size, f->type->align);
            f->offset = size;
            int bytes = base_bytes(f->type);
            if (size > 16777216 - f->type->size) return fail("virtual base layout too large");
            size += bytes ? bytes : 1;
            last = f;
        }
        last->next = type->fields;
        for (Field *f = info->virtuals; f && !f->name.length; f = f->next) {
            if (f->sharing < 0) f->offset = virtual_base(type, f->type)->offset;
            else if (f->type->info && f->type->info->virtuals) f->context_index = ++info->contexts;
        }
    }
    type->size = align_to(size ? size : 1, type->align);
    return true;
}

// Reserve the primary vptr before laying out fields, even when the first
// virtual declaration follows data. Nested class and function bodies have
// independent scopes. The real declarator pass validates each specifier.
bool Parser::prepare_dispatch(Type *type, bool sealed, int *size, int *extent) {
    Field *base = type->fields;
    Field *primary = nullptr;
    bool dynamic = false;
    for (Field *f = base; f; f = f->next) {
        if (f->sharing < 0 || has_vptr(f->type)) dynamic = true;
        if (!f->sharing && has_vptr(f->type)) primary = f;
    }
    if (!dynamic) {
        Lexer scan = lexer;
        Token part = tok;
        int nesting = 0;
        while (part.kind != TK_END) {
            if (!nesting && matches(part, "virtual")) {
                dynamic = true;
                break;
            }
            if (matches(part, "{")) ++nesting;
            if (matches(part, "}") && --nesting < 0) break;
            if (!next_token(&scan, &part, &state->error)) return false;
        }
    }
    if (!dynamic && !sealed) return true;
    ClassInfo *info = (ClassInfo *)unit->persistent.alloc(sizeof(ClassInfo));
    if (!info) return fail("out of memory");
    type->info = info;
    info->sealed = sealed;
    info->local = fn.symbol != nullptr;
    if (!dynamic) return true;
    if (type->align < 8) type->align = 8;
    // Layout and initialization have different orders. Place the first
    // dynamic base at zero, then walk the others in declaration order.
    // Only already placed subobjects participate in empty-base conflicts.
    Field *ordered = nullptr;
    while (base) {
        Field *part = base;
        base = base->next;
        part->next = ordered;
        ordered = part;
    }
    *size = primary ? base_bytes(primary->type) : 8;
    *extent = primary ? align_to(*size, primary->type->align) : 8;
    info->primary.view = type;
    if (primary) info->virtual_count = primary->type->info->virtual_count;
    type->fields = nullptr;
    if (primary) primary->offset = 0;
    Field *reserved = primary;
    while (ordered) {
        Field *part = ordered;
        ordered = part->next;
        Type *main_base = primary ? primary->type : nullptr;
        if (part->type->info)
            for (Field *v = part->type->info->virtuals; v && v->sharing > 0; v = v->next)
                if (!add_shared(type, v->type, main_base)) return false;
        if (part->sharing < 0) {
            if (!add_shared(type, part->type, main_base)) return false;
        } else if (part != primary) {
            int bytes = base_bytes(part->type);
            int pos = class_offset(type, part->type, bytes ? *size : 0, part->type->align, reserved);
            if (pos > 16777216 - part->type->size) return fail("base class layout too large");
            part->offset = pos;
            if (bytes) *size = pos + bytes;
            int end = pos + (bytes ? align_to(bytes, part->type->align) : 1);
            if (end > *extent) *extent = end;
        }
        if (part == primary) reserved = nullptr;
        part->next = type->fields;
        type->fields = part;
    }
    DispatchTable *last = &info->primary;
    for (Field *f = type->fields; f; f = f->next)
        if (!f->sharing && !inherit_tables(type, f, &last)) return false;
    for (Field *f = info->virtuals; f; f = f->next)
        if (!inherit_tables(type, f, &last)) return false;
    for (Field *f = info->virtuals; f; f = f->next) merge_overrides(type, f);
    for (Field *f = type->fields; f; f = f->next)
        if (!f->sharing) merge_overrides(type, f);
    return true;
}

bool Parser::base_list(Type *type, int default_access, int *size, int *extent) {
    do {
        int access = default_access;
        bool shared = take("virtual");
        if (take("public")) access = MEMBER_PUBLIC;
        else if (take("private")) access = MEMBER_PRIVATE;
        else if (take("protected")) access = MEMBER_PROTECTED;
        if (!shared) shared = take("virtual");
        Lexer start = lexer, end = lexer;
        Token first = tok;
        bool expand = false;
        if (pack_type.length && !base_pattern(false, &end, &expand)) return false;
        if (!expand) {
            if (!add_base(type, access, shared, size, extent)) return false;
            continue;
        }
        for (PackItem *item = pack; item; item = item->next) {
            expanding = item;
            lexer = start;
            tok = first;
            if (same(first, pack_type)) tok = item->type_name;
            if (!add_base(type, access, shared, size, extent)) return false;
            if (!is("...") || lexer.offset != end.offset) return fail("invalid base pack pattern");
        }
        expanding = nullptr;
        lexer = end;
        next();
    } while (take(","));
    return true;
}

// Keep one lookup name for the unary and binary forms of +, -, * and &.
// Mangling distinguishes the two forms after the arity is known.
struct OperatorId {
    char spelling[4], code[4];
};

static const OperatorId operator_ids[] = {
    {"+", "@pl"}, {"-", "@mi"}, {"*", "@ml"}, {"/", "@dv"}, {"%", "@rm"},
    {"&", "@an"}, {"|", "@or"}, {"^", "@eo"}, {"~", "@co"}, {"!", "@nt"},
    {"&&", "@aa"}, {"||", "@oo"}, {"==", "@eq"}, {"!=", "@ne"},
    {"<", "@lt"}, {"<=", "@le"}, {">", "@gt"}, {">=", "@ge"},
    {"<<", "@ls"}, {">>", "@rs"}, {"=", "@aS"}, {"+=", "@pL"},
    {"-=", "@mI"}, {"*=", "@mL"}, {"/=", "@dV"}, {"%=", "@rM"},
    {"&=", "@aN"}, {"|=", "@oR"}, {"^=", "@eO"}, {"<<=", "@lS"},
    {">>=", "@rS"}, {",", "@cm"}, {"++", "@pp"}, {"--", "@mm"},
    {"->", "@pt"}, {"->*", "@pm"}
};

static const char *operator_code(const char *spelling) {
    for (size_t i = 0; i < sizeof(operator_ids) / sizeof(*operator_ids); ++i)
        if (!strcmp(spelling, operator_ids[i].spelling)) return operator_ids[i].code;
    return nullptr;
}

static bool operator_type(Type *type) {
    return type->kind == RECORD || enum_type(type);
}

// Keep the suffix separate from the quoted spelling used by decode().
static Token split_quoted(Token *part) {
    size_t end = part->length;
    while (end && part->text[end - 1] != '"' && part->text[end - 1] != 39) --end;
    Token suffix = {TK_WORD, part->at, part->text + end, part->length - end};
    part->length = end;
    return suffix;
}

bool Parser::literal_name(Token *name, Token suffix) {
    if (!suffix.length || suffix.length > 1021 || suffix.text[0] != '_')
        return fail("expected user-defined literal suffix beginning with '_'");
    for (size_t i = 1; i < suffix.length; ++i) {
        char c = suffix.text[i];
        if (c != '_' && !(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
            !(c >= '0' && c <= '9')) return fail("invalid literal suffix");
    }
    char *text = (char *)unit->persistent.alloc(suffix.length + 4);
    if (!text) return fail("out of memory");
    memcpy(text, "@li", 3);
    memcpy(text + 3, suffix.text, suffix.length);
    *name = {TK_WORD, suffix.at, text, suffix.length + 3};
    return true;
}

Symbol *Parser::operator_lookup(Token name, Generic **model) {
    ScopeName *nearest = nullptr;
    for (ScopeName *s = names; s; s = s->next) {
        size_t len = s->area.length;
        if (!len || len > area.length || (nearest && len <= nearest->area.length) ||
            (len != area.length && area.text[len] != '$') || !same(s->spelling, name)) continue;
        if (!memcmp(area.text, s->area.text, len)) nearest = s;
    }
    if (nearest) name = nearest->imported ? nearest->imported->qualified : nearest->qualified;
    else {
        bool directive = false;
        ScopeName *imported = imported_name(name, &directive);
        if (directive && (lookup(name) || generic(name, true))) {
            fail("ambiguous operator in namespace import");
            return nullptr;
        }
        if (imported) name = imported->qualified;
    }
    if (model) *model = generic(name, true);
    return lookup(name);
}

static bool allocation_name(Token name) {
    return matches(name, "@nw") || matches(name, "@na");
}

static bool deallocation_name(Token name) {
    return matches(name, "@dl") || matches(name, "@da");
}

bool Parser::operator_name(Token *name, bool importing) {
    if (!matches(*name, "operator")) return true;
    if (tok.kind == TK_QUOTED) {
        Token quotes = tok;
        Token suffix = split_quoted(&quotes);
        if (!matches(quotes, "\"\"")) return fail("expected empty literal operator string");
        next();
        if (!suffix.length) {
            if (!identifier()) return fail("missing literal suffix");
            suffix = tok;
            next();
        }
        return literal_name(name, suffix);
    }
    if (is("new") || is("delete")) {
        bool allocate = is("new");
        next();
        bool array = take("[");
        if (array && !expect("]", "expected ']' in allocation operator")) return false;
        name->text = allocate ? (array ? "@na" : "@nw") : (array ? "@da" : "@dl");
    } else if (take("[")) {
        if (!expect("]", "expected ']' after operator[")) return false;
        name->text = "@ix";
    } else if (take("(")) {
        if (!close()) return false;
        name->text = "@cl";
    } else {
        if (importing) return fail("unsupported operator in using declaration");
        const char *code = nullptr;
        for (size_t i = 0; i < sizeof(operator_ids) / sizeof(*operator_ids); ++i)
            if (is(operator_ids[i].spelling)) code = operator_ids[i].code;
        if (!code) return fail("unsupported operator name");
        name->text = code;
        next();
    }
    name->length = 3;
    return importing || is("(") || is("<") || fail("expected operator parameter list");
}

bool Parser::free_operator_name(Token *name) {
    if (!operator_name(name)) return false;
    if (instantiating && (instantiating->literal_template || instantiating->operator_template) && !fn.symbol) {
        *name = instance_name;
        return true;
    }
    if (!area.length) return true;
    if (allocation_name(*name) || deallocation_name(*name))
        return fail("allocation functions must be global or class members");
    Token resume = tok;
    tok = *name;
    if (!qualify()) return false;
    *name = tok;
    tok = resume;
    return true;
}

bool Parser::operator_parameters(Token name, Type *owner, Parameter *params, int arity,
                                 bool variadic, bool defaults, bool c_linkage, bool is_static) {
    size_t start = name.length;
    while (start && name.text[start - 1] != '$') --start;
    if (name.length - start > 3 && !memcmp(name.text + start, "@li", 3)) {
        if (owner || c_linkage || defaults || variadic || !params || params->reference)
            return fail("invalid literal operator declaration");
        Type *first = params->type;
        if (arity == 1 && (first->kind == ULLONG_TYPE || character_type(first))) return true;
        if (first->kind == POINTER && first->base->read_only && character_type(first->base)) {
            if (arity == 1 && first->base->kind == CHAR_TYPE) return true;
            if (arity == 2 && !params->next->reference && params->next->type->kind == ULONG_TYPE)
                return true;
        }
        return fail("invalid literal operator parameters");
    }
    if (name.length < 3 || name.text[name.length - 3] != '@') return true;
    name.text += name.length - 3;
    name.length = 3;
    if (is_static || c_linkage) return fail("invalid operator linkage or static member");
    if (!owner) {
        if (matches(name, "@cl") || matches(name, "@ix") || matches(name, "@pt") || matches(name, "@aS"))
            return fail("operator must be a member");
        bool found = false;
        for (Parameter *p = params; p; p = p->next)
            if (operator_type(p->reference ? p->type->base : p->type)) found = true;
        if (!found) return fail("non-member operator needs a class or enum operand");
    }
    if (matches(name, "@cl")) return true;
    if (variadic || defaults) return fail("invalid operator parameter list");
    int count = arity + (owner != nullptr);
    if (!operator_shape(name, count)) return false;
    if (count == 2 && (matches(name, "@pp") || matches(name, "@mm"))) {
        Parameter *dummy = owner ? params : params->next;
        return dummy->type->kind == INT_TYPE || fail("postfix operator requires an int parameter");
    }
    return true;
}

// Reject non-dependent errors even if the template is never instantiated.
// Concrete specializations are checked again by operator_parameters.
bool Parser::operator_pattern(Generic *g) {
    Token op = g->name;
    op.text += op.length - 3;
    op.length = 3;
    if (!g->owner && (matches(op, "@cl") || matches(op, "@ix") || matches(op, "@pt") || matches(op, "@aS")))
        return fail("operator must be a member");
    if (matches(op, "@cl")) return true;
    if (g->ellipsis) return fail("invalid operator parameter list");
    int count = g->owner ? 1 : 0;
    bool possible = g->owner != nullptr, pack = false;
    for (Pattern *p = g->parameters; p; p = p->next) {
        if (p->has_default) return fail("invalid operator parameter list");
        if (p->expansion) pack = true;
        else ++count;
        if (!p->pointer && (!p->fixed || operator_type(p->fixed))) possible = true;
        if (count == 2 && (matches(op, "@pp") || matches(op, "@mm")) &&
            (p->reference || p->pointer || (p->fixed && p->fixed->kind != INT_TYPE)))
            return fail("postfix operator requires an int parameter");
    }
    if (!possible) return fail("non-member operator needs a class or enum operand");
    return (pack && count <= 1) || operator_shape(op, count);
}

bool Parser::operator_shape(Token name, int count) {
    if (count != 1 && count != 2) return fail("invalid operator arity");
    if (matches(name, "@pp") || matches(name, "@mm")) return true;
    if (matches(name, "@pl") || matches(name, "@mi") || matches(name, "@ml") || matches(name, "@an"))
        return true;
    bool unary_only = matches(name, "@nt") || matches(name, "@co") || matches(name, "@pt");
    return count == (unary_only ? 1 : 2) || fail("wrong number of operator operands");
}

Node *Parser::increment_method(Node *object, int delta, bool post) {
    Node *dummy = post ? node(NUM) : nullptr;
    if (post && !dummy) return nullptr;
    Node *call_node = operator_call(delta > 0 ? "@pp" : "@mm", object, dummy);
    return call_node ? call_node : bad("no matching increment or decrement operator");
}

// A friend declared inside a class has namespace linkage and no receiver.
// Defer the body like a member definition so the grantor is complete.
bool Parser::friend_function() {
    bool required = take("constexpr");
    bool shared = take("inline");
    bool infer = take("auto");
    bool ref = false, rv = false;
    Type *result = infer ? &void_type : declaration_type(&ref, &rv);
    if (ref) result = pointer(result);
    if (!result || !identifier()) return fail("expected friend function");
    if (!is("operator") && !qualify()) return false;
    Token name = tok;
    next();
    if (matches(name, "operator") && !free_operator_name(&name)) return false;
    if (!is("(")) return fail("expected friend function parameters");
    return declarator(result, name, nullptr, true, false, false, false, false, false,
                      required, shared || required, infer, ref, false, false, false, rv);
}

// SysV x86-64 allocates low bits first. Adjacent declarations can
// share bytes even when their declared integer types differ, provided
// the new field fits in a naturally aligned unit of its own type.
bool Parser::bit_field(Type *owner, Type *type, Token name, int access, bool writable_field,
                       int *size, int *position) {
    bool unnamed = matches(name, ":");
    if (representation(type)->kind >= FLOAT_TYPE || (unnamed && writable_field))
        return fail("expected integral or enumeration bit-field");
    int32_t width;
    Node *bound = expr(2);
    if (!bound || bound->type->kind >= FLOAT_TYPE || !constant(bound, &width) ||
        width < 0 || (!unnamed && !width)) return fail("invalid bit-field width");
    if (is("=") || is("{")) return fail("bit-field default initializer requires C++20");
    int unit_bits = 8 * type->size;
    int alignment = type->align;
    int start = *position < 0 ? 8 * *size : *position;
    if (width > unit_bits) {
        // The Itanium C++ ABI aligns an oversized field as the widest
        // integer fitting in its declared width. Excess bits are padding.
        if (width >= 128) return fail("bit-field needs unsupported extended integer alignment");
        alignment = width >= 64 ? 8 : width >= 32 ? 4 : width >= 16 ? 2 : 1;
        start = align_to(start, 8 * alignment);
    } else if (!width || start % unit_bits + width > unit_bits) start = align_to(start, unit_bits);
    if (start > 8 * 16777216 - width) return fail("class layout too large");
    *position = start + width;
    *size = (*position + 7) / 8;
    if (!width) return true;
    if (!owner->info) {
        owner->info = (ClassInfo *)unit->persistent.alloc(sizeof(ClassInfo));
        if (!owner->info) return fail("out of memory");
        owner->info->local = fn.symbol != nullptr;
    }
    owner->info->bit_extent = *size;
    if (unnamed) return true;
    Field *f = (Field *)unit->persistent.alloc(sizeof(Field));
    if (!f) return fail("out of memory");
    *f = {name, type, start / 8, owner->fields, access, false, false, writable_field, false, 0,
          nullptr, nullptr, 0, 0, start % 8, type->kind == BOOL_TYPE ? 1 : width > unit_bits ? unit_bits : width};
    owner->fields = f;
    if (alignment > owner->align) owner->align = alignment;
    return true;
}

// Validate every visible name before appending the implicit storage
// field. Its nested groups have already checked their own members.
bool Parser::inject_members(Type *owner, Type *group) {
    for (Field *v = group->fields; v; v = v->next) {
        if (v->access) return fail("anonymous union members must be public");
        if (anonymous_union(v)) {
            if (!inject_members(owner, v->type)) return false;
            continue;
        }
        if (lookup(v->name, owner) || member_alias(owner, v->name) ||
            member_template(owner, v->name) || member_type_template(owner, v->name))
            return fail("conflicting anonymous member");
        for (Field *prev = owner->fields; prev; prev = prev->next)
            if (same(prev->name, v->name) || variant_named(prev, v->name))
                return fail("duplicate anonymous member");
    }
    return true;
}

Type *Parser::unqualified_name(bool *reference, bool *rvalue, Type *parent, int type_access, bool *read_only, bool *vol) {
    if (take("__builtin_va_list")) {
        if (unit->va_list_type) return unit->va_list_type;
        // SysV passes the one-element array as a pointer. Keep the tag
        // private to this unit, even when several headers alias it.
        Token *tag = (Token *)unit->persistent.alloc(sizeof(Token));
        Type *entry = (Type *)unit->persistent.alloc(sizeof(Type));
        Field *fields = (Field *)unit->persistent.alloc(4 * sizeof(Field));
        Type *address = pointer(&void_type);
        if (!tag || !entry || !fields || !address) {
            fail("out of memory");
            return nullptr;
        }
        *tag = {TK_WORD, tok.at, "__va_list_tag", 13};
        *entry = {RECORD, 24, 8, nullptr, tag, fields, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
        const char *names[4] = {"gp_offset", "fp_offset", "overflow_arg_area", "reg_save_area"};
        for (int i = 0; i < 4; ++i) {
            fields[i].name = {TK_WORD, tok.at, names[i], strlen(names[i])};
            fields[i].type = i < 2 ? &uint_type : address;
            fields[i].offset = i < 2 ? i * 4 : (i - 1) * 8;
            if (i < 3) fields[i].next = &fields[i + 1];
        }
        unit->va_list_type = bounded_array(entry, 1);
        return unit->va_list_type;
    }
    bool all_extents = is("__remove_all_extents");
    if (all_extents || is("__remove_extent")) {
        next();
        if (!expect("(", "expected '(' after array transformation")) return nullptr;
        bool ref = false, rv = false;
        Type *type = type_identity(&ref, &rv);
        if (!type || !close()) return nullptr;
        if (ref) {
            if (!reference) {
                fail("expected a non-reference type");
                return nullptr;
            }
            *reference = true;
            if (rvalue) *rvalue = rv;
        } else {
            while (type->kind == ARRAY) {
                type = type->base;
                if (!all_extents) break;
            }
        }
        return type;
    }
    if (take("__underlying_type")) {
        if (!expect("(", "expected '(' after __underlying_type")) return nullptr;
        bool ref = false;
        Type *type = declaration_type(&ref);
        if (!type || !close()) return nullptr;
        if (ref || !enum_type(type)) {
            fail("expected enum type");
            return nullptr;
        }
        return type->base;
    }
    if (take("decltype")) {
        if (!expect("(", "expected '(' after decltype")) return nullptr;
        Node *operand = query_operand(0);
        if (!operand || !close()) return nullptr;
        bool ref = false;
        Type *type = expression_type(operand, &ref, rvalue);
        if (ref && !reference) {
            fail("reference type unsupported here");
            return nullptr;
        }
        if (reference) *reference = ref;
        return type;
    }
    if (take("float")) return &float_type;
    if (take("double")) return &double_type;
    if (take("void"))
        return &void_type;
    // The sign, width and base specifiers can occur in any order.
    int sign = 0, width = 0;
    bool has_int = false, has_char = false;
    for (;;) {
        if (!sign && take("unsigned")) sign = 1;
        else if (!sign && take("signed")) sign = -1;
        else if (!has_char && width >= 0 && width < 2 && take("long")) ++width;
        else if (!has_char && !width && take("short")) width = -1;
        else if (!has_int && !has_char && take("int")) has_int = true;
        else if (!width && !has_int && !has_char && take("char")) has_char = true;
        else if (read_only && (sign || width || has_int || has_char) && (is("const") || is("volatile"))) {
            if (!qualifiers(read_only, vol)) return nullptr;
        }
        else break;
    }
    if (has_char) return sign > 0 ? &uchar_type : sign < 0 ? &schar_type : &char_type;
    if (width == 2) return sign > 0 ? &ullong_type : &llong_type;
    if (width == 1) return sign > 0 ? &ulong_type : &long_type;
    if (width == -1) return sign > 0 ? &ushort_type : &short_type;
    if (has_int || sign) return sign > 0 ? &uint_type : &int_type;
    if (take("bool")) return &bool_type;
    if (take("wchar_t")) return &wchar_type;
    if (take("char16_t")) return &char16_type;
    if (take("char32_t")) return &char32_type;
    if (take("enum")) {
        if (record(tok)) {
            MemberAlias *m = qualified_enum();
            if (!m || !accessible(m->owner, m->access)) return nullptr;
            next();
            return m->info.type;
        }
        Type *known = alias(tok);
        MemberAlias *m = visible_member_alias(tok);
        if (!known || (enum_type(known) && !same(tok, *known->name) && !(m && m->enum_tag))) {
            fail("expected an enum name");
            return nullptr;
        }
    }
    MemberAlias *nested = visible_member_alias(tok);
    if (nested) {
        if (nested->info.reference && !reference) {
            fail("reference alias unsupported here");
            return nullptr;
        }
        if (reference) *reference = nested->info.reference;
        if (rvalue) *rvalue = nested->info.rvalue;
        next();
        return nested->info.type;
    }
    Generic *g = generic(tok);
    if (g) return instantiate(g, nullptr, reference, rvalue);
    for (Alias *a = aliases; a; a = a->next) {
        if (!same(a->name, tok)) continue;
        if (a->reference && !reference) {
            fail("reference alias unsupported here");
            return nullptr;
        }
        if (reference) *reference = a->reference;
        if (rvalue) *rvalue = a->rvalue;
        next();
        return a->type;
    }
    int access = is("class") ? MEMBER_PRIVATE : MEMBER_PUBLIC;
    bool overlap = take("union");
    bool tag = overlap || take("struct") || take("class");
    int requested = 0;
    if (tag && !object_alignment(&requested)) return nullptr;
    if (requested > 16) {
        fail("unsupported class alignment");
        return nullptr;
    }
    bool local_tag = tag && fn.symbol;
    if (local_tag) {
        for (Local *l = locals; l && l->scope == scope; l = l->next) {
            if (l->structured && same(l->name, tok)) {
                fail("type conflicts with structured binding");
                return nullptr;
            }
        }
    }
    bool unnamed = tag && (is("{") || is(":"));
    Token short_name = tok;
    if (parent) {
        if (!valid_member_type(parent, tok) || member_type_template(parent, tok)) {
            fail("conflicting nested class");
            return nullptr;
        }
        if (!combine(&tok, *parent->name, short_name)) return nullptr;
    } else if (tag && !local_tag && !unnamed && !qualify()) return nullptr;
    Type *t = record(tok);
    if (local_tag && !t && alias(tok) && alias(tok)->kind == RECORD) t = alias(tok);
    if (tag && (unnamed || identifier()) && !t) {
        t = (Type *)unit->persistent.alloc(sizeof(Type));
        if (!t) {
            fail("out of memory");
            return nullptr;
        }
        Token *name = (Token *)unit->persistent.alloc(sizeof(Token));
        if (!name) {
            fail("out of memory");
            return nullptr;
        }
        *name = tok;
        *t = {RECORD, 0, 1, nullptr, name, nullptr, unit->records, false, false, nullptr, nullptr, nullptr, 0, nullptr};
        if (overlap) {
            t->info = (ClassInfo *)unit->persistent.alloc(sizeof(ClassInfo));
            if (!t->info) {
                fail("out of memory");
                return nullptr;
            }
            t->info->is_union = true;
            t->info->local = local_tag;
        }
        if (unnamed) {
            // Unnamed classes have identity but introduce no tag for lookup.
            char digits[16];
            integer_key(++unit->unnamed_count, digits);
            Token prefix = {TK_WORD, tok.at, "$anon", 5};
            Token serial = {TK_WORD, tok.at, digits, 16};
            if (!combine(name, prefix, serial)) return nullptr;
        } else if (local_tag) {
            // Keep the spelling in the block, but give methods and template
            // specializations distinct identities even in sibling scopes.
            char digits[16];
            integer_key(++local_index, digits);
            Token serial = {TK_WORD, tok.at, digits, 16};
            const char *container = fn.symbol ? fn.symbol->link_name : "$binding";
    Token owner = {TK_WORD, tok.at, container, strlen(container)};
            if (!combine(name, owner, tok) || !combine(name, *name, serial) || !type_alias(tok, t))
                return nullptr;
        } else {
            unit->records = t;
        }
    }
    if (!t) {
        fail("expected type");
        return nullptr;
    }
    // <new> alone must not pull in vtables and heap dependencies for
    // placement-only code. Complete its exception declarations on use.
    if (!tag && !t->size && (matches(tok, "std$bad_alloc") || matches(tok, "std$bad_array_new_length") ||
                             matches(tok, "std$exception")) && !standard_exceptions())
        return nullptr;
    if (tag && union_type(t) != overlap) {
        fail("union and class tags do not match");
        return nullptr;
    }
    if (parent) {
        MemberAlias *entry = (MemberAlias *)unit->persistent.alloc(sizeof(MemberAlias));
        if (!entry) {
            fail("out of memory");
            return nullptr;
        }
        entry->info = {short_name, t, nullptr, false, false, nullptr, 0};
        entry->owner = parent;
        entry->nested_class = true;
        entry->access = type_access;
        entry->next = unit->member_aliases;
        unit->member_aliases = entry;
    }
    if (!unnamed) next();
    bool sealed = false;
    if (tag && is("final")) {
        Lexer look = lexer;
        Token marker;
        if (!next_token(&look, &marker, &state->error)) return nullptr;
        if (matches(marker, "{") || matches(marker, ":")) {
            sealed = true;
            next();
        }
    }
    if (tag && (requested || (!t->size && t->align > 1))) {
        if (requested && (t->size || t->align > 1) && requested != t->align) {
            fail("conflicting class alignment");
            return nullptr;
        }
        if (requested && !t->size) t->align = requested;
        if (!requested && (is("{") || is(":"))) {
            fail("missing alignment on class definition");
            return nullptr;
        }
    }
    if (tag && (is("{") || is(":"))) {
        if (t->size || t->fields || ++depth > 64) {
            fail("repeated or nested record definition");
            return nullptr;
        }
        int size = 0, extent = 0, bit_position = -1;
        if (overlap && is(":")) {
            fail("a union cannot have bases");
            return nullptr;
        }
        if (take(":") && !base_list(t, access, &size, &extent)) return nullptr;
        if (!expect("{", "expected class definition")) return nullptr;
        if (overlap) t->info->sealed = sealed;
        else if (!prepare_dispatch(t, sealed, &size, &extent)) return nullptr;
        Type *enclosing = class_scope;
        PendingBody *outer_bodies = pending;
        PendingDefault *defaults = nullptr;
        PendingDefault **last_default = &defaults;
        class_scope = t;
        while (!take("}")) {
            if (!attributes()) return nullptr;
            if (take(";")) continue;
            if (take("static_assert")) {
                if (!assertion()) return nullptr;
                continue;
            }
            if (is("public") || is("private") || is("protected")) {
                access = is("private") ? MEMBER_PRIVATE : is("protected") ? MEMBER_PROTECTED : MEMBER_PUBLIC;
                next();
                if (!expect(":", "expected ':' after access specifier"))
                    return nullptr;
                continue;
            }
            if (is("enum") && enum_declaration_start()) {
                next();
                bool scoped = take("class") || take("struct");
                if (!attributes() || !enum_specifier(scoped, false, t, access)) return nullptr;
                continue;
            }
            if (!local_tag && take("friend")) {
                if (!friend_function()) return nullptr;
                continue;
            }
            if (take("template")) {
                if (local_tag) {
                    fail("member template in a local class");
                    return nullptr;
                }
                if (!generic_definition(t, access)) return nullptr;
                continue;
            }
            if (is("using") || is("typedef")) {
                if (!declare_member_alias(t, access)) return nullptr;
                continue;
            }
            bool aligned_member = is("alignas");
            int member_align = 0;
            if (!object_alignment(&member_align) || !gnu_alignment(&member_align)) return nullptr;
            if (member_align) aligned_member = true;
            bool is_static = false, required = false, shared = false, direct_only = false;
            bool mutable_field = false, declared_virtual = false;
            while (is("virtual") || is("static") || is("constexpr") || is("inline") || is("explicit") || is("mutable")) {
                if (!mutable_field && take("mutable")) {
                    mutable_field = true;
                    continue;
                }
                if (!declared_virtual && take("virtual")) declared_virtual = true;
                else if (!is_static && take("static")) is_static = true;
                else if (!required && take("constexpr")) required = true;
                else if (!shared && take("inline")) shared = true;
                else if (!direct_only && take("explicit")) direct_only = true;
                else {
                    fail("duplicate member specifier");
                    return nullptr;
                }
            }
            if (declared_virtual && (overlap || is_static || required || mutable_field)) {
                fail("invalid virtual member specifier");
                return nullptr;
            }
            if (aligned_member && (is("operator") || is("~"))) {
                fail("alignment requires a data member");
                return nullptr;
            }
            if (mutable_field && (is_static || required || shared || is("operator") || is("~") ||
                                  same(tok, *t->name))) {
                fail("mutable requires a non-static data member");
                return nullptr;
            }
            if (take("operator")) {
                Token key = {};
                bool ref = false, rv = false;
                Type *target = conversion_target(&key, &ref, &rv);
                if (!target || is_static) {
                    fail("expected non-static conversion function");
                    return nullptr;
                }
                if (!declarator(target, key, t, true, access, local_tag, false, false,
                                false, required, shared || required, false, ref, false, false, direct_only,
                                rv, nullptr, nullptr, 0, declared_virtual))
                    return nullptr;
                continue;
            }
            bool short_tag = parent || (local_tag && !unnamed);
            if (is("~") || same(tok, *t->name) || (short_tag && same(tok, short_name))) {
                Token name = tok;
                Lexer save = lexer;
                next();
                bool dtor = matches(name, "~");
                if (dtor) {
                    if (!same(tok, *t->name) && !(short_tag && same(tok, short_name))) {
                        fail("expected destructor name");
                        return nullptr;
                    }
                    next();
                }
                if (dtor || is("(")) {
                    if ((declared_virtual && !dtor) || aligned_member || is_static || (dtor && (direct_only || required))) {
                        fail("invalid or unsupported special member specifier");
                        return nullptr;
                    }
                    if (!dtor) name = *t->name;
                    if (!declarator(&void_type, name, t, true, access, local_tag, false, false,
                                    false, required, shared || required, false, false, false, false, direct_only,
                                    false, nullptr, nullptr, 0, declared_virtual))
                        return nullptr;
                    continue;
                }
                tok = name;
                lexer = save;
            }
            if (direct_only) {
                fail("explicit requires a constructor or conversion function");
                return nullptr;
            }
            // A nested type definition can also be the type specifier
            // for the following field declarators. Parse its body once.
            Type *nested_definition = nullptr;
            if (!local_tag && (is("struct") || is("class") || is("union"))) {
                Lexer look = lexer;
                Token id, marker;
                if (!next_token(&look, &id, &state->error) || !next_token(&look, &marker, &state->error))
                    return nullptr;
                if (id.kind == TK_WORD && (matches(marker, "{") || matches(marker, ":") || matches(marker, "final"))) {
                    nested_definition = unqualified_name(nullptr, nullptr, t, access);
                    if (!nested_definition) return nullptr;
                    if (take(";")) continue;
                }
            }
            bool const_auto = false;
            bool exact = !nested_definition && exact_placeholder();
            bool infer = exact || (!nested_definition && placeholder(&const_auto));
            if (exact && !identifier()) {
                fail("decltype(auto) requires an unmodified member declarator");
                return nullptr;
            }
            bool alias_ref = false, alias_rv = false;
            bool dependent_type = !nested_definition && instantiating && !instantiating->function && !instantiating->pack.length &&
                                  same(instance_name, *t->name) && same(tok, instantiating->parameter);
            Type *base = nested_definition ? nested_definition :
                         infer ? &void_type : base_type(&alias_ref, &alias_rv);
            if (!base)
                return nullptr;
            // GNU aligned between the type and the declarators applies to
            // every field in this declaration, without changing the type.
            if (!gnu_alignment(&member_align)) return nullptr;
            if (member_align) aligned_member = true;
            if (!is_static && member_align > 16) {
                fail("unsupported field alignment");
                return nullptr;
            }
            bool inject = union_type(base) && base->info->anonymous;
            if (inject) {
                if (is_static || required || shared || mutable_field || !base->fields) {
                    fail("invalid anonymous union");
                    return nullptr;
                }
                for (Symbol *m = unit->symbols; m; m = m->next) {
                    if (m->owner == base) {
                        fail("anonymous union requires non-static data members");
                        return nullptr;
                    }
                }
                if (!inject_members(t, base)) return nullptr;
            }
            bool method = false;
            Type *inferred_member = nullptr;
            do {
                if (alias_ref && is("*")) {
                    fail("cannot form pointer to reference member type");
                    return nullptr;
                }
                Type *field = stars(base);
                bool two = take("&&"), one = !two && take("&");
                bool reference = alias_ref || two || one;
                bool rvalue = !one && (alias_ref ? alias_rv : two);
                if (reference)
                    field = pointer(field);
                Token name = tok;
                if (inject) {
                    name = *base->name;
                } else if (field && take("(")) {
                    field = callback(reference ? field->base : field, &name, false, reference, rvalue);
                    reference = rvalue = false;
                    if (!field)
                        return nullptr;
                } else if (field && identifier()) {
                    next();
                } else if (!field || !is(":")) {
                    fail("expected member name");
                    return nullptr;
                }
                if (!operator_name(&name)) return nullptr;
                if (allocation_name(name) || deallocation_name(name)) is_static = true;
                if (nested_definition && is("(")) {
                    fail("cannot define a class in a function return type");
                    return nullptr;
                }
                for (Field *prev = t->fields; prev; prev = prev->next)
                    if (same(prev->name, name) || variant_named(prev, name)) {
                        fail("duplicate member");
                        return nullptr;
                    }
                Symbol *prior = lookup(name, t);
                MemberUsing *entry = introduced(t, name);
                if (entry && (!entry->functions || entry->functions->arity < 0 || !is("(") ||
                              entry->functions->is_static != is_static)) {
                    fail("member conflicts with using declaration");
                    return nullptr;
                }
                Generic *methods = member_template(t, name);
                if (member_enumerator(t, name) || member_alias(t, name) || member_type_template(t, name) ||
                    (methods && (!is("(") || methods->is_static != is_static)) ||
                    (prior && (prior->arity < 0 || !is("(")))) {
                    fail("conflicting member declaration");
                    return nullptr;
                }
                if (aligned_member && (reference || is("("))) {
                    fail("alignment requires a non-reference data member");
                    return nullptr;
                }
                if (mutable_field && (reference || field->read_only || is("("))) {
                    fail("invalid mutable member");
                    return nullptr;
                }
                if (local_tag && is_static && !is("(")) {
                    fail("static data member in local class");
                    return nullptr;
                }
                if (is("(")) {
                    if (infer && const_auto && reference) {
                        Type *base_result = qualified_type(&void_type, true);
                        if (!base_result || !(field = pointer(base_result))) return nullptr;
                    }
                    if (!declarator(field, name, t, true, access, local_tag, false, false,
                                    false, required, shared || required, infer, reference, exact, is_static, false, rvalue,
                                    nullptr, nullptr, 0, declared_virtual))
                        return nullptr;
                    method = true;
                    break;
                }
                if (declared_virtual) {
                    fail("virtual requires a member function");
                    return nullptr;
                }
                Node *member_init = nullptr;
                if (exact) {
                    fail("decltype(auto) data members are unsupported");
                    return nullptr;
                }
                if (infer) {
                    if (!is_static || (!required && !shared) || field != &void_type || !is("=")) {
                        fail("auto data member requires inline or constexpr static initializer");
                        return nullptr;
                    }
                    // Each lambda expression introduces a distinct type. Pass
                    // the parsed initializer through to the definition once.
                    next();
                    bool outer = global_expression;
                    global_expression = true;
                    member_init = expr();
                    global_expression = outer;
                    field = deduce(member_init, required || const_auto, false, false);
                    if (!field || (field->kind >= VOID_TYPE && !(required && lambda_type(field) && literal_record(field))) ||
                        (inferred_member && !same_type(inferred_member, field))) {
                        fail("invalid or inconsistent static auto initializer");
                        return nullptr;
                    }
                    inferred_member = field;
                }
                if (take(":")) {
                    if (reference || is_static || shared || required || aligned_member) {
                        fail("invalid bit-field specifier");
                        return nullptr;
                    }
                    int bytes = overlap ? 0 : size;
                    if (overlap) bit_position = -1;
                    if (!bit_field(t, field, name, access, mutable_field, &bytes, &bit_position))
                        return nullptr;
                    if (!overlap || bytes > size) size = bytes;
                    continue;
                }
                if (reference && is_static) {
                    if (rvalue || same(name, *t->name) || !field->base || field->base->kind == VOID_TYPE) {
                        fail("expected static lvalue reference");
                        return nullptr;
                    }
                    if (!shared && !required) {
                        if (!is(";") && !is(",")) {
                            fail("static reference initializer requires inline or constexpr");
                            return nullptr;
                        }
                        if (!declarator(field, name, t, true, access, false, true, false, false,
                                        false, false, false, false, false, true)) return nullptr;
                        Symbol *decl = lookup(name, t);
                        if (!decl) return nullptr;
                        decl->object_reference = true;
                    } else if (!global_reference(field, name, reference_initializer(field), false, t, access, true))
                        return nullptr;
                    continue;
                }
                if (reference && (is("[") || !field->base || field->base->kind == VOID_TYPE)) {
                    fail("invalid or unsupported reference member");
                    return nullptr;
                }
                field = array(field);
                if (is_static) {
                    if (!field || same(name, *t->name) ||
                        (required && field->kind >= VOID_TYPE && !member_init && !scalar_array(field) &&
                         !literal_record(field) && !literal_record(record_element(field)) && !method_pointer(field))) {
                        fail("invalid static data member");
                        return nullptr;
                    }
                    if (required) field = qualified_type(field, true);
                    bool defined_here = required || shared;
                    if (!defined_here && (is("=") || is("{")) &&
                        (!field->read_only || field->kind >= FLOAT_TYPE)) {
                        fail("in-class initializer requires inline, constexpr or const integral type");
                        return nullptr;
                    }
                    if (!field || !declarator(field, name, t, true, access, false, !defined_here,
                                              false, false, required,
                                              defined_here, false, false, false, true, false, false, member_init,
                                              nullptr, member_align))
                        return nullptr;
                    continue;
                }
                if (required || shared) {
                    fail("inline or constexpr data member must be static");
                    return nullptr;
                }
                if (overlap && (reference || (field && (nontrivial(field, 0) || has_defaults(field)) &&
                    (field->kind != RECORD || indirect_parameter(field, 0) || !trivial_assignment(field, 0))))) {
                    fail("union requires non-reference members with trivial copy and destruction");
                    return nullptr;
                }
                if (!field || !field->size || abstract_object(field) || (!overlap && field->size > 16777216 - size)) {
                    fail("invalid or incomplete field");
                    return nullptr;
                }
                Field *f = (Field *)unit->persistent.alloc(sizeof(Field));
                if (!f) {
                    fail("out of memory");
                    return nullptr;
                }
                if (member_align && member_align < field->align) {
                    fail("alignment weaker than natural field alignment");
                    return nullptr;
                }
                bit_position = -1;
                int boundary = member_align ? member_align : field->align;
                int offset = overlap ? 0 : extent ? class_offset(t, field, size, boundary) : align_to(size, boundary);
                if (offset > 16777216 - field->size) {
                    fail("class layout too large");
                    return nullptr;
                }
                *f = {name, field, offset, t->fields, access, reference, rvalue, mutable_field, false, 0, nullptr, nullptr, 0, 0, 0, 0};
                if (is("=") || is("{")) {
                    if (overlap && defaults) {
                        fail("multiple default union initializers");
                        return nullptr;
                    }
                    PendingDefault *entry = (PendingDefault *)temporary.alloc(sizeof(PendingDefault));
                    if (!entry) {
                        fail("out of memory");
                        return nullptr;
                    }
                    if (!defer_member(entry, f)) return nullptr;
                    entry->dependent = dependent_type && field->kind == RECORD;
                    *last_default = entry;
                    last_default = &entry->next;
                }
                t->fields = f;
                if (offset + field->size > size) size = offset + field->size;
                if (boundary > t->align) t->align = boundary;
            } while (take(","));
            if (!method && !semi())
                return nullptr;
        }
        class_scope = enclosing;
        --depth;
        if (extent > size) size = extent;
        if (requested && requested < t->align) {
            fail("alignment weaker than natural class alignment");
            return nullptr;
        }
        // Aggregate initialization follows declaration order.
        Field *first = nullptr;
        while (t->fields) {
            Field *field = t->fields;
            t->fields = field->next;
            field->next = first;
            first = field;
        }
        t->fields = first;
        if (!finish_layout(t, size)) return nullptr;
        // Qualified references in an earlier method declaration were formed
        // before the class had its final size and declaration-order fields.
        for (QualifiedRecord *q = unit->incomplete; q; q = q->next) {
            if (q->view->name == t->name) {
                bool read_only = q->view->read_only, vol = q->view->is_volatile;
                *q->view = *t;
                q->view->read_only = read_only;
                q->view->is_volatile = vol;
            }
        }
        if (polymorphic(t) && !implicit_overrides(t)) return nullptr;
        if (t->info && t->info->virtuals) {
            for (DispatchTable *table = &t->info->primary; table; table = table->next)
                for (VirtualSlot *v = table->slots; v; v = v->next)
                    if (v->conflict) {
                        fail("no unique final overrider for virtual base");
                        return nullptr;
                    }
        }
        // A friend can take its enclosing class by value while its layout
        // is still pending. Reclassify its ABI slots after completing it.
        for (Symbol *s = unit->symbols; s; s = s->next) {
            if (s->arity < 0) continue;
            bool refresh = s->owner == t && s->type == t;
            for (FriendAccess *f = s->friends; f; f = f->next)
                if (f->grantor == t) refresh = true;
            if (!refresh) continue;
            for (Parameter *p = s->params; p; p = p->next) {
                if (p->type->kind == RECORD && !p->type->size) {
                    fail("expected complete parameter");
                    return nullptr;
                }
            }
            if (!parameter_slots(s)) return nullptr;
        }
        // A default member initializer is a complete-class context. Do
        // lookup only after layout, member signatures and overrides settle.
        if (defaults) {
            Lexer resume = lexer;
            Token following = tok;
            Type *outer_check = checking_defaults;
            checking_defaults = class_scope = t;
            bool lazy = false;
            for (PendingDefault *d = defaults; d; d = d->next) {
                if (d->dependent) {
                    d->field->initializer = save_context(d->cursor, d->first, d->end);
                    if (!d->field->initializer) return nullptr;
                    lazy = true;
                    continue;
                }
                lexer = d->cursor;
                tok = d->first;
                if (!member_default(d->field)) return nullptr;
                if (lexer.offset != d->end) {
                    fail("invalid default member initializer");
                    return nullptr;
                }
            }
            // The default can be ill-formed for this specialization but
            // unused by the selected constructor. Keep its overload set,
            // instantiate each body only if selected or explicitly required.
            if (lazy) {
                PendingBody **link = &pending;
                while (*link != outer_bodies) {
                    PendingBody *body = *link;
                    Symbol *method = body->symbol;
                    if (method->owner == t && method->constructor) {
                        method->deferred_body = save_context(body->lexer, body->first, 0);
                        if (!method->deferred_body) return nullptr;
                        *link = body->next;
                    } else link = &body->next;
                }
            }
            checking_defaults = outer_check;
            class_scope = enclosing;
            lexer = resume;
            tok = following;
        }
        if (local_tag && !local_methods(outer_bodies)) return nullptr;
    }
    if (unnamed && is(";")) {
        if (!overlap) {
            fail("unnamed class requires a declarator");
            return nullptr;
        }
        t->info->anonymous = true;
    }
    return t;
}

static bool lvalue(Node *n) {
    if (!n || n->xvalue) return false;
    if (n->kind == SEQUENCE) return !n->result_slot && lvalue(n->right);
    if (n->kind == MEMBER) return lvalue(n->left);
    if (n->kind == CHOOSE && n->right->kind == RAISE) return lvalue(n->third);
    if (n->kind == CHOOSE && n->third->kind == RAISE) return lvalue(n->right);
    if (n->kind == CHOOSE)
        return lvalue(n->right) && lvalue(n->third) && same_type(n->right->type, n->third->type)
               && same_type(n->type, n->right->type);
    return n->kind == VAR || n->kind == DEREF ||
           n->kind == PREINC || n->kind == ASSIGN || n->kind == COMPOUND;
}

static bool reference_fields(Type *t, int level = 0, bool rvalue_only = false) {
    if (level > 64) return true;
    if (t->kind == ARRAY) return reference_fields(t->base, level + 1, rvalue_only);
    if (t->kind != RECORD) return false;
    for (Field *f = t->fields; f; f = f->next)
        if ((rvalue_only ? f->rvalue : f->reference) ||
            reference_fields(f->type, level + 1, rvalue_only)) return true;
    return false;
}

// The ABI can pass a class with a T&& field in registers. Check its
// implicitly deleted copy before selecting the trivial transfer path.
static bool copies_reference(Type *type, Node *value) {
    return (lvalue(value) || (value->xvalue && value->type->read_only)) &&
           reference_fields(type, 0, true);
}

// Data member pointers require a nonzero null representation. Both kinds are trivial.
static bool has_defaults(Type *t, bool storage) {
    if (t->kind == MEMBER_POINTER || has_vptr(t)) return storage;
    if (t->kind == ARRAY) return has_defaults(t->base, storage);
    if (t->kind != RECORD) return false;
    for (Field *f = t->fields; f; f = f->next)
        if (f->has_default || has_defaults(f->type, storage)) return true;
    return false;
}

static bool writable(Node *n) {
    if (!lvalue(n) || n->function_designator || n->type->read_only || n->type->kind == ARRAY)
        return false;
    while (n->kind == MEMBER) {
        if (n->mutable_member) return true;
        n = n->left;
        if (n->type->read_only)
            return false;
    }
    return true;
}

static bool null_constant(Node *n) {
    return n->type->kind == NULLPTR_TYPE || n->zero_literal;
}

static bool accepts(Type *to, Node *n) {
    if (n->zero_literal && (to->kind == NULLPTR_TYPE || to->kind == POINTER || to->kind == MEMBER_POINTER))
        return true;
    return compatible(to, n->type);
}

static bool wide_integer(Type *t) {
    t = representation(t);
    return t->kind == LONG_TYPE || t->kind == ULONG_TYPE ||
           t->kind == LLONG_TYPE || t->kind == ULLONG_TYPE;
}

static Type *wide_common(Type *a, Type *b) {
    bool twice = a->kind == LLONG_TYPE || a->kind == ULLONG_TYPE ||
                 b->kind == LLONG_TYPE || b->kind == ULLONG_TYPE;
    bool u = a->kind == ULONG_TYPE || a->kind == ULLONG_TYPE ||
             b->kind == ULONG_TYPE || b->kind == ULLONG_TYPE;
    if (twice) return u ? &ullong_type : &llong_type;
    return u ? &ulong_type : &long_type;
}

// Use the same structural type key for a declaration, an out-of-class
// definition and an explicit call, including targets spelled with aliases.
Type *Parser::conversion_target(Token *name, bool *reference, bool *rvalue, bool address) {
    Type *target = declaration_type(reference, rvalue);
    if (!target || (!address && !is("(")) || target->kind == VOID_TYPE ||
        target->kind == ARRAY || target->kind == FUNCTION_TYPE) {
        fail("expected conversion type");
        return nullptr;
    }
    if (!*reference) target = qualified_type(target, false);
    if (!target) return nullptr;
    if (name) {
        *name = {TK_WORD, tok.at, *rvalue ? "$cv$O" : *reference ? "$cv$R" : "$cv$V", 5};
        if (!type_key(target, name)) return nullptr;
    }
    return *reference ? pointer(target) : target;
}

Node *Parser::scalar(Node *input, Type *target, bool direct) {
    if (input && target->kind == POINTER && target->signature && input->type->kind == RECORD) {
        Closure *c = lambda_type(input->type);
        if (c) return lambda_pointer(input, c, target);
    }
    if (input && target->kind == MEMBER_POINTER && null_constant(input))
        return null_member(target, input);
    if (input && input->type->kind == MEMBER_POINTER && target->kind == BOOL_TYPE)
        return binary(NE, input, null_member(input->type));
    if (input && direct && target->kind == BOOL_TYPE && input->type->kind == NULLPTR_TYPE)
        return convert(target, input);
    if (input && direct && target->kind == BOOL_TYPE && pointer_like(input->type)) {
        Symbol *address = nullptr;
        if (static_address(input, &address)) {
            Node *truth = node(NUM);
            if (!truth) return nullptr;
            truth->type = &bool_type;
            truth->value = address != nullptr;
            return truth;
        }
    }
    if (input && target->kind == BOOL_TYPE && object_pointer(input->type)) return convert(target, input);
    if (input && direct && target->kind == BOOL_TYPE && floating(input->type))
        return convert(target, input);
    if (!input || input->type->kind != RECORD || target->kind == VOID_TYPE ||
        target->kind == RECORD || target->kind == ARRAY || target->kind == FUNCTION_TYPE) return input;
    ConversionChoice choice = {};
    if (!conversion_method(input, target, direct, &choice)) return bad("no viable scalar conversion");
    if (choice.ambiguous) return bad("ambiguous scalar conversion");
    Node *result = apply_conversion(&choice, input);
    // Preserve the call (including side effects) when its result is a
    // null pointer constant or requires a subsequent boolean conversion.
    if (result && target->kind == MEMBER_POINTER && null_constant(result)) return null_member(target, result);
    if (result && target->kind == BOOL_TYPE && result->type->kind == MEMBER_POINTER)
        return binary(NE, result, null_member(result->type));
    if (result && target->kind == BOOL_TYPE &&
        (pointer_like(result->type) || (direct && result->type->kind == NULLPTR_TYPE))) return convert(target, result);
    return result;
}

Node *Parser::base_object(Node *object, Type *base, bool granted) {
    if (!object || !base) return nullptr;
    if (object->type->name == base->name) return object;
    int offset = base_offset(object->type, base);
    if (offset < 0) return bad("ambiguous or unrelated base class");
    if (!granted && !check_base(object->type, base)) return nullptr;
    Node *part = node(MEMBER, object);
    if (!part) return nullptr;
    part->type = cv_type(base, base->read_only || object->type->read_only,
                         base->is_volatile || object->type->is_volatile);
    if (!part->type) return nullptr;
    Field *shared = shared_origin(object->type, base);
    if (shared) part->base_slot = shared->sharing;
    part->value = shared ? offset - shared->offset : offset;
    part->base_subobject = true;
    part->xvalue = !lvalue(object);
    return part;
}

Node *Parser::pointer_adjust(Type *target, Node *value, int offset) {
    Node *cast = node(CONVERT, value);
    if (cast) {
        cast->type = target;
        Field *shared = target->kind == POINTER && pointer_like(value->type)
                        ? shared_origin(value->type->base, target->base) : nullptr;
        if (shared) cast->base_slot = shared->sharing;
        cast->value = shared ? offset - shared->offset : offset;
    }
    return cast;
}

// An explicit cast may undo a nonvirtual base conversion. Apply the
// signed displacement to the receiver word, leaving the selector intact.
Node *Parser::method_adjust(Type *target, Node *value, bool inverse) {
    Type *derived = inverse ? value->type->member_of : target->member_of;
    Type *base = inverse ? target->member_of : value->type->member_of;
    int offset = base_offset(derived, base);
    if (offset < 0 || shared_origin(derived, base) || !check_base(derived, base) ||
        !compatible(target->base, value->type->base)) return bad("invalid member pointer base conversion");
    Node *cast = pointer_adjust(target, value, inverse ? -offset : offset);
    Node *slot = hidden(target);
    if (!cast || !slot) return nullptr;
    cast->result_slot = slot->value;
    return cast;
}

Node *Parser::convert(Type *to, Node *value) {
    if (value && to->kind == MEMBER_POINTER && null_constant(value)) return null_member(to, value);
    if (value && method_pointer(to) && method_pointer(value->type) && to->name != value->type->name)
        return method_adjust(to, value, false);
    if (value && to->kind == RECORD && value->type->kind == RECORD)
        return base_object(value, to);
    if (value && to->kind == POINTER && pointer_like(value->type) &&
        to->base->kind == RECORD && value->type->base->kind == RECORD &&
        to->base->name != value->type->base->name) {
        int offset = base_offset(value->type->base, to->base);
        if (offset >= 0) {
            if (!check_base(value->type->base, to->base)) return nullptr;
            return pointer_adjust(to, value, offset);
        }
    }
    if (!value || value->type == to || (!wide_integer(to) && !floating(to) &&
        to->kind != INT_TYPE && to->kind != BOOL_TYPE && to->kind != UINT_TYPE && to->kind != UCHAR_TYPE && to->kind != USHORT_TYPE &&
        to->kind != SCHAR_TYPE && to->kind != SHORT_TYPE && !character_type(to)))
        return value;
    Node *c = node(CONVERT, value);
    if (c)
        c->type = to;
    return c;
}

// Integral promotion applies to the value, never to the declared type
// observed by decltype, typeid, or assignment.
static bool promote_bits(Node *value) {
    if (!value || !value->bits || value->type->kind >= FLOAT_TYPE) return false;
    int width = value->bits->bit_width;
    return width < 32 || (width == 32 && signed_bits(value->type));
}

// Apply promotions only after overload lookup. An unscoped enumeration
// with a fixed underlying type promotes exactly as that type would.
Node *Parser::promote_enum(Node *value) {
    if (value && wide_character(value->type))
        return convert(value->type->kind == CHAR32_TYPE && !promote_bits(value) ? &uint_type : &int_type, value);
    if (!value || value->type->kind != UNSCOPED_ENUM) return value;
    Type *base = value->type->enum_promotion;
    if (!base) base = value->type->base;
    return convert(base->size < 4 || promote_bits(value) ? &int_type : base, value);
}

Node *Parser::binary(Kind kind, Node *a, Node *b) {
    if (kind == ASSIGN && a) {
        b = scalar(b, a->type);
    } else if (kind != ASSIGN) {
        bool condition = kind == LAND || kind == LOR;
        if (kind == ADD || kind == SUB || (kind >= LT && kind <= NE)) {
            if (a && a->type->kind == RECORD) a = pointer_operand(a);
            if (b && b->type->kind == RECORD) b = pointer_operand(b);
        }
        Type *target = condition ? &bool_type : &int_type;
        a = promote_enum(scalar(a, target, condition));
        b = promote_enum(scalar(b, target, condition));
        if (promote_bits(a)) a = convert(&int_type, a);
        if (promote_bits(b)) b = convert(&int_type, b);
    }
    if (!a || !b)
        return nullptr;
    bool p = pointer_like(a->type), q = pointer_like(b->type);
    if (kind != ASSIGN && (a->type->kind == MEMBER_POINTER || b->type->kind == MEMBER_POINTER)) {
        if (kind != EQ && kind != NE) return bad("invalid member pointer operation");
        if (null_constant(a)) a = null_member(b->type, a);
        else if (null_constant(b)) b = null_member(a->type, b);
        if (!a || !b || (!compatible(a->type, b->type) && !compatible(b->type, a->type)))
            return bad("incompatible member pointers");
        if (method_pointer(a->type) && a->type->name != b->type->name) {
            if (compatible(a->type, b->type)) b = convert(a->type, b);
            else a = convert(b->type, a);
            if (!a || !b) return nullptr;
        }
        Node *test = node(kind, a, b);
        if (test) test->type = &bool_type;
        return test;
    }
    if (kind != ASSIGN && (a->type->kind == NULLPTR_TYPE || b->type->kind == NULLPTR_TYPE)) {
        Node *other = a->type->kind == NULLPTR_TYPE ? b : a;
        if ((kind != EQ && kind != NE) || (!pointer_like(other->type) && !null_constant(other)))
            return bad("invalid operation on nullptr_t");
        Node *test = node(kind, a, b);
        if (test) test->type = &bool_type;
        return test;
    }
    if (kind != ASSIGN && (a->type->kind == SCOPED_ENUM || b->type->kind == SCOPED_ENUM)) {
        if (kind < LT || kind > NE || !compatible(a->type, b->type))
            return bad("invalid operation on scoped enum");
        Node *test = node(kind, a, b);
        if (test) test->type = &bool_type;
        return test;
    }
    if (kind != ASSIGN && (a->type->kind == RECORD || b->type->kind == RECORD))
        return bad("record values are not supported here");
    if (a->type->kind == VOID_TYPE || b->type->kind == VOID_TYPE)
        return bad("void used as a value");
    Node *n = node(kind, a, b);
    if (!n)
        return nullptr;
    if ((kind >= LT && kind <= NE) || kind == LAND || kind == LOR) n->type = &bool_type;
    if (kind == ASSIGN) {
        if (a->type->kind == RECORD && reference_fields(a->type))
            return bad("assignment deleted for reference member");
        if (has_vptr(a->type)) {
            if (!writable(a) || !accepts(a->type, b)) return bad("incompatible class assignment");
            b = base_object(b, a->type);
            if (!b) return nullptr;
            // Evaluate the right operand before the left and reuse both
            // addresses when assigning fields. Never copy the source vptr.
            Node *src = hidden(pointer(b->type)), *dst = hidden(pointer(a->type));
            Node *from = node(ADDR, b), *to = node(ADDR, a);
            if (!src || !dst || !from || !to) return nullptr;
            from->type = src->type;
            to->type = dst->type;
            Node *first = node(EXPR, binary(ASSIGN, src, from));
            Node *second = node(EXPR, binary(ASSIGN, dst, to));
            Node *value = node(DEREF, src), *object = node(DEREF, dst);
            if (!first || !second || !value || !object) return nullptr;
            value->type = b->type;
            value->xvalue = !lvalue(b);
            object->type = a->type;
            first->next = second;
            second->next = copy_fields(object, value, true, 0);
            if (!second->next) return nullptr;
            Node *seq = node(SEQUENCE, node(BLOCK, first), object);
            if (seq) seq->type = a->type;
            return seq;
        }
        if (a->type->kind == RECORD && !trivial_assignment(a->type, 0))
            return bad("nontrivial assignment requires explicit copy or move");
        if (!writable(a) || !accepts(a->type, b))
            return bad("incompatible assignment");
        n->type = a->type;
        n->right = convert(a->type, b);
    } else if (floating(a->type) || floating(b->type)) {
        if (p || q || (kind != ADD && kind != SUB && kind != MUL && kind != DIVIDE &&
            (kind < LT || kind > NE))) return bad("invalid floating-point operation");
        Type *common = a->type->kind == DOUBLE_TYPE || b->type->kind == DOUBLE_TYPE ?
                       &double_type : &float_type;
        n->left = convert(common, a);
        n->right = convert(common, b);
        if (kind < LT || kind > NE) n->type = common;
    } else if (p || q) {
        if (p && q && kind >= LT && kind <= NE) {
            if (compatible(a->type, b->type)) n->right = convert(a->type, b);
            else if (compatible(b->type, a->type)) n->left = convert(b->type, a);
        }
        if (kind == ADD && !p && q && b->type->base->size) {
            // Keep the source order even for index[pointer].
            n->type = b->type->kind == ARRAY ? pointer(b->type->base) : b->type;
            if (!n->type) return nullptr;
        } else if ((kind == ADD || kind == SUB) && p && !q && a->type->base->size) {
            n->type = a->type->kind == ARRAY ? pointer(a->type->base) : a->type;
            if (!n->type)
                return nullptr;
        } else if (kind == SUB && p && q && same_unqualified_type(a->type->base, b->type->base) &&
                   a->type->base->size) {
            // LP64 ptrdiff_t is signed long, including negative distances.
            n->type = &long_type;
        } else if (kind != LAND && kind != LOR &&
                   !(kind >= LT && kind <= NE &&
                     ((p && q && (same_type(a->type->base, b->type->base) ||
                                   compatible(a->type, b->type) || compatible(b->type, a->type))) ||
                      ((kind == EQ || kind == NE) && ((p && b->zero_literal) || (q && a->zero_literal)))))) {
            return bad("invalid pointer operation");
        }
    } else if (wide_integer(a->type) || wide_integer(b->type)) {
        Type *common = wide_common(a->type, b->type);
        if (kind == SHL || kind == SHR)
            common = wide_integer(a->type) || a->type->kind == UINT_TYPE ? a->type : &int_type;
        n->left = convert(common, a);
        n->right = convert(common, b);
        if (!(kind >= LT && kind <= NE) && kind != LAND && kind != LOR)
            n->type = common;
    } else if (a->type->kind == UINT_TYPE || b->type->kind == UINT_TYPE) {
        if (!(kind >= LT && kind <= NE) && kind != LAND && kind != LOR &&
            ((kind != SHL && kind != SHR) || a->type->kind == UINT_TYPE))
            n->type = &uint_type;
    }
    return n;
}

// Access through a derived class is limited to objects of that class or
// its descendants. A qualified base name does not change the object.
static Type *access_object(Node *object) {
    while (object->base_subobject) object = object->left;
    return object->type;
}

static bool grants_access(Type *scope, Type *owner, int access, Type *object) {
    if (!scope) return false;
    if (scope->name == owner->name) return true;
    return access == MEMBER_PROTECTED && base_offset(scope, owner) >= 0 &&
           (!object || base_offset(object, scope) >= 0);
}

bool Parser::permitted(Type *owner, int access, Type *object) {
    if (!access) return true;
    if (fn.symbol) {
        for (FriendAccess *f = fn.symbol->friends; f; f = f->next)
            if (grants_access(f->grantor, owner, access, object)) return true;
        if (grants_access(fn.symbol->owner, owner, access, object)) return true;
    }
    for (Generic *g = lexical; g; g = g->enclosing)
        if (grants_access(g->owner, owner, access, object)) return true;
    if (active_lambda && grants_access(active_lambda->context, owner, access, object)) return true;
    return grants_access(class_scope, owner, access, object);
}

bool Parser::accessible(Type *owner, int access, Type *object) {
    return permitted(owner, access, object) ||
           fail(access == MEMBER_PROTECTED ? "member is protected" : "member is private");
}

// Lookup and overload ranking use the structural inheritance graph. Only
// after selection check each edge from the naming class to the declaration.
// Repeated static members need one accessible path, not a unique subobject.
bool Parser::base_path(Type *derived, Type *base, Type *object) {
    if (derived->name == base->name) return true;
    for (Field *f = derived->fields; f; f = f->next) {
        if (f->name.length || !permitted(derived, f->access, object)) continue;
        if (base_path(f->type, base, object)) return true;
    }
    return false;
}

bool Parser::check_base(Type *derived, Type *base, Type *object) {
    return base_path(derived, base, object) || fail("inaccessible base class");
}

Node *Parser::query_operand(int minimum) {
    // Retain types, lookup diagnostics and exception information, but
    // discard the lifetime and frame costs of non-executed temporaries.
    bool prior = unevaluated;
    int frame = fn.frame;
    Node *stop = cleanups;
    unevaluated = true;
    Node *operand = expr(minimum);
    unevaluated = prior;
    fn.frame = frame;
    cleanups = stop;
    return operand;
}

Node *Parser::implicit_member(Type *type, Token name) {
    Type *declaring = member_owner(type, name);
    int access = 0;
    Enumerator *item = member_enumerator(declaring, name, &access);
    if (item) {
        if (!check_base(type, declaring) || !accessible(declaring, access)) return nullptr;
        return enum_value(item);
    }
    Type *context = signature_object ? signature_object :
                    fn.symbol && !fn.symbol->is_static ? fn.symbol->owner : nullptr;
    if (unevaluated && (!context || base_offset(context, type) < 0)) {
        // A qualified non-static field is permitted without an object
        // in an unevaluated operand. Do not invent a receiver for calls.
        Type *owner = member_owner(type, name);
        MemberUsing *via = introduced(owner, name);
        if (!owner || lookup(name, owner) || (via && via->functions) || member_template(owner, name))
            return bad("non-static member function requires an object");
        Node *object = node(VAR);
        if (!object) return nullptr;
        object->type = type;
        return member(object, name);
    }
    return member(base_object(receiver(), type), name);
}

Node *Parser::receiver() {
    if (member_receiver) return member_receiver;
    if (signature_object && unevaluated) {
        Node *object = node(VAR);
        if (object) object->type = signature_object;
        return object;
    }
    Node *self = node(VAR);
    if (!self || !fn.symbol || !fn.symbol->owner || fn.symbol->is_static)
        return bad("no implicit object");
    self->type = fn.symbol->params->type;
    self->value = 8;
    Node *object = node(DEREF, self);
    if (!object)
        return nullptr;
    object->type = fn.symbol->owner;
    if (fn.symbol->context_slot) {
        object->construction = stored_part(&ulong_type, fn.symbol->context_slot, nullptr, 0);
        if (!object->construction) return nullptr;
    }
    if (fn.symbol->is_const || fn.symbol->is_volatile) {
        // A captured receiver type may outlive this method's AST.
        object->type = cv_type(object->type, fn.symbol->is_const, fn.symbol->is_volatile);
        if (!object->type) return nullptr;
    }
    return object;
}

// A reference has an address slot in the object file. Its expression
// designates the referent, including any fixed subobject displacement.
Node *Parser::static_object(Symbol *sym) {
    if (sym->owner && !unevaluated && !discarded) {
        sym->body_requested = true;
        if (sym->deferred_body && !instantiate_member(sym)) return nullptr;
    }
    Node *result = nullptr;
    Symbol *storage = sym->object_reference ? sym->bound_object : sym;
    Type *type = sym->object_reference ? sym->type->base : sym->type;
    if (!storage) {
        // External references and dynamically initialized bindings load
        // the referent's address from the Itanium data symbol.
        Node *slot = node(VAR);
        if (!slot) return nullptr;
        slot->symbol = sym;
        slot->type = sym->type;
        result = node(DEREF, slot);
        if (!result) return nullptr;
        result->type = type;
    } else if (sym->object_reference && (sym->bound_offset || !same_unqualified_type(type, storage->type))) {
        result = stored_part(type, 0, storage, sym->bound_offset);
        if (!result) return nullptr;
        if (!sym->bound_inactive) result->left->constant_object = storage->constant_object;
        result->variant = sym->bound_variant;
        result->mutable_member = sym->bound_mutable;
    } else {
        result = node(VAR);
        if (!result) return nullptr;
        result->symbol = storage;
        result->type = type;
        result->constant_value = storage->constant_value;
        result->constant_address = storage->constant_address;
        result->constant_object = storage->constant_object;
    }
    result->declared_type = type;
    result->declared_reference = sym->tuple_binding ? sym->tuple_reference : sym->object_reference;
    result->declared_rvalue = sym->tuple_rvalue;
    return result;
}

Node *Parser::static_member(Symbol *sym, Node *object, MemberUsing *via, Type *expected) {
    if (sym && sym->overload && !is("(")) {
        bool ambiguous = false;
        sym = select_address(sym, expected, &ambiguous);
        if (!sym) return bad(ambiguous ? "ambiguous static function address" : "no matching static function address");
    }
    if (!sym || !sym->is_static ||
        !accessible(via ? via->owner : sym->owner, via ? via->access : sym->access))
        return bad("expected accessible static member");
    Node *result = nullptr;
    if (sym->arity < 0) {
        result = static_object(sym);
    } else if (is("(")) {
        result = call(sym, nullptr);
    } else {
        result = function_address(sym, nullptr, via);
    }
    return sequence_receiver(object, result);
}

Node *Parser::sequence_receiver(Node *object, Node *result) {
    if (!object || !result) return result;
    // Naming an object does not read its stored value. In a lambda the
    // same name can denote a capture through the implicit closure object.
    if (object->kind == VAR || object->captured_name) return result;
    // Evaluate the object expression once, before the explicit arguments.
    Node *sequence = sequence_before(object, result);
    if (sequence) {
        sequence->declared_type = result->declared_type;
        sequence->declared_reference = result->declared_reference;
        sequence->declared_rvalue = result->declared_rvalue;
    }
    return sequence;
}

Node *Parser::sequence_before(Node *before, Node *result) {
    Node *action = node(EXPR, before);
    if (!action) return nullptr;
    // The result still designates the same destination. Keep its cleanup
    // on the outside so binding or returning it can take ownership.
    if (result->kind == SEQUENCE && result->result_slot) {
        action->next = result->left;
        result->left = node(BLOCK, action);
        return result->left ? result : nullptr;
    }
    Node *sequence = node(SEQUENCE, action, result);
    if (sequence) {
        sequence->type = result->type;
        sequence->xvalue = result->xvalue;
    }
    return sequence;
}

Generic *Parser::member_template(Type *owner, Token name) {
    if (!owner) return nullptr;
    for (Generic *g = unit->member_templates; g; g = g->next)
        if (g->owner->name == owner->name && same(g->name, name)) return g;
    return nullptr;
}

Node *Parser::member_template_call(Generic *g, Node *object, int index) {
    if (!g->is_static && !object) {
        object = receiver();
        if (!object) return nullptr;
    }
    // Keep every pattern until the call arguments are known. A better
    // receiver match alone cannot decide between different parameter lists.
    return template_call(g, nullptr, object, index);
}

// A declaration in the derived class hides all matching base declarations.
// Repeated paths to a single static declaration are valid. For instance
// members base_object additionally requires a unique subobject.
Type *Parser::member_owner(Type *type, Token name) {
    if (!type || type->kind != RECORD) return nullptr;
    if (lookup(name, type) || member_enumerator(type, name) || introduced(type, name) ||
        member_alias(type, name) || member_template(type, name) ||
        member_type_template(type, name)) return type;
    for (Field *f = type->fields; f; f = f->next)
        if (f->name.length && (same(f->name, name) || variant_named(f, name))) return type;
    Type *found = nullptr;
    for (Field *f = type->fields; f; f = f->next) {
        if (f->name.length) continue;
        Type *candidate = member_owner(f->type, name);
        if (!candidate) continue;
        if (found && found->name != candidate->name) {
            if (shared_origin(found, candidate)) continue;
            if (shared_origin(candidate, found)) {
                found = candidate;
                continue;
            }
            fail("ambiguous inherited member");
            return nullptr;
        }
        found = candidate;
    }
    return found;
}

Symbol *Parser::member_symbol(Type *type, Token name) {
    Type *owner = member_owner(type, name);
    return owner ? lookup(name, owner) : nullptr;
}

// A materialized class result wraps the ABI call in its initialization.
static Node *call_target(Node *value) {
    if (value->kind == SEQUENCE && value->result_slot)
        return value->left->left;
    return value->kind == DEREF ? value->left : value;
}

static Node *temporary_owner(Node *value) {
    while (value->kind == MEMBER) value = value->left;
    return value->kind == SEQUENCE && value->result_slot ? value : nullptr;
}

Node *Parser::member(Node *object, Token name, bool invoke) {
    if (!object || object->type->kind != RECORD)
        return bad("expected record");
    Type *owner = member_owner(object->type, name);
    if (!owner) return bad("unknown member");
    if (!check_base(object->type, owner)) return nullptr;
    int access = 0;
    Enumerator *item = member_enumerator(owner, name, &access);
    if (item) {
        if (!accessible(owner, access)) return nullptr;
        return sequence_receiver(object, enum_value(item));
    }
    MemberUsing *entry = introduced(owner, name);
    if (entry && entry->functions) return introduced_call(entry, object);
    Generic *g = member_template(owner, name);
    if (g) return member_template_call(g, object);
    Symbol *method = lookup(name, owner);
    if (method) {
        if (is("(") && mixed_members(method)) return mixed_call(method, object);
        if (method->is_static) return static_member(method, object);
        if (method->constructor || method->destructor)
            return bad("invalid member call");
        return call(method, object);
    }
    object = base_object(object, owner);
    if (!object) return nullptr;
    Field *f = owner->fields;
    while (f && !same(f->name, name) && !variant_named(f, name))
        f = f->next;
    if (entry) f = entry->field;
    if (!f || !check_base(access_object(object), owner, access_object(object)) ||
        !accessible(owner, entry ? entry->access : f->access, access_object(object)))
        return bad("unknown member");
    if (entry) {
        object = base_object(object, entry->declaring, true);
        if (!object) return nullptr;
    }
    Node *n = node(MEMBER, object);
    if (!n)
        return nullptr;
    int offset = f->offset;
    Field *selected = variant_named(f, name);
    if (selected) f = selected;
    n->bits = f->bit_width ? f : nullptr;
    if (selected || union_type(owner)) n->variant = f;
    n->mutable_member = f->mutable_field;
    n->type = cv_type(f->type, f->type->read_only || (object->type->read_only && !f->mutable_field),
                      f->type->is_volatile || object->type->is_volatile);
    if (!n->type) return nullptr;
    n->value = offset;
    n->declared_type = f->type;
    n->xvalue = !lvalue(object);
    if (f->reference) {
        n = node(DEREF, n);
        if (n) {
            n->type = f->type->base;
            n->declared_type = n->type;
            n->declared_reference = true;
            n->declared_rvalue = f->rvalue;
        }
        return n;
    }
    if (invoke && n->type->signature && is("(")) return indirect_call(n);
    return n;
}

static bool same_unqualified_type(Type *a, Type *b) {
    if (a->kind != b->kind || a->size != b->size || a->name != b->name) return false;
    if (a->signature || b->signature) {
        Type view = *b;
        view.read_only = a->read_only;
        view.is_volatile = a->is_volatile;
        return same_type(a, &view);
    }
    return !a->base || same_type(a->base, b->base);
}

// Smaller ranks are better. Conversion sequences for different arguments
// are compared independently; a sum would incorrectly break some ties.
static int standard_rank(Parameter *param, Node *arg) {
    if (!param) return 5;
    Type *src = arg->type;
    Type *dst = param->reference ? param->type->base : param->type;
    if (param->reference && dst->kind == ARRAY && src->kind == ARRAY) {
        if (!lvalue(arg) || param->rvalue) return -1;
        Type source = *param->type;
        source.base = src;
        return compatible(param->type, &source) ? 0 : -1;
    }
    if (param->reference && dst->kind == FUNCTION_TYPE)
        return arg->function_designator && same_type(dst, src->base) ? 0 : -1;
    if (param->reference && !param->rvalue && dst->is_volatile && (!lvalue(arg) || arg->bits)) return -1;
    if (param->reference && !retains_cv(dst, src) &&
        (same_unqualified_type(dst, src) || base_offset(src, dst) >= 0)) return -1;
    if (param->rvalue) {
        if (lvalue(arg)) return -1;
    } else if (param->reference && !dst->read_only &&
               (!lvalue(arg) || src->read_only ||
                (!same_unqualified_type(dst, src) && base_offset(src, dst) < 0))) return -1;
    if (same_unqualified_type(dst, src)) return 0;
    if (dst->kind == BOOL_TYPE && (pointer_like(src) || src->kind == MEMBER_POINTER)) return 3;
    if (!accepts(dst, arg)) return -1;
    if (dst->kind == POINTER && pointer_like(src)) {
        if (same_type(dst->base, src->base)) return 0;
        if (dst->base->kind == RECORD && src->base->kind == RECORD &&
            dst->base->name != src->base->name) return 2;
        if (dst->base->kind != VOID_TYPE) return 1;
    }
    if (src->kind == UNSCOPED_ENUM) {
        if (src->enum_promotion) return dst->kind == src->enum_promotion->kind ? 2 : 3;
        if (dst->kind == src->base->kind) return 1;
    }
    if (wide_character(src) && dst->kind == (src->kind == CHAR32_TYPE ? UINT_TYPE : INT_TYPE)) return 2;
    if (src->kind == FLOAT_TYPE && dst->kind == DOUBLE_TYPE) return 2;
    if (src->size < 4 && src->kind < VOID_TYPE && dst->kind == INT_TYPE) return 2;
    return 3;
}

static bool accepts_object(Symbol *s, Node *object) {
    if (!s->constructor && !s->destructor &&
        ((object->type->read_only && !s->is_const) || (object->type->is_volatile && !s->is_volatile)))
        return false;
    if (s->ref_qualifier == 'O') return !lvalue(object);
    // A const & implicit object parameter can bind a temporary.
    return s->ref_qualifier != 'R' || (s->is_const && !s->is_volatile) || lvalue(object);
}

// Substitute only the target type. In particular, a body with invalid
// dependent expressions must not be parsed until its conversion wins.
bool Parser::conversion_signature(Generic *g, Type *target, Symbol *view, FunctionBinding *args) {
    Node requested = {};
    requested.kind = CALL;
    requested.type = target;
    if (!deduce_call(g, args, &requested, nullptr, false)) return false;
    Parser child = {};
    if (!prepare_function(child, g, args)) return false;
    child.class_scope = g->owner;
    child.next();
    view->type = child.conversion_target(nullptr, &view->returns_reference, &view->returns_rvalue);
    return view->type != nullptr;
}

// A conversion function has an implicit object parameter and a final
// standard conversion. Inspect both without emitting a call or a cleanup.
bool Parser::conversion_method(Node *input, Type *target, bool direct, ConversionChoice *choice,
                               bool reference, bool rvalue, bool named, bool address, Type *expected) {
    Parameter destination = {};
    destination.type = target;
    Node value = {};
    ConversionFunction *entry = unit->conversions;
    // Built-in dereference does not supply a result type for deduction.
    Generic *pending = target && template_depth < 16 ? unit->conversion_templates : nullptr;
    while (entry || pending) {
        Symbol *s = nullptr;
        Generic *g = nullptr;
        FunctionBinding *binding = nullptr;
        if (entry) {
            s = entry->method;
            entry = entry->next;
            if (base_offset(input->type, s->owner) < 0 || (!address && !accepts_object(s, input))) continue;
        } else {
            g = pending;
            pending = pending->next;
            if (g->replaced || (g->direct_only && !direct) || base_offset(input->type, g->owner) < 0) continue;
            s = (Symbol *)temporary.alloc(sizeof(Symbol));
            if (!s) return fail("out of memory");
            s->owner = g->owner;
            s->name = g->name;
            s->is_const = g->is_const;
            s->is_volatile = g->is_volatile;
            s->ref_qualifier = g->ref_qualifier;
            s->direct_only = g->direct_only;
            if (!address && !accepts_object(s, input)) continue;
            binding = (FunctionBinding *)temporary.alloc(sizeof(FunctionBinding));
            if (!binding) return fail("out of memory");
            if (!conversion_signature(g, target, s, binding)) {
                if (state->error.message && !strcmp(state->error.message, "out of memory")) return false;
                state->error = {};
                continue;
            }
        }
        if (address && method_pointer(expected)) {
            Symbol *signature = expected->base->signature;
            if (s->is_const != signature->is_const || s->is_volatile != signature->is_volatile || s->ref_qualifier != signature->ref_qualifier) continue;
        }
        Type *result = s->returns_reference ? s->type->base : s->type;
        if (named && (reference != s->returns_reference || rvalue != s->returns_rvalue ||
                      !same_type(target, result))) continue;
        if (s->direct_only && (!direct || !target || !same_unqualified_type(target, result))) continue;
        if (!target && result->kind != POINTER) continue;
        if (reference) {
            if (!s->returns_reference || !retains_cv(target, result)) continue;
            if (rvalue ? !s->returns_rvalue : s->returns_rvalue && !target->read_only) continue;
            if (!same_unqualified_type(target, result) && base_offset(result, target) < 0) continue;
        }
        // A derived declaration hides only the same conversion type.
        if (input->type->name != s->owner->name) {
            if (g) {
                Generic *h = unit->conversion_templates;
                while (h && !(h->owner->name != s->owner->name && same(h->name, s->name) &&
                       base_offset(input->type, h->owner) >= 0 && base_offset(h->owner, s->owner) >= 0))
                    h = h->next;
                if (h) continue;
            } else {
                ConversionFunction *h = unit->conversions;
                while (h && !(h->method->owner->name != s->owner->name &&
                       same(h->method->name, s->name) && base_offset(input->type, h->method->owner) >= 0 &&
                       base_offset(h->method->owner, s->owner) >= 0)) h = h->next;
                if (h) continue;
            }
        }
        value.kind = s->returns_reference ? DEREF : CALL;
        value.xvalue = s->returns_rvalue;
        value.type = result;
        int rank = target ? standard_rank(&destination, &value) : 0;
        // [conv.bool] permits nullptr_t to bool in direct initialization
        // (including contextual bool), never in argument passing.
        if (direct && target && target->kind == BOOL_TYPE && result->kind == NULLPTR_TYPE) rank = 3;
        // [over.ics.user] requires an exact match after a conversion
        // template specialization. This includes qualification conversions.
        if (rank < 0 || (g && rank > 1)) continue;
        int object = (s->is_const && !input->type->read_only) +
                         (s->is_volatile && !input->type->is_volatile);
        if (!lvalue(input) && s->ref_qualifier == 'R') object += 2;
        if (address) object = 0;
        if (choice->method) {
            if (object > choice->object_rank || (object == choice->object_rank && rank > choice->tail_rank)) continue;
            if (object == choice->object_rank && rank == choice->tail_rank) {
                if (g && !choice->source) continue;
                if (g) {
                    Pattern *best = &choice->source->result;
                    bool narrower = covers(best, &g->result, &value);
                    bool broader = covers(&g->result, best, &value);
                    if (broader && !narrower) continue;
                    if (narrower == broader) {
                        choice->ambiguous = true;
                        continue;
                    }
                } else if (!choice->source) {
                    choice->ambiguous = true;
                    continue;
                }
            }
        }
        *choice = {s, g, binding, object, rank, false};
    }
    return choice->method != nullptr;
}

Node *Parser::apply_conversion(ConversionChoice *choice, Node *input) {
    Symbol *method = choice->method;
    if (choice->source) method = materialize_function(choice->source, choice->binding);
    return method ? finish_call(method, input, nullptr, false, false, true) : nullptr;
}

// A written operator type-id names a particular result, including its
// reference qualifier. Do not accept an additional standard conversion.
Node *Parser::named_conversion(Node *input) {
    if (!input || input->type->kind != RECORD) return bad("expected conversion object");
    bool ref = false, rv = false;
    Type *target = conversion_target(nullptr, &ref, &rv);
    if (!target || !take("(") || !close()) return nullptr;
    ConversionChoice choice = {};
    if (!conversion_method(input, ref ? target->base : target, true, &choice, ref, rv, true))
        return bad("no matching named conversion");
    if (choice.ambiguous) return bad("ambiguous named conversion");
    return apply_conversion(&choice, input);
}

// Built-in dereference and subscripting do not prescribe a pointee
// type. Retain the original operand when there is no pointer conversion.
Node *Parser::pointer_operand(Node *input) {
    if (!input || input->type->kind != RECORD) return input;
    ConversionChoice choice = {};
    if (!conversion_method(input, nullptr, false, &choice)) return input;
    if (choice.ambiguous) return bad("ambiguous pointer conversion");
    return apply_conversion(&choice, input);
}

// Compare the source parameter of a constructor to the implicit object
// parameter of a conversion function. A reference that adds const is
// worse than an otherwise identical binding to a mutable object.
static int source_rank(Parameter *p, Node *arg) {
    int rank = standard_rank(p, arg);
    if (rank < 0 || !p || !p->reference) return rank;
    Type *source = p->type->base;
    // A forward declaration may have been qualified before completion.
    if (source->kind == RECORD && arg->type->kind == RECORD && source->name == arg->type->name)
        return source->read_only && !arg->type->read_only;
    return rank;
}

// Only inspect signatures. A converting constructor cannot require
// another user-defined conversion of its argument.
int Parser::constructor_rank(Type *type, Node *arg, bool direct, bool *from_template) {
    Node single = *arg;
    single.next = nullptr;
    int best = -1;
    *from_template = false;
    for (Symbol *s = special(type, true); s; s = s->overload) {
        if (!direct && s->direct_only) continue;
        Parameter *p = s->params->next;
        if (!p ? !s->variadic : p->next && !p->next->has_default) continue;
        int rank = source_rank(p, &single);
        if (rank >= 0 && (best < 0 || rank < best)) best = rank;
    }
    if (!best || template_depth >= 16) return best;
    for (Generic *g = constructor_template(type); g; g = g->overload) {
        if ((!direct && g->direct_only) || g->replaced) continue;
        CallCandidate entry = {};
        entry.source = g;
        if (!deduce_call(g, &entry.binding, &single, nullptr, false) || !candidate_signature(&entry)) {
            if (state->error.message && !strcmp(state->error.message, "out of memory")) return -1;
            state->error = {};
            continue;
        }
        if (!viable(entry.signature, nullptr, &single, true)) continue;
        int rank = source_rank(entry.signature->params, &single);
        if (rank >= 0 && (best < 0 || rank < best)) {
            best = rank;
            *from_template = true;
        }
    }
    return best;
}

// Probe and emission must select the same route. Access and deletion are
// checked on the winner, never used to silently fall back to a worse match.
bool Parser::class_choice(Type *type, Node *arg, bool direct, ConversionChoice *choice) {
    bool method = arg->type->kind == RECORD && conversion_method(arg, type, direct, choice);
    bool from_template = false;
    int rank = constructor_rank(type, arg, direct, &from_template);
    if (rank < 0) return method;
    if (!method) return true;
    if (rank < choice->object_rank || (rank == choice->object_rank &&
        (direct || (choice->source && !from_template)))) *choice = {};
    else if (rank == choice->object_rank && (choice->source != nullptr) == from_template)
        choice->ambiguous = true;
    return true;
}

int Parser::conversion_rank(Parameter *param, Node *arg, ConversionChoice *choice) {
    int rank = standard_rank(param, arg);
    if (rank >= 0) return rank;
    Type *target = param->reference ? param->type->base : param->type;
    if (arg->type->kind == RECORD && base_offset(arg->type, target) >= 0) return -1;
    ConversionChoice local = {};
    if (!choice) choice = &local;
    if (param->reference && arg->type->kind == RECORD &&
        conversion_method(arg, target, false, choice, true, param->rvalue)) return 4;
    if (param->reference && !param->rvalue && !target->read_only) return -1;
    if (target->kind == RECORD) return class_choice(target, arg, false, choice) ? 4 : -1;
    if (arg->type->kind != RECORD || target->kind == FUNCTION_TYPE || target->kind == ARRAY) return -1;
    if (!conversion_method(arg, target, false, choice)) return -1;
    if (param->rvalue && choice->method->returns_reference &&
        same_unqualified_type(target, choice->method->type->base)) return -1;
    return 4;
}

bool Parser::viable(Symbol *s, Node *object, Node *raw, bool standard_only) {
    Parameter *p = s->params;
    if (object && !s->is_static) {
        if (!p || !accepts_object(s, object))
            return false;
        p = p->next;
    }
    for (Node *arg = raw; arg; arg = arg->next) {
        if ((!p && !s->variadic) || (standard_only ? standard_rank(p, arg) : conversion_rank(p, arg)) < 0) return false;
        if (p) p = p->next;
    }
    return !p || p->has_default;
}

bool Parser::better(Symbol *a, Symbol *b, Node *object, Node *raw, bool *equivalent) {
    Parameter *p = a->params, *q = b->params;
    bool wins = false;
    if (object && !a->is_static && !b->is_static) {
        if (a->ref_qualifier && b->ref_qualifier && a->ref_qualifier != b->ref_qualifier) {
            if (equivalent) *equivalent = false;
            if (a->ref_qualifier != 'O') return false;
            wins = true;
        } else if (a->is_const != b->is_const || a->is_volatile != b->is_volatile) {
            if (equivalent) *equivalent = false;
            if ((a->is_const && !b->is_const) || (a->is_volatile && !b->is_volatile)) return false;
            wins = true;
        }
    }
    // A static candidate's object binding is neither better nor worse.
    if (object && !a->is_static) p = p->next;
    if (object && !b->is_static) q = q->next;
    for (Node *arg = raw; arg; arg = arg->next) {
        ConversionChoice first = {}, second = {};
        int x = conversion_rank(p, arg, &first), y = conversion_rank(q, arg, &second);
        // Distinct user-defined conversions are indistinguishable. Only
        // the same function permits comparing the trailing conversions.
        if (x == 4 && y == 4) {
            bool identical = first.source ? first.source == second.source &&
                             same(first.binding->unique, second.binding->unique) :
                             first.method && first.method == second.method;
            if (!identical || first.ambiguous || second.ambiguous) {
                p = p->next;
                q = q->next;
                continue;
            }
            x = first.tail_rank;
            y = second.tail_rank;
        }
        if (x == y && p && q && x >= 2) {
            Type *left = p->type, *right = q->type;
            if (left->kind == POINTER && right->kind == POINTER) {
                left = left->base;
                right = right->base;
            }
            if (left->name != right->name) {
                if (base_offset(left, right) >= 0) --x;
                if (base_offset(right, left) >= 0) --y;
            }
        }
        if (x == y && p && q && p->reference && q->reference &&
            same_unqualified_type(p->type->base, q->type->base)) {
            bool source_lvalue = first.method ? first.method->returns_reference && !first.method->returns_rvalue : lvalue(arg);
            if (p->rvalue != q->rvalue && !source_lvalue) {
                x = !p->rvalue;
                y = !q->rvalue;
            } else {
                x = !retains_cv(q->type->base, p->type->base);
                y = !retains_cv(p->type->base, q->type->base);
            }
        }
        if (x != y && equivalent) *equivalent = false;
        if (x > y) return false;
        if (x < y) wins = true;
        if (p) p = p->next;
        if (q) q = q->next;
    }
    return wins;
}

// Present the implicit object parameter as a reference for comparison with
// a non-member's first parameter. Do not mutate the symbol or its ABI slots.
struct OperatorView {
    Symbol signature;
    Parameter self;
    Type pointer, record;
};

static Symbol *operator_view(OperatorView *view, Symbol *s, Node *lhs) {
    if (!s->owner) return s;
    view->signature = *s;
    view->record = *s->owner;
    view->record.read_only = s->is_const;
    view->record.is_volatile = s->is_volatile;
    view->pointer = *s->params->type;
    view->pointer.base = &view->record;
    view->self = *s->params;
    view->self.type = &view->pointer;
    view->self.reference = true;
    view->self.rvalue = s->ref_qualifier == 'O' || (!s->ref_qualifier && !lvalue(lhs));
    view->signature.params = &view->self;
    return &view->signature;
}

static Pattern *operator_pattern_view(Pattern *self, Generic *g) {
    if (!g->owner) return g->parameters;
    self->fixed = g->owner;
    self->reference = true;
    self->read_only = g->is_const;
    self->is_volatile = g->is_volatile;
    self->forwarding = g->ref_qualifier == 'O';
    self->next = g->parameters;
    return self;
}

bool Parser::operator_better(CallCandidate *a, CallCandidate *b, Node *args) {
    if (a->signature->owner && b->signature->owner) return preferred(a, b, args->next, args);
    if (!a->signature->owner && !b->signature->owner) return preferred(a, b, args);
    OperatorView x, y;
    bool tied = true;
    if (better(operator_view(&x, a->signature, args), operator_view(&y, b->signature, args),
               nullptr, args, &tied)) return true;
    if (!tied || !b->source) return false;
    if (!a->source) return true;
    Pattern first = {}, second = {};
    Pattern *left = operator_pattern_view(&first, a->source);
    Pattern *right = operator_pattern_view(&second, b->source);
    return covers(right, left, args) && !covers(left, right, args);
}

static bool associated_friend(Symbol *s, Node *args) {
    if (!s->hidden_friend) return true;
    for (Node *arg = args; arg; arg = arg->next) {
        Type *type = arg->type;
        while (pointer_like(type)) type = type->base;
        for (FriendAccess *f = s->friends; f; f = f->next)
            if (base_offset(type, f->grantor) >= 0) return true;
    }
    return false;
}

// Look up ordinary declarations and operators in the namespaces of the
// operand classes/enums. An empty result permits built-in operators.
Node *Parser::operator_call(const char *code, Node *lhs, Node *rhs, bool assign) {
    if (!code || (!operator_type(lhs->type) && (!rhs || !operator_type(rhs->type)))) return nullptr;
    Token key = {TK_WORD, tok.at, code, 3};
    Symbol *sets[4] = {};
    Generic *models[4] = {};
    Type *owner = member_owner(lhs->type, key);
    if (state->error.message) return nullptr;
    if (owner) {
        sets[0] = lookup(key, owner);
        models[0] = member_template(owner, key);
    }
    if (!matches(key, "@aS") && !matches(key, "@pt")) {
        sets[1] = operator_lookup(key, &models[1]);
        if (state->error.message) return nullptr;
        for (int i = 2; i < 4; ++i) {
            Node *operand = i == 2 ? lhs : rhs;
            if (!operand || !operand->type->name) continue;
            Token type = *operand->type->name;
            Token scope = {};
            for (ScopeName *s = names; s; s = s->next)
                if (same(type, s->qualified)) scope = s->area;
            if (!scope.length) {
                for (ClassArguments *c = unit->class_arguments; c; c = c->next)
                    if (same(type, c->key)) scope = c->source->area;
            }
            if (!scope.length) continue;
            for (ScopeName *s = names; s; s = s->next) {
                if (!same(s->area, scope) || !same(s->spelling, key)) continue;
                sets[i] = lookup(s->qualified);
                models[i] = generic(s->qualified, true);
                break;
            }
        }
    }
    Node args = *lhs;
    args.next = rhs;
    CallCandidate *choices = nullptr;
    for (int i = 0; i < 4; ++i) {
        // The same overload set can be found by ordinary lookup and ADL.
        for (int j = 0; j < i; ++j) {
            if (sets[i] == sets[j]) sets[i] = nullptr;
            if (models[i] == models[j]) models[i] = nullptr;
        }
        for (Symbol *s = sets[i]; s; s = s->overload) {
            if (!associated_friend(s, &args) ||
                !viable(s, s->owner ? lhs : nullptr, s->owner ? rhs : &args)) continue;
            CallCandidate *c = (CallCandidate *)temporary.alloc(sizeof(CallCandidate));
            if (!c) return bad("out of memory");
            c->signature = s;
            c->next = choices;
            choices = c;
        }
        for (Generic *g = models[i]; g; g = g->overload) {
            if (g->replaced || !g->operator_template) continue;
            if (template_depth >= 16) return bad("template nesting limit exceeded");
            CallCandidate *c = (CallCandidate *)temporary.alloc(sizeof(CallCandidate));
            if (!c) return bad("out of memory");
            c->source = g;
            Node *raw = g->owner ? rhs : &args;
            if (!deduce_call(g, &c->binding, raw, nullptr, false) || !candidate_signature(c)) {
                if (state->error.message && !strcmp(state->error.message, "out of memory")) return nullptr;
                state->error = {};
                continue;
            }
            Symbol *view = c->signature;
            if (g->owner) {
                Parameter *self = (Parameter *)temporary.alloc(sizeof(Parameter));
                if (!self) return bad("out of memory");
                self->type = pointer(g->owner);
                if (!self->type) return nullptr;
                self->next = view->params;
                view->params = self;
                view->owner = g->owner;
                view->is_const = g->is_const;
                view->is_volatile = g->is_volatile;
                view->ref_qualifier = g->ref_qualifier;
                ++view->arity;
            }
            if (!viable(view, g->owner ? lhs : nullptr, raw)) continue;
            c->next = choices;
            choices = c;
        }
    }
    if (!choices) return nullptr;
    CallCandidate *winner = choices;
    for (CallCandidate *c = choices->next; c; c = c->next)
        if (operator_better(c, winner, &args)) winner = c;
    for (CallCandidate *c = choices; c; c = c->next)
        if (c != winner && !operator_better(winner, c, &args)) return bad("ambiguous overloaded operator");
    Symbol *best = winner->source ? materialize_function(winner->source, &winner->binding) : winner->signature;
    if (!best) return nullptr;
    if (!best->owner) lhs->next = rhs;
    Node *value = finish_call(best, best->owner ? lhs : nullptr, best->owner ? rhs : lhs, false, false, true);
    if (!value || !rhs) return value;
    // Operator notation inherits the built-in sequencing rules. Assignment
    // evaluates the right side first, shifts and comma the left side first.
    // Explicit operator-function calls retain ordinary call sequencing.
    if ((best->owner != nullptr) == assign) {
        Node *invoke = call_target(value);
        Node *first = invoke->left;
        invoke->left = first->next;
        first->next = nullptr;
        invoke->left->next = first;
        if (invoke->third && invoke->third->left->next) {
            // A binary operator can own at most two argument cleanups.
            Node *last = invoke->third->left;
            invoke->third->left = last->next;
            last->next = nullptr;
            invoke->third->left->next = last;
        }
    }
    return value;
}

bool Parser::pack_name(Token name) {
    return name.kind == TK_WORD && name.length && (same(name, pack_type) || same(name, pack_argument));
}

// Expand a trailing ellipsis in one argument before overload selection or
// template deduction. Keep the argument nodes in source order, including
// the zero-argument case, and leave nested calls to their own parser.
bool Parser::arguments(Node **out, const char *end, Symbol *sym, Parameter *hint, bool *expanded, Type *element) {
    if (take(end)) return true;
    do {
        Token first = tok;
        Lexer resume = lexer;
        bool expansion = false;
        int used = 0;
        if ((pack_type.length || pack_argument.length || (instantiating && instantiating->enclosing)) &&
            !expanding && !expanding_outer) {
            Token part = first;
            int nesting = 0;
            bool size_query = false;
            while (part.kind != TK_END) {
                if (!nesting && (matches(part, ",") || matches(part, end) || matches(part, ";"))) break;
                if (!nesting && matches(part, "...") && !size_query) {
                    // In f(Box<T...>::value), the template-id owns the pack.
                    Lexer look = resume;
                    Token after;
                    if (!next_token(&look, &after, &state->error)) return false;
                    if (matches(after, ">") || matches(after, ">>")) break;
                    if (!used) return fail("argument expansion requires a parameter pack");
                    if (used == 3 && pack_size != instantiating->enclosing_count)
                        return fail("mismatched argument pack lengths");
                    expansion = true;
                    if (expanded) *expanded = true;
                    break;
                }
                used |= expansion_source(part);
                size_query = matches(part, "sizeof");
                if (matches(part, "(") || matches(part, "[") || matches(part, "{")) ++nesting;
                if (matches(part, ")") || matches(part, "]") || matches(part, "}")) --nesting;
                if (nesting < 0 || !next_token(&resume, &part, &state->error)) break;
            }
        }
        Lexer start = lexer;
        PackItem *item = expansion && (used & 1) ? pack : nullptr;
        PackItem *outer = expansion && (used & 2) ? instantiating->enclosing_items : nullptr;
        if (!expansion || item || outer) {
            do {
                if (expansion) {
                    lexer = start;
                    expanding = item;
                    expanding_outer = outer;
                    tok = first;
                    if (outer && same(first, instantiating->enclosing->pack)) tok = outer->type_name;
                    if (item && same(first, pack_type)) tok = item->type_name;
                    if (item && same(first, pack_argument)) tok = item->argument;
                }
                if (sym && sym->overload && is("{"))
                    return fail("overloaded braced argument is unsupported");
                // Array clauses share one target, even when a single
                // pattern expands to several braced class initializers.
                Type *target = element ? element : hint && (!sym || !sym->overload) ? hint->type : nullptr;
                Node *arg = target && target->kind == RECORD && is("{") ?
                            temporary_record(target, element != nullptr) : expr(1, target);
                if (!arg) return false;
                if (expansion && (!is("...") || lexer.offset != resume.offset))
                    return fail("invalid argument pack pattern");
                *out = arg;
                out = &arg->next;
                if (hint) hint = hint->next;
                if (item) item = item->next;
                if (outer) outer = outer->next;
            } while (item || outer);
        }
        if (expansion) {
            expanding = expanding_outer = nullptr;
            lexer = resume;
            next();
        }
    } while (take(",") && !(matches(tok, "}") && !strcmp(end, "}")));
    return expect(end, "unterminated argument list");
}

Node *Parser::call(Symbol *sym, Node *object, bool implicit) {
    bool index = !implicit && matches(sym->name, "@ix") && take("[");
    bool braces = !implicit && sym->constructor && take("{");
    const char *end = index ? "]" : braces ? "}" : ")";
    if (!implicit && !braces && !index && !expect("(", "expected '(' after function name"))
        return nullptr;
    Node *raw = nullptr;
    Parameter *hint = object && sym->params ? sym->params->next : sym->params;
    if (!implicit && !arguments(&raw, end, sym, hint)) return nullptr;
    return finish_call(sym, object, raw, braces);
}

// In C++17 a deleted or in-class defaulted constructor need not prevent
// aggregate initialization. An explicit constructor always prevents it.
static bool aggregate_constructors(Symbol *ctor) {
    for (Symbol *s = ctor; s; s = s->overload)
        if (s->direct_only || (!s->deleted && !s->defaulted) || s->defaulted_late) return false;
    for (Field *f = ctor->owner->fields; f; f = f->next)
        if (f->access) return false;
    return true;
}

Generic *Parser::constructor_template(Type *type) {
    if (type->kind != RECORD) return nullptr;
    Generic *g = member_template(type, *type->name);
    return g && g->constructor ? g : nullptr;
}

// Compare user arguments only. Actual constructors keep the hidden receiver
// and ABI slots. No specialization is emitted until ordering has finished.
Symbol *Parser::select_constructor(Generic *templates, Symbol *ordinary, Node *object, Node *raw, bool implicit, bool probe) {
    if (template_depth >= 16) {
        fail("template nesting limit exceeded");
        return nullptr;
    }
    CallCandidate *choices = nullptr;
    for (Generic *g = templates; g; g = g->overload) {
        if (implicit && g->direct_only) continue;
        CallCandidate *choice = (CallCandidate *)temporary.alloc(sizeof(CallCandidate));
        if (!choice) {
            fail("out of memory");
            return nullptr;
        }
        choice->source = g;
        if (!deduce_call(g, &choice->binding, raw, nullptr, false)) {
            if (state->error.message && !strcmp(state->error.message, "out of memory")) return nullptr;
            state->error = {};
            continue;
        }
        if (!candidate_signature(choice)) {
            if (state->error.message) return nullptr;
            continue;
        }
        if (!viable(choice->signature, nullptr, raw, implicit)) continue;
        choice->next = choices;
        choices = choice;
    }
    for (Symbol *s = ordinary; s; s = s->overload) {
        if ((implicit && s->direct_only) || !viable(s, object, raw, implicit)) continue;
        CallCandidate *choice = (CallCandidate *)temporary.alloc(sizeof(CallCandidate));
        Symbol *view = (Symbol *)temporary.alloc(sizeof(Symbol));
        if (!choice || !view) {
            fail("out of memory");
            return nullptr;
        }
        view->params = s->params->next;
        view->variadic = s->variadic;
        choice->ordinary = s;
        choice->signature = view;
        choice->next = choices;
        choices = choice;
    }
    if (!choices) {
        if (!probe) fail("no viable constructor");
        return nullptr;
    }
    CallCandidate *best = choices;
    for (CallCandidate *c = choices->next; c; c = c->next)
        if (preferred(c, best, raw)) best = c;
    for (CallCandidate *c = choices; c; c = c->next) {
        if (c != best && !preferred(best, c, raw)) {
            if (!probe) fail("ambiguous constructor");
            return nullptr;
        }
    }
    // For a return probe only the visible parameters matter. In particular,
    // do not instantiate a template body before the lvalue retry.
    if (probe) return best->signature;
    if (best->ordinary) return best->ordinary;
    return materialize_function(best->source, &best->binding);
}

// Copy-initialization from an expression excludes explicit candidates.
// Copy-list-initialization selects first and then rejects an explicit winner.
Node *Parser::construct(Symbol *ctor, Node *object, bool copy, bool base, Node *input) {
    bool braces = !input && take("{");
    bool implicit = copy && !braces;
    bool parens = !braces && !implicit && take("(");
    Node *raw = nullptr;
    if (implicit) {
        raw = input ? input : expr();
        if (!raw) return nullptr;
    } else if (braces || parens) {
        if (!arguments(&raw, braces ? "}" : ")", ctor, ctor ? ctor->params->next : nullptr)) return nullptr;
    }
    return constructor_args(ctor, object, copy, base, raw, braces, parens);
}

Node *Parser::init_class(Node *object, ClassInit *init) {
    if (!object) return nullptr;
    Type *type = object->type;
    Symbol *ctor = special(type, true);
    Node *args = init->args;
    if (ctor || constructor_template(type)) return constructor_args(ctor, object, init->copy, false, args, init->braces,
                                      !init->copy && !init->default_init);
    if (init->default_init) {
        if ((type->read_only && !has_defaults(type)) || reference_fields(type))
            return bad("object requires an initializer");
        return fill_defaults(type, object, node(BLOCK));
    }
    if (args && !args->next && same_unqualified_type(type, args->type))
        return copy_part(object, args, false, false, 0, init->copy && !init->braces);
    if (!init->braces) return bad("expected aggregate list initialization");
    return initializer(type, object->value, object->symbol, 0, 0, init);
}

Node *Parser::constructor_args(Symbol *ctor, Node *object, bool copy, bool base, Node *raw, bool braces, bool parens) {
    bool implicit = copy && !braces;
    if (raw && !raw->next && !braces && raw->type->kind == RECORD &&
        !(raw = class_input(object->type, raw, !copy))) return nullptr;
    if (raw && !raw->next && same_unqualified_type(object->type, raw->type))
        return copy_part(object, raw, false, base, 0, implicit);
    Generic *templates = constructor_template(object->type);
    if (!templates && ctor && braces && !raw && aggregate_constructors(ctor)) {
        Node *defaults = fill_defaults(object->type, object, node(BLOCK), 0, nullptr, 0, 0, 0, true);
        Node *zero = node(ZERO_FILL, object);
        if (!defaults || !zero) return nullptr;
        zero->next = defaults;
        return node(BLOCK, zero);
    }
    bool empty = !raw && (parens || braces);
    if (braces) {
        Symbol *choice = nullptr;
        bool defaultable = false;
        for (Symbol *s = ctor; s; s = s->overload) {
            Parameter *p = s->params->next;
            if (!p || p->has_default) defaultable = true;
            if (!p || !initializer_list_type(p->type) || (p->next && !p->next->has_default)) continue;
            Field *data = p->type->fields;
            if (!data || data->type->kind != POINTER || !data->type->base)
                return bad("invalid initializer_list layout");
            bool accepts_all = true;
            for (Node *arg = raw; arg; arg = arg->next)
                if (!accepts(data->type->base, arg)) accepts_all = false;
            if (!accepts_all) continue;
            if (choice) return bad("multiple initializer_list constructors are unsupported");
            choice = s;
        }
        if (choice && (raw || !defaultable)) {
            raw = list_values(choice->params->next->type, raw, false);
            if (!raw) return nullptr;
            ctor = choice;
        }
    }
    if (templates) ctor = select_constructor(templates, ctor, object, raw, implicit);
    if (!ctor) return nullptr;
    Node *invoke = finish_call(ctor, object, raw, braces, implicit, templates != nullptr);
    if (!invoke) return nullptr;
    if (copy && invoke->symbol->direct_only)
        return bad("copy-list-initialization selected an explicit constructor");
    Node *action = base ? base_action(invoke) : node(EXPR, invoke);
    if (empty && invoke->symbol->defaulted && !invoke->symbol->defaulted_late) {
        invoke->value_initialized = true;
        Node *zero = node(ZERO_FILL, object);
        if (!zero || !action) return nullptr;
        zero->next = action;
        return node(BLOCK, zero);
    }
    return action;
}

// Construct an invisible by-value argument in caller storage. A matching
// prvalue already has that storage and must not invoke a copy constructor.
Node *Parser::argument_object(Parameter *param, Node *source) {
    Node *dest = nullptr, *init = nullptr;
    if (source->kind == SEQUENCE && source->result_slot &&
        same_unqualified_type(param->type, source->type)) {
        dest = source->right;
        init = source->left;
    } else {
        source = base_object(source, param->type);
        dest = hidden(param->type);
        if (!dest || !source) return nullptr;
        init = copy_part(dest, source, false, false, 0);
        if (!init) return nullptr;
    }
    Node *addr = node(ADDR, dest);
    if (!addr) return nullptr;
    addr->type = param->abi_pointer;
    Node *arg = node(SEQUENCE, init, addr);
    if (!arg) return nullptr;
    arg->type = param->abi_pointer;
    Node *before = cleanups;
    if (!schedule(dest, 0)) return nullptr;
    arg->after_call = cleanup(before);
    cleanups = before;
    return arg;
}

static bool same_parameters(Parameter *a, Parameter *b) {
    while (a && b) {
        if (a->reference != b->reference || a->rvalue != b->rvalue ||
            !same_unqualified_type(a->type, b->type)) return false;
        a = a->next;
        b = b->next;
    }
    return !a && !b;
}

// A declaration in the derived class replaces only a base overload with
// the same parameter types and implicit-object qualifiers.
static bool hidden_overload(Symbol *local, Symbol *base) {
    for (Symbol *s = local; s; s = s->overload) {
        if (s->is_static != base->is_static || s->arity != base->arity || s->variadic != base->variadic ||
            s->is_const != base->is_const || s->is_volatile != base->is_volatile || s->ref_qualifier != base->ref_qualifier) continue;
        Parameter *a = s->params, *b = base->params;
        if (!s->is_static) {
            a = a->next;
            b = b->next;
        }
        if (same_parameters(a, b)) return true;
    }
    return false;
}

Node *Parser::introduced_call(MemberUsing *entry, Node *object) {
    Symbol *head = entry->functions;
    Symbol *local = lookup(entry->name, entry->owner);
    if (head->is_static && (head->arity < 0 || !is("("))) {
        if (local || entry->overload) return bad("ambiguous static member address");
        return static_member(head, object, entry);
    }
    Node *self = head->is_static ? nullptr : object;
    if (!head->is_static && !self) return bad("missing member object");
    Node *raw = nullptr;
    Parameter *hint = self ? head->params->next : head->params;
    bool index = matches(entry->name, "@ix") && take("[");
    if ((!index && !expect("(", "expected member call")) ||
        !arguments(&raw, index ? "]" : ")", head, hint)) return nullptr;
    Symbol *best = nullptr;
    MemberUsing *via = nullptr;
    for (int pass = 0; pass < 2; ++pass) {
        MemberUsing *m = nullptr;
        do {
            for (Symbol *s = m ? m->functions : local; s; s = s->overload) {
                if ((m && hidden_overload(local, s)) || !viable(s, self, raw)) continue;
                if (!pass) {
                    if (!best || better(s, best, self, raw, nullptr)) {
                        best = s;
                        via = m;
                    }
                } else if (s != best && !better(best, s, self, raw, nullptr))
                    return bad("ambiguous introduced overload");
            }
            m = m ? m->overload : entry;
        } while (m);
        if (!best) return bad("no viable introduced overload");
    }
    Node *result = finish_call(best, self, raw, false, false, true, via);
    return head->is_static ? sequence_receiver(object, result) : result;
}

// Access is checked when the address is formed. The pointer type carries
// the ABI signature, but neither overloads nor default arguments.
Node *Parser::indirect_call(Node *callee) {
    Symbol *sig = callee->type->signature;
    Node *raw = nullptr;
    if (!expect("(", "expected indirect call") || !arguments(&raw, ")", nullptr, sig->params))
        return nullptr;
    return finish_call(sig, nullptr, raw, false, false, true, nullptr, callee);
}

DefaultExpression *Parser::save_context(Lexer start, Token first, size_t end) {
    DefaultExpression *saved = (DefaultExpression *)unit->persistent.alloc(sizeof(DefaultExpression));
    if (!saved) {
        fail("out of memory");
        return nullptr;
    }
    *saved = {start, first, area, instance_name, end, aliases, enumerators,
              names, imports, generics, lexical, instantiating, class_scope, nullptr};
    return saved;
}

void Parser::restore_context(DefaultExpression *saved) {
    lexer = saved->cursor;
    tok = saved->first;
    aliases = saved->aliases;
    enumerators = saved->enumerators;
    names = saved->names;
    imports = saved->imports;
    generics = saved->generics;
    lexical = saved->lexical;
    instantiating = saved->instantiating;
    instance_name = saved->instance;
    area = saved->area;
}

bool Parser::instantiate_member(Symbol *method) {
    if (template_depth >= 32) return fail("excessive member instantiation depth");
    Parser child = {};
    child.unit = unit;
    child.state = state;
    child.template_depth = template_depth + 1;
    child.restore_context(method->deferred_body);
    method->deferred_body = nullptr;
    if (method->arity < 0) {
        child.class_scope = method->owner;
        return child.declarator(method->type, method->name, method->owner, false, method->access,
                                false, false, false, false, false, true, false, false, false, true) &&
               child.semi() && child.finish_pending();
    }
    return child.definition(method) && child.finish_pending();
}

Node *Parser::default_expression(DefaultExpression *saved, Node *object, Node *dest) {
    if (template_depth >= 32) return bad("excessive default argument nesting");
    Parser child = {};
    child.state = state;
    child.unit = unit;
    child.restore_context(saved);
    child.class_scope = saved->owner;
    child.member_receiver = object;
    child.template_depth = template_depth + 1;
    child.global_expression = true;
    child.fn.frame = fn.frame;
    Node *arg = dest ? child.subobject_initializer(dest) : child.expr();
    if (!arg || child.lexer.offset != saved->end)
        return bad(object ? "invalid default member initializer" : "invalid default argument expression");
    fn.frame = child.fn.frame;
    temporary.absorb(&child.temporary);
    return arg;
}

Symbol *Parser::choose_overload(Symbol *head, Node *object, Node *raw, bool converting) {
    Symbol *best = nullptr;
    for (int pass = 0; pass < 2; ++pass) {
        for (Symbol *s = head; s; s = s->overload) {
            if (s == best || !associated_friend(s, raw) || (converting && s->direct_only) ||
                !viable(s, object, raw, converting)) continue;
            if (!pass) {
                if (!best || better(s, best, object, raw, nullptr)) best = s;
            } else if (!better(best, s, object, raw, nullptr)) {
                fail("ambiguous overload");
                return nullptr;
            }
        }
        if (!best) {
            fail("no viable overload");
            return nullptr;
        }
    }
    return best;
}

Node *Parser::mixed_call(Symbol *head, Node *object) {
    Node *explicit_object = object;
    if (!object) {
        if (member_receiver || (signature_object && unevaluated)) object = receiver();
        else if (active_lambda && active_lambda->object) object = lexical_object();
        else if (!active_lambda && fn.symbol && fn.symbol->owner && !fn.symbol->is_static)
            object = receiver();
        if (object && base_offset(object->type, head->owner) < 0) object = nullptr;
    }
    Node *raw = nullptr;
    if (!expect("(", "expected member call") || !arguments(&raw, ")", head)) return nullptr;
    // With no receiver, rank using a notional lvalue. Never emit it or
    // silently fall back to a worse static overload if a method wins.
    Node dummy = {};
    dummy.kind = VAR;
    dummy.type = head->owner;
    Symbol *best = choose_overload(head, object ? object : &dummy, raw, false);
    if (!best) return nullptr;
    if (best->is_static)
        return sequence_receiver(explicit_object, finish_call(best, nullptr, raw, false, false, true));
    if (!object) return bad("non-static member function requires an object");
    return finish_call(best, object, raw, false, false, true);
}

static void request_storage(Unit *unit, Symbol *sym);

Node *Parser::finish_call(Symbol *sym, Node *object, Node *raw, bool braces, bool converting, bool selected, MemberUsing *via, Node *callee) {
    if ((sym->overload || sym->hidden_friend) && !selected) {
        sym = choose_overload(sym, object, raw, converting);
        if (!sym) return nullptr;
    }
    if (sym->deleted) return bad("use of deleted function");
    if (!unevaluated && !discarded) request_storage(unit, sym);
    if (converting && sym->direct_only) return bad("implicit conversion requires a non-explicit constructor");
    if (via) {
        if (!accessible(via->owner, via->access, object ? access_object(object) : nullptr)) return nullptr;
        if (object) {
            object = base_object(object, via->owner);
            if (!object) return nullptr;
        }
    } else if (!callee && sym->is_static && !accessible(sym->owner, sym->access)) return nullptr;
    if (sym->owner && !unevaluated && !discarded) {
        sym->body_requested = true;
        if (sym->deferred_body && !instantiate_member(sym)) return nullptr;
    }
    if (sym->infer_return && !sym->return_known) return bad("call before return type deduction");
    Node *args = nullptr;
    int count = 0;
    Parameter *param = sym->params;
    int gp = sym->registers, xmm = sym->vector_registers, stack = sym->stack_words;
    if (object) {
        object = base_object(object, sym->owner, via != nullptr);
        if (!object) return nullptr;
        if (!param || object->type->kind != RECORD) return bad("invalid member object");
        if (!via && !sym->constructor && !sym->destructor &&
            !check_base(access_object(object), sym->owner, access_object(object))) return nullptr;
        if (!via && !accessible(sym->owner, sym->access, access_object(object))) return nullptr;
        if (!accepts_object(sym, object))
            return bad("member function cannot bind to this object");
        args = node(ADDR, object);
        if (!args) return nullptr;
        args->type = param->type;
        args->abi_slot = param->abi_slot;
        Node *owner = temporary_owner(object);
        if (owner) args->after_call = owner->third;
        param = param->next;
        ++count;
    }
    while (raw || (!callee && param && param->has_default)) {
        Node *arg = raw;
        if (converting && raw && param && standard_rank(param, raw) < 0)
            return bad("a second user-defined conversion is not permitted");
        if (raw) {
            raw = raw->next;
            arg->next = nullptr;
        } else if (param->default_expression) {
            arg = default_expression(param->default_expression);
            if (!arg) return nullptr;
        } else {
            arg = node(NUM);
            if (!arg) return nullptr;
            arg->value = param->default_value;
            arg->type = param->type;
        }
        if (!param && sym->variadic) {
            if (count >= 1024 || arg->type->kind == VOID_TYPE) return bad("invalid variadic argument");
            if (method_pointer(arg->type)) {
                if (gp <= 4) {
                    arg->abi_slot = gp++;
                    arg->abi_tail = gp++;
                } else {
                    arg->abi_slot = 6 + stack;
                    stack += 2;
                }
            } else if (arg->type->kind == RECORD) {
                // SysV ignores empty trivial classes (including captureless
                // closures), but their expressions must still be evaluated.
                if (register_bytes(arg->type) || indirect_parameter(arg->type, 0))
                    return bad("invalid variadic argument");
                arg->abi_slot = -9 - count;
            } else {
                if (arg->type->kind == FLOAT_TYPE) arg = convert(&double_type, arg);
                else if (arg->type->kind < UNSCOPED_ENUM && arg->type->size < 4)
                    arg = convert(&int_type, arg);
                else arg = promote_enum(arg);
                if (!arg) return nullptr;
                if (floating(arg->type)) arg->abi_slot = xmm < 8 ? -(++xmm) : 6 + stack++;
                else arg->abi_slot = gp < 6 ? gp++ : 6 + stack++;
            }
        } else {
            Node *temporary = nullptr;
            if (param) {
                Type *target = param->reference ? param->type->base : param->type;
                if (param->reference) arg = reference_input(target, arg, param->rvalue);
                else if (target->kind == RECORD && !accepts(target, arg)) arg = implicit_object(target, arg);
                if (!arg) return nullptr;
            }
            if (param && param->reference) {
                Node *owner = temporary_owner(arg);
                if (owner) temporary = owner->third;
                arg = reference_address(param->type, arg, param->rvalue);
                if (!arg) return nullptr;
            }
            if (param && !param->reference) arg = scalar(arg, param->type);
            if (!param || !arg || !accepts(param->type, arg))
                return bad("argument type or count mismatch");
            if (!param->reference && !param->abi_pointer && param->type->kind == RECORD &&
                copies_reference(param->type, arg))
                return bad("copy deleted for rvalue reference member");
            if (braces && param->type->kind < SCOPED_ENUM && !list_integer(param->type, arg))
                return bad("narrowing constructor argument");
            arg = param->abi_pointer ? argument_object(param, arg) : convert(param->type, arg);
            if (!arg) return nullptr;
            if (temporary) arg->after_call = temporary;
            arg->abi_slot = param->abi_slot;
            arg->abi_tail = param->abi_tail;
            param = param->next;
        }
        arg->next = args;
        args = arg;
        ++count;
    }
    if (count < sym->arity || (count != sym->arity && !sym->variadic))
        return bad("argument count mismatch");
    if (braces) {
        // ABI slots are already assigned. Restore source order for every
        // initializer-clause, including arguments passed on the stack.
        Node *ordered = nullptr;
        while (args) {
            Node *current = args;
            args = args->next;
            current->next = ordered;
            ordered = current;
        }
        args = ordered;
    } else if (object && args && args->next) {
        // The implicit receiver precedes every explicit argument.
        Node **last = &args;
        while ((*last)->next) last = &(*last)->next;
        Node *self = *last;
        *last = nullptr;
        self->next = args;
        args = self;
    }
    Node *n = node(CALL, args, callee);
    if (n) {
        for (Node *arg = args; arg; arg = arg->next) {
            if (!arg->after_call) continue;
            if (!n->third) n->third = node(BLOCK);
            Node *action = node(BLOCK, arg->after_call);
            if (!action || !n->third) return nullptr;
            action->next = n->third->left;
            n->third->left = action;
        }
        n->symbol = sym;
        // Scope cleanup and base destruction always target the selected
        // complete/base destructor directly. Scalar delete selects D0.
        if (object && !sym->destructor) n->virtual_slot = sym->virtual_slot;
        n->value = count + sym->indirect_return;
        n->type = sym->type;
        if (aggregate_abi(n->type)) {
            int size = align_to(n->type->size, 8);
            if (!size || size > 16777216 - fn.frame)
                return bad("invalid record result");
            fn.frame = align_to(fn.frame, n->type->align > 8 ? n->type->align : 8) + size;
            n->result_slot = fn.frame;
            if (sym->indirect_return && nontrivial(n->type, 0)) {
                Node *object = stored_part(n->type, n->result_slot, nullptr, 0);
                if (!object) return nullptr;
                return object_expression(object, node(EXPR, n), object);
            }
        }
        if (sym->returns_reference && sym->type->base->kind == FUNCTION_TYPE) {
            // The call already returns the function address. A second
            // dereference would read instructions as a pointer.
            n->function_designator = true;
        } else if (sym->returns_reference) {
            n = node(DEREF, n);
            if (n) {
                n->type = sym->type->base;
                n->xvalue = sym->returns_rvalue;
            }
        }
    }
    return n;
}

static bool parse_fragment(TCPPState *state, Source source, Unit *unit);

// Global replacements may occur after their first use. Emit fallback
// definitions only after the whole translation unit has been parsed.
// Process wrappers before their dependencies, and delete last because
// synthesizing the standard exceptions also creates deleting destructors.
static const char *storage_declarations[] = {
    "void *operator new(unsigned long);", "void operator delete(void *) noexcept;",
    "void *operator new[](unsigned long);", "void operator delete[](void *) noexcept;"
};
static const char *storage_definitions[] = {
    "__builtin_tcpp_standard_exceptions;\n"
    "namespace std { class bad_alloc; }\n"
    "extern \"C\" void *calloc(unsigned long, unsigned long);\n"
    "inline void *operator new(unsigned long n) {\n"
    "  void *p = calloc(1, n ? n : 1UL); if (!p) throw std::bad_alloc(); return p;\n"
    "}\n",
    "extern \"C\" void free(void *);\n"
    "inline void operator delete(void *p) noexcept { free(p); }\n",
    "inline void *operator new[](unsigned long n) { return ::operator new(n); }\n",
    "inline void operator delete[](void *p) noexcept { ::operator delete(p); }\n",
    "namespace std { struct nothrow_t; }\n"
    "inline void *operator new(unsigned long n, const std::nothrow_t &) noexcept {\n"
    "  try { return ::operator new(n); } catch (...) { return nullptr; }\n"
    "}\n",
    "namespace std { struct nothrow_t; }\n"
    "inline void operator delete(void *p, const std::nothrow_t &) noexcept { ::operator delete(p); }\n",
    "namespace std { struct nothrow_t; }\n"
    "inline void *operator new[](unsigned long n, const std::nothrow_t &) noexcept {\n"
    "  try { return ::operator new[](n); } catch (...) { return nullptr; }\n"
    "}\n",
    "namespace std { struct nothrow_t; }\n"
    "inline void operator delete[](void *p, const std::nothrow_t &) noexcept { ::operator delete[](p); }\n"
};

static int storage_index(Token name) {
    return matches(name, "@nw") ? 0 : matches(name, "@dl") ? 1 : matches(name, "@na") ? 2 : 3;
}

static void request_storage(Unit *unit, Symbol *sym) {
    if (sym->owner || sym->defined || (!allocation_name(sym->name) && !deallocation_name(sym->name))) return;
    int index = storage_index(sym->name);
    if (sym->arity == 2) {
        Parameter *tag = sym->params->next;
        if (!tag->reference || tag->rvalue || !tag->type->base->read_only ||
            !tag->type->base->name || !matches(*tag->type->base->name, "std$nothrow_t")) return;
        index += 4;
    } else if (sym->arity != 1) return;
    unit->storage_ops[index] = sym;
}

Symbol *Parser::global_storage(Token name) {
    for (Symbol *s = lookup(name); s; s = s->overload)
        if (s->arity == 1) return s;
    const char *code = storage_declarations[storage_index(name)];
    if (!parse_fragment(state, {code, strlen(code)}, unit)) return nullptr;
    return lookup(name);
}

// Only arrays have a cookie. Store row count separately from the raw
// address supplied to operator delete[]. No heap calls for placement alone.
static const char storage_source[] =
    "static unsigned long __tcpp_array_bound(unsigned long n, unsigned long required) noexcept {\n"
    "  return n < required ? ~0UL : n;\n"
    "}\n"
    "static unsigned long __tcpp_capacity(unsigned long count, unsigned long width) noexcept {\n"
    "  return count > ((~0UL >> 1) - 16) / width ? 0UL : 16 + count * width;\n"
    "}\n"
    "static void *__tcpp_array_data(void *p, unsigned long n) noexcept {\n"
    "  if (!p) return nullptr; *(unsigned long *)p = n; return (unsigned long *)p + 2;\n"
    "}\n"
    "static unsigned long __tcpp_count(const void *p) noexcept {\n"
    "  if (!p) return 0; return *((const unsigned long *)p - 2);\n"
    "}\n"
    "static void *__tcpp_raw(void *p) noexcept { return (unsigned long *)p - 2; }\n"
    "static void __tcpp_zero(void *p, unsigned long bytes) noexcept {\n"
    "  if (p) for (unsigned long i=0; i<bytes; ++i) ((unsigned char *)p)[i]=0;\n"
    "}\n";

static const char checked_allocation_source[] =
    "__builtin_tcpp_standard_exceptions;\n"
    "namespace std { class bad_array_new_length; }\n"
    "static unsigned long __tcpp_checked_size(unsigned long bytes) {\n"
    "  if (!bytes) throw std::bad_array_new_length(); return bytes;\n"
    "}\n";

// The signed parent index encodes both ancestry and edge access. First
// look for an enclosing target on the source's public path. A cross-cast
// also requires an unambiguous target reachable from the complete object.
static const char cast_source[] =
    "static void *__tcpp_dynamic(void *p, void *target, void *source) noexcept {\n"
    "  if (!p) return nullptr;\n"
    "  long *table = *(long **)p;\n"
    "  char *top = (char *)p + table[-2];\n"
    "  if (!target) return top;\n"
    "  void **type = reinterpret_cast<void **>(table[-1]);\n"
    "  if (!type || type[1] != (void *)type || !type[0]) return nullptr;\n"
    "  long *rows = (long *)type[0];\n"
    "  long *primary = *(long **)top;\n"
    "  void *dest = nullptr, *enclosing = nullptr;\n"
    "  bool visible = false, accessible = false, many = false, ambiguous = false;\n"
    "  for (long i = 0; rows[i]; i += 3) {\n"
    "    long slot = rows[i+1] >> 32;\n"
    "    char *at = top + (unsigned)rows[i+1];\n"
    "    if (slot) at = at + primary[-2-slot];\n"
    "    bool src = rows[i] == reinterpret_cast<long>(source) && at == p;\n"
    "    bool match = rows[i] == reinterpret_cast<long>(target);\n"
    "    if (!src && !match) continue;\n"
    "    if (match) { if (dest && dest != at) many = true; dest = at; }\n"
    "    long path = i+1;\n"
    "    while (path > 0) {\n"
    "      if (src && rows[path-1] == reinterpret_cast<long>(target)) {\n"
    "        long v = rows[path] >> 32;\n"
    "        char *owner = top + (unsigned)rows[path];\n"
    "        if (v) owner = owner + primary[-2-v];\n"
    "        if (enclosing && enclosing != owner) ambiguous = true;\n"
    "        enclosing = owner;\n"
    "      }\n"
    "      path = rows[path+1];\n"
    "    }\n"
    "    if (!path && src) visible = true;\n"
    "    if (!path && match) accessible = true;\n"
    "  }\n"
    "  if (enclosing && !ambiguous) return enclosing;\n"
    "  if (visible && accessible && !many) return dest;\n"
    "  return nullptr;\n"
    "}\n";

// Allocation and reference casts can be compiled without headers.
// Keep a single definition in the unit. Each parser sees only
// the names it explicitly introduces through forward declarations.
static const char standard_exception_source[] =
    "namespace std {\n"
    "  class exception {\n"
    "  public:\n"
    "    virtual ~exception() noexcept {}\n"
    "    virtual const char *what() const noexcept { return \"std::exception\"; }\n"
    "  };\n"
    "  class bad_alloc : public exception {\n"
    "  public:\n"
    "    const char *what() const noexcept override { return \"std::bad_alloc\"; }\n"
    "  };\n"
    "  class bad_array_new_length : public bad_alloc {\n"
    "  public:\n"
    "    const char *what() const noexcept override { return \"std::bad_array_new_length\"; }\n"
    "  };\n"
    "  class bad_cast : public exception {\n"
    "  public:\n"
    "    const char *what() const noexcept override { return \"std::bad_cast\"; }\n"
    "  };\n"
    "  class bad_typeid : public exception {\n"
    "  public:\n"
    "    const char *what() const noexcept override { return \"std::bad_typeid\"; }\n"
    "  };\n"
    "}\n";

bool Parser::standard_exceptions() {
    Token key = {TK_WORD, tok.at, "std$bad_typeid", 14};
    Type *known = record(key);
    if (known && known->size) return true;
    Source source = {standard_exception_source, sizeof(standard_exception_source) - 1};
    return parse_fragment(state, source, unit);
}

static const char checked_ref_source[] =
    "__builtin_tcpp_standard_exceptions;\n"
    "namespace std { class bad_cast; }\n"
    "static void *__tcpp_checked_ref(void *p) {\n"
    "  if (!p) throw std::bad_cast();\n"
    "  return p;\n"
    "}\n";

static const char typeid_source[] =
    "__builtin_tcpp_standard_exceptions;\n"
    "namespace std { class bad_typeid; }\n"
    "static void *__tcpp_typeid(void *p) {\n"
    "  if (!p) throw std::bad_typeid();\n"
    "  void **table = *(void ***)p;\n"
    "  return table[-1];\n"
    "}\n";

// Exception objects are independent of source frames. Hold one reference
// while propagating and one for each active handler, including rethrows
// caught by another handler nested inside the first one.
static const char exception_source[] =
    "extern \"C\" void *calloc(unsigned long, unsigned long);\n"
    "extern \"C\" void free(void *);\n"
    "static unsigned long *__tcpp_eh_new(void *types, unsigned long bytes, unsigned long destroy) noexcept {\n"
    "  unsigned long *p = (unsigned long *)calloc(1, bytes + 32);\n"
    "  if (!p) __builtin_abort();\n"
    "  p[0] = (unsigned long)types; p[1] = 1; p[3] = destroy; return p;\n"
    "}\n"
    "static void *__tcpp_eh_match(unsigned long *p, unsigned long key, int mode) noexcept {\n"
    "  long *types = (long *)p[0];\n"
    "  if (types[1] == -1 && mode) {\n"
    "    p[2] = mode == 2 ? ~0UL : 0UL; return p + 2;\n"
    "  }\n"
    "  for (int i=0; types[i]; i+=2) {\n"
    "    if ((unsigned long)types[i] != key) continue;\n"
    "    long offset = types[i+1];\n"
    "    if (offset <= -2) {\n"
    "      if (!mode) return nullptr;\n"
    "      p[2] = p[4] ? p[4] + (unsigned long)(-2-offset) : 0UL; return p+2;\n"
    "    }\n"
    "    if (offset == -1 && i && !mode) return nullptr;\n"
    "    if (offset < 0) offset = 0;\n"
    "    return (char *)(p+4) + offset;\n"
    "  }\n"
    "  return nullptr;\n"
    "}\n"
    "static void *__tcpp_eh_enter(void **state, void *object) noexcept {\n"
    "  void *previous = state[1]; state[1] = object; return previous;\n"
    "}\n"
    "static void __tcpp_eh_end(void **state, void *previous) noexcept {\n"
    "  unsigned long *p = (unsigned long *)state[1]; state[1] = previous;\n"
    "  if (--p[1]) return;\n"
    "  typedef void (*__tcpp_eh_drop)(void *);\n"
    "  __tcpp_eh_drop destroy = (__tcpp_eh_drop)p[3];\n"
    "  if (destroy) destroy(p+4);\n"
    "  free(p);\n"
    "}\n"
    "static void __tcpp_eh_cancel(void *p) noexcept {\n"
    "  free(p);\n"
    "}\n"
    "static void *__tcpp_eh_rethrow(void **state) noexcept {\n"
    "  unsigned long *p = (unsigned long *)state[1];\n"
    "  if (!p) __builtin_abort(); ++p[1]; return p;\n"
    "}\n";

Node *Parser::runtime_call(const char *name, Node *a, Node *b, Node *c) {
    Token key = {TK_WORD, tok.at, name, strlen(name)};
    Symbol *sym = lookup(key);
    if (!sym) {
        Source source = {storage_source, sizeof(storage_source) - 1};
        if (matches(key, "__tcpp_checked_size"))
            source = {checked_allocation_source, sizeof(checked_allocation_source) - 1};
        if (!strncmp(name, "__tcpp_eh_", 10)) source = {exception_source, sizeof(exception_source) - 1};
        if (matches(key, "__tcpp_dynamic")) source = {cast_source, sizeof(cast_source) - 1};
        if (matches(key, "__tcpp_checked_ref")) source = {checked_ref_source, sizeof(checked_ref_source) - 1};
        if (matches(key, "__tcpp_typeid")) source = {typeid_source, sizeof(typeid_source) - 1};
        if (!parse_fragment(state, source, unit)) return nullptr;
        sym = lookup(key);
    }
    if (!sym || sym->arity != (c ? 3 : b ? 2 : 1) || !a)
        return bad("invalid dynamic storage helper");
    Node *first = node(CONVERT, a);
    if (!first) return nullptr;
    first->type = sym->params->type;
    Node *args = first;
    if (b) {
        args = node(CONVERT, b);
        if (!args) return nullptr;
        args->type = sym->params->next->type;
        args->abi_slot = 1;
        args->next = first;
    }
    if (c) {
        Node *third = node(CONVERT, c);
        if (!third) return nullptr;
        third->type = sym->params->next->next->type;
        third->abi_slot = 2;
        third->next = args;
        args = third;
    }
    Node *result = node(CALL, args);
    if (result) {
        result->symbol = sym;
        result->type = sym->type;
    }
    return result;
}

// delete[] starts from the cookie count. A failed array construction
// already has the number of completed elements in the same index slot.
Node *Parser::destroy_prefix(Node *object, Node *index, Node *count) {
    Node *stop = cleanups;
    if (!schedule(object, 0)) return nullptr;
    if (cleanups == stop) return node(BLOCK);
    Node *actions = cleanup(stop);
    cleanups = stop;
    Node *step = node(PREINC, index);
    Node *loop = node(LOOP);
    Node *zero = node(NUM);
    if (!actions || !step || !loop || !zero) return nullptr;
    step->type = index->type;
    step->value = -1;
    // Decrement once per object, even when it has several member destructors.
    Node *decrement = node(EXPR, step);
    if (!decrement) return nullptr;
    decrement->next = actions;
    if (count) loop->left = node(EXPR, binary(ASSIGN, index, count));
    loop->right = binary(GT, index, zero);
    loop->fourth = node(BLOCK, decrement);
    if (!loop->right || !loop->fourth || (count && !loop->left)) return nullptr;
    return loop;
}

// Match the selected placement function by parameter types, without
// overload conversions. Save the lowered arguments in evaluation order:
// the cleanup must never evaluate the user's placement expressions again.
Node *Parser::placement_cleanup(Type *element, bool global, bool array, Node *allocation, Node *ptr) {
    Token key = {TK_WORD, tok.at, array ? "@da" : "@dl", 3};
    Symbol *head = global ? nullptr : member_symbol(element, key);
    if (!head) head = lookup(key);
    Symbol *selected = nullptr;
    for (Symbol *s = head; s; s = s->overload) {
        if (s->arity != allocation->symbol->arity) continue;
        Parameter *a = allocation->symbol->params->next, *b = s->params->next;
        while (a && b && a->reference == b->reference && a->rvalue == b->rvalue &&
               same_type(a->type, b->type)) {
            a = a->next;
            b = b->next;
        }
        if (a || b) continue;
        if (selected) return nullptr;
        selected = s;
    }
    if (!selected) return nullptr;
    if (selected->deleted) return bad("deleted placement deallocation function");
    if (selected->arity == 2 && !selected->params->next->reference &&
        selected->params->next->type->kind == ULONG_TYPE)
        return bad("placement new selects a usual sized deallocation function");
    if (selected->owner && (!check_base(element, selected->owner) ||
                            !accessible(selected->owner, selected->access))) return nullptr;
    if (!ptr) return nullptr;
    if (selected->deferred_body && !instantiate_member(selected)) return nullptr;
    request_storage(unit, selected);
    Node *release = node(CALL);
    if (!release) return nullptr;
    release->symbol = selected;
    release->type = &void_type;
    release->value = selected->arity;
    Node **out = &release->left;
    // finish_call stores the size argument last. The corresponding first
    // argument of operator delete is the returned address, not the size.
    Node **link = &allocation->left;
    while (*link && (*link)->next) {
        Node *arg = *link;
        if (arg->after_call) return bad("unsupported temporary in placement deallocation");
        Node *saved = hidden(arg->type);
        Node *capture = node(ASSIGN, saved, arg);
        if (!saved || !capture) return nullptr;
        capture->type = saved->type;
        capture->abi_slot = saved->abi_slot = arg->abi_slot;
        capture->abi_tail = saved->abi_tail = arg->abi_tail;
        capture->next = arg->next;
        arg->next = nullptr;
        *link = capture;
        link = &capture->next;
        *out = saved;
        out = &saved->next;
    }
    *out = node(CONVERT, ptr);
    if (!*out) return nullptr;
    (*out)->type = selected->params->type;
    return node(EXPR, release);
}

// For a class-specific delete prefer the unsized form. A sized delete
// receives the complete object size, or the original array request size.
Node *Parser::deallocate(Type *element, bool global, bool array, Node *ptr, int width, bool rollback) {
    Token key = {TK_WORD, tok.at, array ? "@da" : "@dl", 3};
    Symbol *head = global ? nullptr : member_symbol(element, key);
    Symbol *release = nullptr;
    if (head) {
        if (!check_base(element, head->owner)) return nullptr;
        for (Symbol *s = head; s; s = s->overload) {
            if (s->arity == 1) {
                release = s;
                break;
            }
            if (s->arity == 2 && !s->params->next->reference && s->params->next->type->kind == ULONG_TYPE)
                release = s;
        }
        if (!release) return rollback ? nullptr : bad("no usual class deallocation function");
        if (release->deleted) return bad("deleted deallocation function");
        if (!accessible(release->owner, release->access)) return nullptr;
    } else if (ptr) release = global_storage(key);
    if (!ptr || !release) return nullptr;
    Node *arg = node(CONVERT, array ? runtime_call("__tcpp_raw", ptr) : ptr);
    if (!arg || !arg->left) return nullptr;
    arg->type = release->params->type;
    if (release->arity == 2) {
        Node *bytes = node(NUM);
        if (!bytes) return nullptr;
        bytes->type = &ulong_type;
        bytes->value = width;
        arg->next = array ? runtime_call("__tcpp_capacity", runtime_call("__tcpp_count", ptr), bytes) : bytes;
        if (!arg->next) return nullptr;
    }
    return finish_call(release, nullptr, arg, false, false, true);
}

// Materialize a pointer and element index in the current frame. Synthesize
// ordinary statements so constructor calls use the normal ABI and alignment.
Node *Parser::storage(bool create, bool global) {
    bool array = false;
    Type *element = nullptr, *result_type = nullptr;
    int per_row = 1;
    Node *value = nullptr, *placement = nullptr, *items = nullptr;
    Node *allocation = nullptr, *rows = nullptr, *clear = nullptr;
    bool borrowed = false, value_init = false;
    if (create) {
        bool grouped = take("("), ref = false, rv = false;
        if (grouped && (!starts_type() || type_expression(true))) {
            if (!arguments(&placement, ")", nullptr, nullptr) || !placement)
                return bad("expected placement arguments");
            grouped = take("(");
        }
        element = grouped ? type_id(&ref, &rv) : stars(base_type());
        if (!element || ref || (grouped && !close())) return bad("expected allocated object type");
        Node *length = node(NUM);
        if (!length) return nullptr;
        length->value = 1;
        if (element->kind == ARRAY && !element->size)
            return bad("expected a complete allocated array type");
        if (element->kind == ARRAY && (grouped || !is("["))) {
            array = true;
            length->value = element->size / element->base->size;
            element = element->base;
        } else if (!grouped && take("[")) {
            array = true;
            length = expr();
            if (!length || floating(length->type) || length->type->kind >= SCOPED_ENUM ||
                !expect("]", "expected ']'")) return bad("expected integral array element count");
            int64_t bound;
            if (!unsigned_integer(length->type) && evaluate(length, &bound) && bound < 0)
                return bad("negative array element count");
            element = this->array(element, 1);
        }
        if (!element || !element->size || element->kind == FUNCTION_TYPE || abstract_object(element))
            return bad("expected complete object type after new");
        // The public result and allocation cookie describe rows. Only the
        // lifetime loop walks the individual objects in contiguous storage.
        result_type = pointer(element);
        if (!result_type) return nullptr;
        while (element->kind == ARRAY) element = element->base;
        per_row = result_type->base->size / element->size;
        if ((array || (!is("(") && !is("{"))) && reference_fields(element) && !special(element, true) &&
            !constructor_template(element) && !has_defaults(element))
            return bad("expected complete object type after new");
        if (element->read_only) {
            if (!is("(") && !is("{") && !special(element, true) && !constructor_template(element))
                return bad("const allocation requires an initializer");
            // Initialization may write the new storage. Retain the declared
            // qualification on the expression exposed to the caller.
            element = qualified_type(element, false);
            if (!element) return nullptr;
        }
        int64_t extent;
        if (array && evaluate(length, &extent) &&
            (uint64_t)extent > (((uint64_t)-1 >> 1) - 16) / (uint64_t)result_type->base->size)
            return bad("array allocation exceeds target object size");
        value_init = array && (is("(") || is("{"));
        if (array && take("(")) {
            if (!close()) return nullptr;
        } else if (array && take("{")) {
            if (!arguments(&items, "}")) return nullptr;
            if (items) {
                if (result_type->base->kind == ARRAY ||
                    (element->kind >= VOID_TYPE && element->kind != POINTER && !method_pointer(element)))
                    return bad("expected a one-dimensional scalar array initializer");
                Node *count = node(NUM);
                if (!count) return nullptr;
                count->type = &ulong_type;
                for (Node *v = items; v; v = v->next) ++count->value;
                int64_t bound;
                if (evaluate(length, &bound)) {
                    if ((uint64_t)bound < (uint64_t)count->value)
                        return bad("too many array initializers");
                } else {
                    // Evaluate the bound once. An undersized request takes
                    // the allocator's overflow path before any list effects.
                    length = runtime_call("__tcpp_array_bound", length, count);
                    if (!length) return nullptr;
                }
            }
        }
        Node *width = node(NUM);
        if (!width) return nullptr;
        width->value = result_type->base->size;
        Token key = {TK_WORD, tok.at, array ? "@na" : "@nw", 3};
        Symbol *allocate = global ? nullptr : member_symbol(element, key);
        if (allocate && !check_base(element, allocate->owner)) return nullptr;
        if (!allocate) allocate = placement ? lookup(key) : global_storage(key);
        if (!allocate) return bad("no matching allocation function");
        width->type = &ulong_type;
        // Resolve overloads before deciding whether this is the standard
        // non-allocating placement form. Its result has no array overhead.
        Node *bytes = array ? hidden(&ulong_type) : width;
        if (!bytes) return nullptr;
        Node *argument = node(CONVERT, bytes);
        if (!argument) return nullptr;
        argument->type = &ulong_type;
        argument->next = placement;
        allocation = finish_call(allocate, nullptr, argument, false, false, !placement && !allocate->owner);
        if (!allocation) return nullptr;
        value = allocation;
        if (array) {
            Symbol *op = allocation->symbol;
            Parameter *extra = op->params->next;
            borrowed = !op->owner && op->arity == 2 && !extra->reference &&
                       extra->type->kind == POINTER && extra->type->base == &void_type;
            rows = hidden(&ulong_type);
            if (!rows) return nullptr;
            Node *count = binary(ASSIGN, rows, length);
            Node *capacity = runtime_call("__tcpp_capacity", rows, width);
            if (!count || !capacity) return nullptr;
            if (!op->nonthrowing) capacity = runtime_call("__tcpp_checked_size", capacity);
            Node *save = binary(ASSIGN, bytes, capacity);
            if (!save) return nullptr;
            if (borrowed) {
                Node *overhead = node(NUM);
                if (!overhead) return nullptr;
                overhead->value = 16;
                argument->left = binary(SUB, bytes, overhead);
                if (!argument->left) return nullptr;
            } else value = runtime_call("__tcpp_array_data", allocation, rows);
            if (!value) return nullptr;
            if (op->nonthrowing) {
                value = node(CHOOSE, bytes, value);
                if (!value || !(value->third = node(NUM))) return nullptr;
                value->type = op->type;
            }
            value = sequence_before(save, value);
            if (!value) return nullptr;
            value = sequence_before(count, value);
            if (value_init && !special(element, true) && !constructor_template(element)) {
                clear = binary(MUL, rows, width);
                if (!clear) return nullptr;
            }
        }
        value = node(CONVERT, value);
        if (value) value->type = result_type->base->kind == ARRAY ? result_type : pointer(element);
    } else {
        array = take("[");
        if (array && !expect("]", "expected ']'")) return nullptr;
        value = expr(14);
        if (!value || value->type->kind != POINTER || value->type->signature)
            return bad("delete requires an object pointer");
        // C++17 permits an incomplete class here when its eventual definition
        // has a trivial destructor and no class-specific deallocation function.
        if (!value->type->base->size && value->type->base->kind != RECORD)
            return bad("delete requires a typed pointer");
        element = value->type->base;
        while (element->kind == ARRAY) element = element->base;
        if (element->size) per_row = value->type->base->size / element->size;
    }
    if (!value || !value->type || fn.frame > 16777184) return nullptr;
    Node *ptr = node(VAR), *idx = node(VAR), *body = node(BLOCK);
    if (!ptr || !idx || !body) return nullptr;
    fn.frame = align_to(fn.frame, 8) + 16;
    ptr->value = fn.frame;
    ptr->type = value->type;
    idx->value = fn.frame - 8;
    idx->type = &ulong_type;
    body->left = node(EXPR, binary(ASSIGN, ptr, value));
    if (!body->left) return nullptr;
    Node *partial = nullptr;
    Symbol *method = special(element, create);
    bool has_template = create && constructor_template(element);
    if (!create && !array && method && method->virtual_slot) {
        Node *object = node(DEREF, ptr);
        if (!object) return nullptr;
        object->type = element;
        Node *invoke = call(method, object, true);
        if (!invoke) return nullptr;
        invoke->virtual_slot = method->virtual_slot + (global ? 0 : 1);
        Node *action = node(EXPR, invoke);
        if (!action) return nullptr;
        if (global) {
            // Save the complete address before destruction changes vptrs.
            Node *top = runtime_call("__tcpp_dynamic", ptr, node(NUM), node(NUM));
            Node *saved = top ? hidden(top->type) : nullptr;
            Node *capture = node(EXPR, binary(ASSIGN, saved, top));
            Node *release = saved ? deallocate(element, true, false, saved, element->size) : nullptr;
            if (!capture || !saved || !release) return nullptr;
            Node *drop = node(EXPR, release);
            capture->next = node(ROLLBACK_SCOPE, action, drop);
            if (!drop || !capture->next) return nullptr;
            capture->next->next = drop;
            action = node(BLOCK, capture);
        }
        body->left->next = node(IF, ptr, action);
        Node *seq = node(SEQUENCE, body, node(NUM));
        if (seq) seq->type = &void_type;
        return seq;
    }
    if (items) {
        Node *group = node(BLOCK);
        if (!group) return nullptr;
        Node **tail = &group->left;
        int i = 0;
        while (items) {
            Node *item = items;
            items = item->next;
            item->next = nullptr;
            if (element->kind == BOOL_TYPE && (pointer_like(item->type) || item->type->kind == MEMBER_POINTER))
                return bad("narrowing array initializer");
            item = scalar(item, element);
            if (!item || (element->kind < VOID_TYPE && !list_integer(element, item)))
                return bad("narrowing array initializer");
            Node *index = node(NUM);
            if (!index) return nullptr;
            index->value = i++;
            Node *dest = node(DEREF, binary(ADD, ptr, index));
            if (!dest) return nullptr;
            dest->type = element;
            *tail = node(EXPR, binary(ASSIGN, dest, item));
            if (!*tail) return nullptr;
            tail = &(*tail)->next;
        }
        body->left->next = group;
    } else if (create && !array && (method || has_template || is("(") || is("{") ||
                             has_defaults(element) || needs_constructor(element, 0))) {
        // Keep argument evaluation inside the allocation-success branch.
        Node *object = node(DEREF, ptr);
        if (!object) return nullptr;
        object->type = element;
        Node *init = nullptr;
        if (method || has_template) init = construct(method, object, false);
        else if (element->kind == RECORD && !is("{")) {
            bool parens = take("(");
            if (parens && !take(")")) init = record_operand(object);
            else {
                init = fill_defaults(element, object, node(BLOCK));
                // Caller-provided storage has not been zeroed by calloc.
                if (init && parens) {
                    Node *zero = node(ZERO_FILL, object);
                    if (!zero) return nullptr;
                    zero->next = init;
                    init = node(BLOCK, zero);
                }
            }
        } else if (element->kind == RECORD) {
            Node *source = temporary_record(element);
            if (!source) return nullptr;
            if (source->kind == TEMPORARY && !initializer_list_type(element)) {
                init = node(INITIALIZE_INTO, source->left, object);
                if (init) init->result_slot = source->value;
            } else init = copy_part(object, source, false, false, 0);
        } else {
            Node *input = functional(element);
            if (!input) return nullptr;
            init = node(EXPR, binary(ASSIGN, object, input));
        }
        if (!init) return nullptr;
        body->left->next = init;
    } else if (create ? (has_defaults(element) || needs_constructor(element, 0))
                      : nontrivial(element, 0)) {
        Node *limit = create ? rows : array ? runtime_call("__tcpp_count", ptr) : node(NUM);
        if (!array && limit) limit->value = 1;
        if (!limit) return nullptr;
        Node *first = ptr;
        if (ptr->type->base->kind == ARRAY) {
            first = node(CONVERT, ptr);
            Node *width = node(NUM);
            if (!first || !width) return nullptr;
            first->type = pointer(element);
            width->value = per_row;
            // The allocation checked count * sizeof(row) for overflow.
            limit = binary(MUL, limit, width);
            if (!first->type || !limit) return nullptr;
        }
        Node *object = node(DEREF, binary(ADD, first, idx));
        if (!object) return nullptr;
        object->type = element;
        if (create) {
            Node *zero = node(NUM);
            Node *loop = node(LOOP);
            if (!zero || !loop) return nullptr;
            body->left->next = loop;
            loop->left = node(EXPR, binary(ASSIGN, idx, zero));
            loop->right = binary(LT, idx, limit);
            loop->third = node(PREINC, idx);
            if (!loop->left || !loop->right || !loop->third) return nullptr;
            loop->third->type = idx->type;
            loop->third->value = 1;
            if (has_template) loop->fourth = constructor_args(method, object, false, false, nullptr, false, false);
            else loop->fourth = method ? node(EXPR, call(method, object, true)) : fill_defaults(element, object, node(BLOCK));
            if (!loop->fourth || !(partial = destroy_prefix(object, idx, nullptr))) return nullptr;
        } else {
            body->left->next = destroy_prefix(object, idx, limit);
            if (!body->left->next) return nullptr;
        }
    }
    if (create && clear) {
        Node *zero = node(EXPR, runtime_call("__tcpp_zero", ptr, clear));
        if (!zero) return nullptr;
        zero->next = body->left->next;
        body->left->next = zero;
    }
    Node *result = nullptr;
    if (create) {
        // Lookup and access checks apply even to "new X" with a trivial
        // default constructor. A null cleanup operand requests lookup only.
        Node *cleanup_ptr = body->left->next ? ptr : nullptr;
        Node *release = nullptr;
        if (placement) {
            if (cleanup_ptr && array && !borrowed) cleanup_ptr = runtime_call("__tcpp_raw", ptr);
            release = placement_cleanup(element, global, array, allocation, cleanup_ptr);
        } else {
            Node *call = deallocate(element, global, array, cleanup_ptr, ptr->type->base->size, true);
            if (call) release = node(EXPR, call);
        }
        if (state->error.message) return nullptr;
        if (body->left->next) {
            if (partial) {
                partial->next = release;
                release = node(BLOCK, partial);
            }
            Node *actions = node(BLOCK, body->left->next);
            if (release) actions = node(ROLLBACK_SCOPE, actions, release);
            // A nonthrowing allocator can return null even for a nonzero count.
            body->left->next = node(IF, ptr, actions);
            if (!body->left->next) return nullptr;
        }
        // The hidden slot is an lvalue, but a new-expression is a prvalue.
        result = node(CONVERT, ptr);
    } else {
        Node *call = deallocate(element, global, array, ptr, ptr->type->base->size);
        if (!call) return nullptr;
        Node *release = node(EXPR, call);
        Node *actions = body->left->next;
        if (actions) {
            actions = node(ROLLBACK_SCOPE, actions, release);
            if (!actions) return nullptr;
            actions->next = release;
        }
        body->left->next = node(IF, ptr, node(BLOCK, actions ? actions : release));
        result = node(NUM);
        if (result) result->type = &void_type;
    }
    if (!result) return nullptr;
    if (create) result->type = result_type;
    Node *seq = node(SEQUENCE, body, result);
    if (seq) seq->type = result->type;
    return seq;
}

// The ABI receiver inside a lambda is the closure. The source-level
// object comes from the nearest enclosing member function or its copy.
Node *Parser::lexical_object() {
    if (!active_lambda) return receiver();
    if (!active_lambda->object) return bad("this was not captured");
    return member(receiver(), active_lambda->object->name, false);
}

bool Parser::capture_object(Closure *closure, bool copy) {
    if (closure->object) return fail("duplicate this capture");
    Node *source = lexical_object();
    Token key = {TK_WORD, tok.at, "$object", 7};
    if (!source || !capture(closure, key, !copy, false, source)) return false;
    closure->object = closure->type->fields;
    if (copy) closure->object->type = source->type;
    return true;
}

bool Parser::capture(Closure *closure, Token name, bool reference, bool automatic, Node *init) {
    Type *owner = closure->type;
    for (Field *f = owner->fields; f; f = f->next)
        if (same(f->name, name)) return automatic || fail("duplicate lambda capture");
    for (LambdaParameter *p = closure->params; p; p = p->next)
        if (same(p->name, name)) return automatic || fail("lambda parameter shadows capture");
    Local *l = locals;
    while (l && !same(l->name, name)) l = l->next;
    Type *type = nullptr;
    if (init) {
        if (reference && !lvalue(init)) return fail("reference capture requires an lvalue");
        type = deduce(init, false, reference, false);
        if (!type) return false;
    } else if (l && l->linkage && l->linkage->arity < 0) {
        return automatic || fail("cannot capture a static local");
    } else if (l && !l->linkage && l->type) {
        type = l->reference ? l->type->base : l->type;
    } else if (!l && fn.symbol && matches(fn.symbol->name, "$invoke")) {
        // The enclosing lambda's copy belongs to that closure. Its
        // reference field, in contrast, still names the original object.
        Field *outer = fn.symbol->owner->fields;
        while (outer && !same(outer->name, name)) outer = outer->next;
        if (outer) {
            type = outer->reference ? outer->type->base : outer->type;
            if (!outer->reference && fn.symbol->is_const)
                type = qualified_type(type, true);
        }
    }
    if (!type && automatic && closure->context && !closure->object) {
        Type *owner_class = member_owner(closure->context, name);
        Symbol *method = owner_class ? lookup(name, owner_class) : nullptr;
        if (owner_class && !(method && method->is_static) && !member_alias(owner_class, name))
            return capture_object(closure, false);
    }
    if (!type) return automatic || fail("expected local variable in capture");
    // A template argument inside a lambda may use the original constexpr
    // object. A delayed specialization must not retain the parent arena.
    if (!init && reference && l && !l->reference && type->kind == RECORD &&
        type->read_only && l->constant_object && !l->constant_object->address_only) {
        Arena *arena = &unit->persistent;
        Local *entry = (Local *)arena->alloc(sizeof(Local));
        ConstantObject *snapshot = (ConstantObject *)arena->alloc(sizeof(ConstantObject));
        if (!entry || !snapshot) return fail("out of memory");
        if (snapshot->append(arena, 0, l->constant_object)) {
            entry->name = name;
            entry->constant_object = snapshot;
            entry->next = closure->constants;
            closure->constants = entry;
        }
    }
    if (reference) type = pointer(type);
    if (!type) return false;
    int offset = align_to(owner->size, type->align);
    if (type->size > 16777216 - offset) return fail("excessive closure size");
    Field *f = (Field *)unit->persistent.alloc(sizeof(Field));
    if (!f) return fail("out of memory");
    *f = {name, type, offset, owner->fields, true, reference, false, false, false, 0, nullptr, nullptr, 0, 0, 0, 0};
    owner->fields = f;
    owner->size = offset + type->size;
    if (owner->align < type->align) owner->align = type->align;
    return true;
}

Symbol *Parser::lambda_method(Closure *closure, Node *raw) {
    if (closure->method) return closure->method;
    if (template_depth >= 16) {
        fail("lambda nesting limit exceeded");
        return nullptr;
    }
    Arena *arena = &unit->persistent;
    Symbol *method = (Symbol *)arena->alloc(sizeof(Symbol));
    Parameter *self = (Parameter *)arena->alloc(sizeof(Parameter));
    if (!method || !self) {
        fail("out of memory");
        return nullptr;
    }
    method->name = {TK_WORD, closure->name.at, "$invoke", 7};
    method->owner = closure->type;
    method->type = &void_type;
    method->infer_return = true;
    method->internal = method->defined = true;
    method->is_const = !closure->mutable_body;
    method->variadic = closure->variadic;
    method->is_constexpr = closure->explicit_constexpr;
    self->type = pointer(closure->type);
    if (!self->type) return nullptr;
    self->name = {TK_WORD, closure->name.at, "this", 4};
    method->params = self;
    method->arity = 1;
    Parameter *last = self;
    PackItem *items = nullptr;
    PackItem **append = &items;
    int count = 0;
    Token pack_parameter = {};
    for (LambdaParameter *p = closure->params; p;) {
        if (p->expansion) {
            pack_parameter = p->name;
            if (!raw) break;
        }
        Type *type = p->type;
        if (!type) {
            if (!raw) {
                fail("missing generic lambda argument");
                return nullptr;
            }
            type = deduce(raw, p->read_only, p->reference, false);
        }
        bool rvalue = p->rvalue && (p->type || p->read_only || !lvalue(raw));
        if (raw) raw = raw->next;
        if (!type || type->kind == VOID_TYPE ||
            (!p->reference && type->kind == RECORD && !type->size)) {
            fail("expected scalar, reference or complete lambda parameter");
            return nullptr;
        }
        last->next = (Parameter *)arena->alloc(sizeof(Parameter));
        if (!last->next) {
            fail("out of memory");
            return nullptr;
        }
        last = last->next;
        last->type = p->reference ? pointer(type) : type;
        if (!last->type) return nullptr;
        if (method->variadic && last->type->kind == RECORD) {
            fail("variadic functions require scalar named parameters");
            return nullptr;
        }
        last->reference = p->reference;
        last->rvalue = rvalue;
        last->name = p->name;
        if (p->expansion) {
            if (count == 256 || method->arity >= 1024) {
                fail("lambda parameter pack too large");
                return nullptr;
            }
            char digits[16];
            integer_key(count++, digits);
            Token suffix = {TK_WORD, p->name.at, digits, 4};
            PackItem *item = (PackItem *)arena->alloc(sizeof(PackItem));
            if (!item) {
                fail("out of memory");
                return nullptr;
            }
            if (!combine(&item->argument, p->name, suffix)) return nullptr;
            last->name = item->argument;
            item->type = type;
            item->reference = p->reference;
            item->rvalue = rvalue;
            *append = item;
            append = &item->next;
        } else {
            p = p->next;
        }
        last->abi_slot = method->arity++;
    }
    // An empty capture list permits the C++17 function pointer conversion.
    // Use one receiver-free entry for both call forms so function-local
    // statics and the specialization identity remain shared.
    if (closure->captureless) {
        method->params = self->next;
        --method->arity;
        method->is_static = true;
        method->is_const = false;
    }
    method->link_name = linkage_name(arena, method, true);
    if (!method->link_name) {
        fail("cannot name lambda");
        return nullptr;
    }
    if (closure->generic) {
        for (Symbol *s = unit->symbols; s; s = s->next)
            if (s->owner == closure->type && !strcmp(method->link_name, s->link_name)) return s;
    }
    method->next = unit->symbols;
    unit->symbols = method;
    Parser child = {};
    child.state = state;
    child.unit = unit;
    child.aliases = closure->aliases;
    child.active_lambda = closure;
    // In C++17 an unannotated specialization can be constexpr. Keep
    // runtime-only bodies legal and determine eligibility while parsing.
    child.implicit_constexpr = !closure->explicit_constexpr;
    for (Parameter *p = self->next; p; p = p->next) {
        if (p->type->kind != RECORD || literal_record(p->type)) continue;
        if (method->is_constexpr) {
            fail("non-literal constexpr lambda parameter");
            return nullptr;
        }
        child.implicit_constexpr = false;
    }
    if (pack_parameter.length) {
        child.pack_argument = pack_parameter;
        child.pack = items;
        child.pack_size = count;
    } else {
        child.pack_type = closure->pack_type;
        child.pack_argument = closure->pack_argument;
        child.pack = closure->pack;
        child.pack_size = closure->pack_size;
        child.expanding = closure->expanding;
    }
    child.enumerators = closure->enumerators;
    child.names = names;
    child.generics = generics;
    child.template_depth = template_depth + 1;
    child.lexer = closure->cursor;
    child.tok = closure->suffix;
    child.area = closure->area;
    child.imports = closure->imports;
    child.locals = closure->statics;
    child.fn.symbol = method;
    // Replay only after deduction. Prototype bindings have no ABI slots,
    // and an indirect result can shift the receiver and all arguments.
    for (Parameter *p = self->next; p; p = p->next)
        if (!child.signature_parameter(p)) return nullptr;
    if (!child.exception_spec(&method->nonthrowing)) return nullptr;
    if (child.take("->")) {
        method->exact_return = child.exact_placeholder();
        method->infer_return = method->exact_return || child.take("auto");
        if (!method->infer_return) {
            Type *result = child.declaration_type(&method->returns_reference, &method->returns_rvalue);
            if (method->returns_reference) result = child.pointer(result);
            if (!result || result->kind == ARRAY || result->kind == FUNCTION_TYPE) {
                child.fail("invalid lambda return type");
                return nullptr;
            }
            method->type = result;
        }
    }
    if (!child.is("{") || !parameter_slots(method) || !child.definition(method)) {
        if (!state->error.message) child.fail("expected lambda body");
        return nullptr;
    }
    if (!closure->generic) closure->method = method;
    return method;
}

Node *Parser::lambda_call(Closure *closure, Node *object) {
    if (!expect("(", "expected lambda call")) return nullptr;
    Node *raw = nullptr;
    bool expanded = false;
    if (!arguments(&raw, ")", nullptr, nullptr, &expanded)) return nullptr;
    // The argument pattern was checked above. In an unselected template
    // branch an empty expansion must not trigger deduction of the callee.
    if (discarded && expanded && (instantiating || (active_lambda && active_lambda->generic)))
        return node(NUM);
    Symbol *method = lambda_method(closure, raw);
    if (!method) return nullptr;
    if (closure->captureless) return sequence_receiver(object, finish_call(method, nullptr, raw));
    return finish_call(method, object, raw);
}

Closure *Parser::lambda_type(Type *type) {
    if (!type || type->kind != RECORD) return nullptr;
    for (Closure *c = unit->closures; c; c = c->next)
        if (c->type->name == type->name) return c;
    return nullptr;
}

Node *Parser::lambda_pointer(Node *input, Closure *closure, Type *target) {
    if (!closure->captureless) return bad("function pointer requires an empty lambda capture list");
    Node *args = nullptr;
    Node **tail = &args;
    if (closure->generic) {
        if (!target || !target->signature || target->signature->variadic != closure->variadic)
            return bad("generic lambda requires a target function signature");
        // Supply only parameter types and value categories for deduction.
        // There is no call and no evaluation of these placeholders.
        for (Parameter *p = target->signature->params; p; p = p->next) {
            Node *arg = node(VAR);
            if (!arg) return nullptr;
            arg->type = p->reference ? p->type->base : p->type;
            arg->xvalue = !p->reference || p->rvalue;
            *tail = arg;
            tail = &arg->next;
        }
    }
    Symbol *entry = lambda_method(closure, args);
    if (!entry) return nullptr;
    Type *type = pointer(function_type(entry));
    if (!type) return nullptr;
    if (target && !compatible(target, type)) return bad("incompatible lambda function pointer");
    Node *function = node(VAR);
    if (!function) return nullptr;
    function->type = type->base;
    function->symbol = entry;
    Node *address = node(ADDR, function);
    if (!address) return nullptr;
    address->type = type;
    // A bare lambda literal has only an empty, zero-filled object. Preserve
    // any other operand, including a function returning the closure.
    if (input->kind == SEQUENCE && input->left && input->left->kind == BLOCK &&
        input->left->left && input->left->left->kind == ZERO_FILL &&
        !input->left->left->next && input->left->left->left == input->right) return address;
    return sequence_receiver(input, address);
}

Node *Parser::lambda() {
    if (!fn.symbol && !global_expression && !member_receiver)
        return bad("expected lambda in a function or initializer");
    Arena *arena = &unit->persistent;
    Closure *c = (Closure *)arena->alloc(sizeof(Closure));
    Type *type = (Type *)arena->alloc(sizeof(Type));
    char *id = (char *)arena->alloc(12);
    if (!c || !type || !id) return bad("out of memory");
    unsigned serial = ++unit->closure_count;
    int length = 1;
    id[0] = '$';
    do {
        id[length++] = (char)('0' + serial % 10);
        serial /= 10;
    } while (serial);
    c->name = {TK_WORD, tok.at, id, (size_t)length};
    *type = {RECORD, 0, 1, nullptr, &c->name, nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
    c->type = type;
    c->aliases = aliases;
    c->context = member_receiver ? member_receiver->type :
                 active_lambda ? active_lambda->context : fn.symbol ? fn.symbol->owner : nullptr;
    c->parent = active_lambda;
    c->pack_type = pack_type;
    c->pack_argument = pack_argument;
    c->pack = pack;
    // The lambda body is replayed from the original tokens. Preserve its
    // enclosing expansion even when a generic call occurs in another scope.
    c->expanding = expanding;
    c->enumerators = enumerators;
    c->pack_size = pack_size;
    c->next = unit->closures;
    unit->closures = c;
    CaptureInit *initializers = nullptr;
    c->captureless = is("]");
    bool defaults = take("="), by_ref = false;
    if (!defaults && is("&")) {
        Lexer look = lexer;
        Token after;
        if (!next_token(&look, &after, &state->error)) return nullptr;
        if (matches(after, ",") || matches(after, "]")) {
            defaults = by_ref = true;
            next();
        }
    }
    if (!fn.symbol && !member_receiver && defaults) return bad("non-local lambda cannot have a capture default");
    if (!take("]")) {
        if (defaults && !expect(",", "expected ',' after capture default")) return nullptr;
        do {
            bool copy_object = take("*");
            if (copy_object || is("this")) {
                if (!take("this") || (!copy_object && defaults && !by_ref))
                    return bad("invalid this capture in C++17");
                if (!capture_object(c, copy_object)) return nullptr;
                continue;
            }
            bool reference = take("&");
            if (!identifier() || is("this")) return bad("invalid lambda capture");
            Token name = tok;
            next();
            if (is("=") || is("(") || is("{")) {
                bool braces = is("{"), parens = is("(");
                next();
                // Lookup takes place before the new name is in scope.
                Node *value = nullptr;
                if (parens || braces) {
                    if (!arguments(&value, parens ? ")" : "}")) return nullptr;
                    if (!value || value->next) return bad("expected single capture initializer");
                } else value = is("{") ? list_literal() : expr();
                if (!value || !capture(c, name, reference, false, value)) return nullptr;
                CaptureInit *init = (CaptureInit *)temporary.alloc(sizeof(CaptureInit));
                if (!init) return bad("out of memory");
                *init = {type->fields, value, initializers};
                initializers = init;
            } else if (defaults && reference == by_ref) {
                return bad("redundant lambda capture");
            } else if (take("...")) {
                if (!same(name, pack_argument)) return bad("capture expansion requires a parameter pack");
                for (PackItem *item = pack; item; item = item->next)
                    if (!capture(c, item->argument, reference, false)) return nullptr;
            } else if (!capture(c, name, reference, false)) return nullptr;
        } while (take(","));
        if (!expect("]", "expected ']' after lambda captures")) return nullptr;
    }
    bool has_parameters = take("(");
    if (has_parameters) {
        LambdaParameter **tail = &c->params;
        int count = 0;
        if (!take(")")) {
            do {
                if (take("...")) {
                    c->variadic = true;
                    break;
                }
                LambdaParameter *p = (LambdaParameter *)arena->alloc(sizeof(LambdaParameter));
                if (!p || ++count > 1023) return bad("too many lambda parameters");
                if (placeholder(&p->read_only)) c->generic = true;
                else {
                    p->type = stars(base_type());
                    if (!p->type) return nullptr;
                }
                p->rvalue = take("&&");
                p->reference = p->rvalue || take("&");
                p->expansion = !p->type && take("...");
                if (p->type == &void_type && count == 1 && !p->reference && is(")")) break;
                if (p->type && p->type->kind == VOID_TYPE && !is("(")) return bad("invalid void lambda parameter");
                if (p->type && take("(")) {
                    p->type = callback(p->type, &p->name, false, p->reference, p->rvalue);
                    if (!p->type || p->type->kind != POINTER) return bad("expected lambda callback parameter");
                    p->reference = p->rvalue = false;
                } else if (identifier()) {
                    p->name = tok;
                    next();
                } else if (!is(",") && !is(")") && !is("...")) return bad("invalid lambda parameter");
                else if (p->expansion) p->name = {TK_WORD, tok.at, "$unused", 7};
                if (p->name.length) {
                    for (Field *f = type->fields; f; f = f->next)
                        if (same(f->name, p->name)) return bad("lambda parameter shadows capture");
                    for (LambdaParameter *prior = c->params; prior; prior = prior->next)
                        if (same(prior->name, p->name)) return bad("duplicate lambda parameter");
                }
                if (p->expansion && !is(")")) return bad("expected trailing lambda parameter pack");
                *tail = p;
                tail = &p->next;
                if (take("...")) {
                    c->variadic = true;
                    break;
                }
            } while (take(","));
            if (!close()) return nullptr;
        }
        while (is("mutable") || is("constexpr")) {
            bool *flag = is("mutable") ? &c->mutable_body : &c->explicit_constexpr;
            if (*flag) return bad("duplicate lambda specifier");
            *flag = true;
            next();
        }
    }
    c->area = area;
    c->imports = imports;
    c->suffix = tok;
    c->cursor = lexer;
    if (has_parameters && (!skip_exception_spec() || !skip_trailing_result())) return nullptr;
    if (!expect("{", "expected lambda body")) return nullptr;
    int braces = 1;
    bool member_name = false;
    while (braces) {
        if (tok.kind == TK_END || state->error.message) return bad("unterminated lambda body");
        if (is("{")) ++braces;
        if (is("}")) --braces;
        if (defaults && !member_name && identifier()) {
            if (is("this")) {
                if (!c->object && !capture_object(c, false)) return nullptr;
            } else if (same(tok, pack_argument)) {
                for (PackItem *item = pack; item; item = item->next)
                    if (!capture(c, item->argument, by_ref, true)) return nullptr;
            } else if (!capture(c, tok, by_ref, true)) return nullptr;
        }
        member_name = is(".") || is("->") || is("::");
        next();
    }
    // Fields and explicit initializers were prepended during discovery.
    // Choose capture order for construction and reverse it for destruction.
    Field *fields = nullptr;
    while (type->fields) {
        Field *f = type->fields;
        type->fields = f->next;
        f->next = fields;
        fields = f;
    }
    type->fields = fields;
    CaptureInit *ordered = nullptr;
    while (initializers) {
        CaptureInit *init = initializers;
        initializers = init->next;
        init->next = ordered;
        ordered = init;
    }
    initializers = ordered;
    type->size = type->size ? align_to(type->size, type->align) : 1;
    // A generic lambda may be instantiated after the enclosing frame's
    // parser arena has gone away. Retain only unshadowed static bindings.
    for (Local *l = locals; l; l = l->next) {
        if (!l->linkage || l->linkage->arity >= 0) continue;
        Local *visible = locals;
        while (visible != l && !same(visible->name, l->name)) visible = visible->next;
        if (visible != l) continue;
        Field *field = type->fields;
        while (field && !same(field->name, l->name)) field = field->next;
        if (field) continue;
        Local *copy = (Local *)arena->alloc(sizeof(Local));
        if (!copy) return bad("out of memory");
        *copy = *l;
        copy->scope = -1;
        copy->next = c->statics;
        c->statics = copy;
    }
    if (!c->generic && !lambda_method(c, nullptr)) return nullptr;
    Node *object = hidden(type);
    Node *setup = node(BLOCK);
    if (!object || !setup) return nullptr;
    if (c->captureless && is("(")) return lambda_call(c, object);
    setup->closure_slot = object->value;
    Node **tail = &setup->left;
    *tail = node(ZERO_FILL, object);
    if (!*tail) return nullptr;
    tail = &(*tail)->next;
    for (Field *f = type->fields; f; f = f->next) {
        Local *l = locals;
        while (l && !same(l->name, f->name)) l = l->next;
        Node *value = nullptr;
        if (f == c->object) {
            value = lexical_object();
            if (!value) return nullptr;
        } else if (initializers && initializers->field == f) {
            value = initializers->value;
            initializers = initializers->next;
        } else if (l) {
            value = node(VAR);
            if (!value) return nullptr;
            value->type = l->type;
            value->value = l->slot;
            value->constant_value = l->constant_value;
            value->constant_object = l->constant_object;
            if (l->reference) {
                value = node(DEREF, value);
                if (!value) return nullptr;
                value->type = l->type->base;
                value->bits = l->bits;
            }
        } else {
            value = member(receiver(), f->name, false);
            if (!value) return nullptr;
        }
        if (f->reference) {
            if (value->bits) return bad("cannot capture a bit-field by reference");
            value = node(ADDR, value);
            if (!value) return nullptr;
            value->type = f->type;
        }
        if (f->type->kind == ARRAY)
            *tail = copy_part(direct_base(object, f), value, false, false, 0);
        else *tail = init_value(f->type, object->value, nullptr, f->offset, value);
        if (!*tail) return nullptr;
        tail = &(*tail)->next;
    }
    Node *result = is("(") ? lambda_call(c, object) : object;
    if (!result) return nullptr;
    if (result->kind == SEQUENCE && result->result_slot) {
        // Keep the returned object's destination independent of the closure.
        Node *evaluate = object_expression(object, setup, result->right);
        if (!evaluate) return nullptr;
        setup->next = result->left;
        result->left->next = evaluate->third;
        result->left = node(BLOCK, setup);
        return result->left ? result : nullptr;
    }
    return object_expression(object, setup, result);
}

Node *Parser::object_expression(Node *object, Node *setup, Node *result) {
    Node *sequence = node(SEQUENCE, setup, result);
    if (!sequence) return nullptr;
    sequence->type = result->type;
    if (result == object) sequence->result_slot = object->value;
    Node *before = cleanups;
    if (!schedule(object, 0)) return nullptr;
    sequence->third = cleanup(before);
    cleanups = before;
    return sequence;
}

// Inspect every potentially evaluated operand, even a short-circuited one.
static bool can_throw(Node *n) {
    for (; n; n = n->next) {
        if (n->kind == RAISE || (n->kind == CALL && !n->symbol->nonthrowing)) return true;
        if (can_throw(n->left) || can_throw(n->right) ||
            can_throw(n->third) || can_throw(n->fourth)) return true;
    }
    return false;
}

// A dependent exception specification on a parameter is part of the
// immediate substitution context. Preserve its tokens until T is known.
bool Parser::save_condition(ExceptionPattern *condition) {
    Lexer start = lexer;
    Token first = tok;
    Generic *g = condition->model;
    next();
    if (take("(")) {
        Token key = {TK_WORD, first.at, "$noex", 5};
        int depth = 1;
        bool dependent = false;
        while (depth) {
            if (tok.kind == TK_END || state->error.message || is(";")) return fail("unterminated noexcept");
            Token part = tok;
            if (same(tok, g->parameter)) part = {TK_WORD, tok.at, "$T", 2};
            else if (same(tok, g->second)) part = {TK_WORD, tok.at, "$U", 2};
            if (part.text != tok.text) dependent = true;
            if (is("(")) ++depth;
            if (is(")")) --depth;
            if (!combine(&key, key, part)) return false;
            next();
        }
        if (dependent) {
            condition->deferred = (ResultPattern *)unit->persistent.alloc(sizeof(ResultPattern));
            if (!condition->deferred) return fail("out of memory");
            *condition->deferred = {first, key, start, lexer.offset};
            return true;
        }
    }
    lexer = start;
    tok = first;
    return true;
}

bool Parser::callback_condition(Generic *g, FunctionBinding *args, ResultPattern *condition, bool *nonthrowing) {
    Parser child = {};
    if (!prepare_function(child, g, args)) return false;
    child.class_scope = g->owner;
    child.tok = condition->first;
    child.lexer = condition->cursor;
    return child.exception_spec(nonthrowing) && child.lexer.offset == condition->end;
}

// Templates and generic lambdas retain their original suffix tokens.
bool Parser::skip_exception_spec() {
    if (take("throw")) return expect("(", "expected throw()") && close();
    if (!take("noexcept") || !take("(")) return true;
    int parentheses = 1;
    while (parentheses) {
        if (tok.kind == TK_END || state->error.message) return fail("unterminated noexcept");
        if (is("(")) ++parentheses;
        if (is(")")) --parentheses;
        next();
    }
    return true;
}

bool Parser::skip_trailing_result() {
    if (!take("->")) return true;
    int parens = 0;
    while (parens || (!is("{") && !is("try"))) {
        if (tok.kind == TK_END || state->error.message || is(";") || is("}"))
            return fail("unterminated trailing result");
        if (is("(")) ++parens;
        if (is(")") && --parens < 0) return fail("unexpected ')'");
        next();
    }
    return true;
}

bool Parser::exception_spec(bool *nonthrowing) {
    if (take("throw")) {
        *nonthrowing = true;
        return expect("(", "expected throw()") && close();
    }
    if (!take("noexcept")) return true;
    *nonthrowing = true;
    if (!take("(")) return true;
    int64_t result;
    Node *condition = expr(0);
    if (!condition || condition->type->kind >= FLOAT_TYPE ||
        !evaluate(condition, &result) || (result != 0 && result != 1))
        return fail("expected constant boolean noexcept condition");
    *nonthrowing = result != 0;
    return close();
}

static bool list_integer(Type *target, Node *value) {
    Type *src = representation(value->type);
    Type *dst = representation(target);
    if (dst->kind >= VOID_TYPE || src->kind >= VOID_TYPE) return false;
    if (floating(src) || floating(dst)) {
        if (!floating(dst)) return false;
        if (floating(src) && src->size <= dst->size) return true;
        int64_t raw, rounded, restored;
        if (!evaluate(value, &raw) || !real_cast(src, dst, raw, &rounded)) return false;
        return floating(src) || (real_cast(dst, src, rounded, &restored) && raw == restored);
    }
    bool u = unsigned_integer(src) || src->kind == UCHAR_TYPE || src->kind == USHORT_TYPE;
    bool v = unsigned_integer(dst) || dst->kind == UCHAR_TYPE || dst->kind == USHORT_TYPE;
    if (src->kind == BOOL_TYPE) return true;
    if (value->bits && !value->mixed_bits && dst->kind != BOOL_TYPE && (u || !v) &&
        value->bits->bit_width + (u && !v) <= 8 * dst->size) return true;
    if (dst->kind != BOOL_TYPE && (u == v ? dst->size >= src->size : u && dst->size > src->size))
        return true;
    int64_t n;
    return evaluate(value, &n) && !(n < 0 && u != v) && narrowed(dst, n) == n;
}

// C++17 [dcl.init.list] permits a single non-narrowing integer in
// direct-list-initialization of a fixed enum. Check the source identity
// before looking at the representation. A different scoped enum has no
// implicit conversion to the underlying integer (CWG 2374).
Node *Parser::enum_input(Type *type, Node *value) {
    if (!value) return nullptr;
    if (!accepts(type, value) &&
        (type->enum_promotion || value->type->kind >= FLOAT_TYPE || !list_integer(type->base, value)))
        return bad("invalid or narrowing direct enum initializer");
    Node *cast = node(CONVERT, value);
    if (cast) cast->type = type;
    return cast;
}

Node *Parser::declared_value(Type *type, int slot, Symbol *global) {
    bool copy = take("=");
    if (!copy && (enum_type(type) || type->kind == BOOL_TYPE) && is("{"))
        return init_value(type, slot, global, 0, functional(type));
    return initializer(type, slot, global, 0, 0);
}

// Find the next declarator without binding names. A less-than comparison
// must not consume its following comma as a template argument separator.
bool Parser::defer_member(PendingDefault *entry, Field *field) {
    *entry = {lexer, tok, 0, field, nullptr, false};
    field->has_default = true;
    take("=");
    bool list = is("{");
    int nesting = 0, angles = 0;
    bool model = false;
    do {
        if (tok.kind == TK_END || (!nesting && (is(";") || (!angles && is(",")) || is("}"))))
            return fail("missing or unterminated default member initializer");
        if (is("(") || is("[") || is("{")) ++nesting;
        else if (is(")") || is("]") || is("}")) {
            if (--nesting < 0) return fail("unbalanced default member initializer");
        } else if (!nesting) {
            if (is("<") && model) ++angles;
            else if (angles && (is(">") || is(">>"))) angles -= is(">>") && angles > 1 ? 2 : 1;
        }
        model = !nesting && tok.kind == TK_WORD &&
                (generic(tok) || generic(tok, true) || member_template(class_scope, tok));
        next();
        if (list && !nesting) break;
    } while (nesting || angles || (!is(",") && !is(";")));
    entry->end = lexer.offset;
    return true;
}

// Aggregate initialization normally addresses stack slots by offset.
// Reuse that walk, but bind all offsets to the final member. In particular
// a self-pointer or reference must never point into a scratch copy.
Node *Parser::subobject_initializer(Node *dest) {
    if (!dest) return nullptr;
    Type *type = dest->type;
    bool copy = take("=");
    if (initializer_list_type(type)) return bad("unsupported initializer_list data member backing storage");
    if (type->kind == RECORD && (special(type, true) || constructor_template(type)))
        return construct(special(type, true), dest, copy);
    Node *slot = hidden(type);
    if (!slot) return nullptr;
    Node *action = initializer(type, slot->value, nullptr, 0, 0);
    if (!action) return nullptr;
    Node *init = node(INITIALIZE_INTO, action, dest);
    if (init) init->result_slot = slot->value;
    return init;
}

// A reference member must not extend the lifetime of a temporary from
// either a default member initializer or a constructor initializer.
Node *Parser::member_reference(Field *field, Node *value) {
    if (value && (lvalue(value) || value->xvalue) && !temporary_owner(value)) {
        Node *address = reference_address(field->type, value, field->rvalue);
        if (address && address->kind == ADDR) return address;
    }
    return bad("reference member requires a compatible glvalue");
}

// Keep constants as target bits and references as fields. Other defaults
// are replayed with the actual receiver at initialization.
bool Parser::member_default(Field *field) {
    Type *type = field->type;
    bool aggregate = type->kind == ARRAY || type->kind == RECORD;
    bool braces = false, direct = false;
    if (!aggregate) {
        direct = !take("=");
        braces = take("{");
    }
    if (!braces || !is("}")) {
        Lexer cursor = lexer;
        Token first = tok;
        int frame = fn.frame;
        Node *outer = member_receiver, *stop = cleanups;
        member_receiver = node(VAR);
        if (!member_receiver) return false;
        member_receiver->type = class_scope;
        Node *self = member_receiver;
        bool callback_field = type->kind == POINTER && type->signature && !field->reference;
        Node *value = aggregate ? subobject_initializer(direct_base(self, field)) :
                      callback_field ? scalar(expr(1, type), type) : expr();
        if (braces && direct && enum_type(type)) value = enum_input(type, value);
        if (braces && direct && type->kind == BOOL_TYPE && value && value->type->kind == NULLPTR_TYPE)
            value = scalar(value, type, true);
        if (field->reference) value = member_reference(field, value);
        member_receiver = outer;
        cleanups = stop;
        fn.frame = frame;
        if (!value || (!aggregate && !accepts(type, value)) ||
            (braces && type->kind < VOID_TYPE && !list_integer(type, value)))
            return fail("invalid default member initializer");
        // A direct field can still use a static relocation. More general
        // glvalues are evaluated once at construction, like scalar calls.
        if (field->reference && value->left->kind == MEMBER && value->left->left == self) {
            for (Field *f = class_scope->fields; f; f = f->next)
                if (f->name.length && !f->reference && f->offset == value->left->value &&
                    same_type(f->type, value->left->type)) field->referent = f;
        }
        if (field->referent) {
            field->initial = 0;
        } else if (aggregate || field->reference || !evaluate(convert(type, value), &field->initial) ||
                   (type->kind == POINTER && field->initial)) {
            field->initializer = save_context(cursor, first, lexer.offset);
            if (!field->initializer) return false;
            // A literal has a single entry and a single set of local statics.
            // Keep calls and other side effects on the per-object replay path.
            if (callback_field && value->kind == ADDR && value->left->kind == VAR &&
                value->left->symbol && value->left->symbol->arity >= 0)
                field->initializer->callback = value->left->symbol;
        } else field->initial = narrowed(type, field->initial);
    } else if (field->reference) return fail("empty reference member initializer");
    else if (type->kind == MEMBER_POINTER && !method_pointer(type)) field->initial = -1;
    field->has_default = true;
    if (!braces) return true;
    take(",");
    return expect("}", "expected end of member initializer");
}

Node *Parser::functional(Type *type) {
    if (!type) return nullptr;
    if (type->kind == RECORD) return temporary_record(type);
    if (type->kind == ARRAY) return bad("invalid array conversion");
    bool list = take("{");
    if (!list && !expect("(", "expected functional conversion")) return nullptr;
    const char *end = list ? "}" : ")";
    if (take(end)) {
        if (type->kind == MEMBER_POINTER) return null_member(type);
        Node *zero = node(NUM);
        if (zero) zero->type = type;
        return zero;
    }
    Node *input = scalar(expr(1, type), type, true);
    if (!input) return nullptr;
    if (list) take(",");
    if (!expect(end, "expected one conversion operand")) return nullptr;
    if (list && enum_type(type)) return enum_input(type, input);
    if (type->kind != VOID_TYPE) {
        if (list && type->kind < VOID_TYPE && !list_integer(type, input))
            return bad("narrowing list conversion");
        if (!accepts(type, input) && !(type->kind < VOID_TYPE && input->type->kind < VOID_TYPE &&
              (enum_type(type) || (!list && input->type->kind == SCOPED_ENUM))) &&
            !(type->kind == BOOL_TYPE && !list && pointer_like(input->type)))
            return bad("invalid functional conversion");
    }
    if (method_pointer(type)) input = convert(type, input);
    if (!input) return nullptr;
    Node *cast = node(CONVERT, input);
    if (cast) cast->type = type;
    return cast;
}

// Reference casts use the same qualification checks as casting the address.
// Only const_cast may discard const, and it must preserve the underlying type.
static bool cast_pointee(Type *to, Type *from, bool change_const) {
    while (to && from) {
        if (to->signature || from->signature) return false;
        if (!change_const && !retains_cv(to, from)) return false;
        if (to->kind != POINTER || from->kind != POINTER)
            return !change_const || same_unqualified_type(to, from);
        if (!change_const && !to->read_only && !same_cv(to->base, from->base))
            return false;
        to = to->base;
        from = from->base;
    }
    return false;
}

Node *Parser::type_information() {
    Token key = {TK_WORD, tok.at, "std$type_info", 13};
    Type *info = record(key);
    if (!info || info->size != 24) return bad("typeid requires <typeinfo>");
    info = qualified_type(info, true);
    if (!info || !expect("(", "expected '(' after typeid")) return nullptr;
    Type *type = nullptr;
    if (starts_type() && !type_expression()) {
        bool ref = false, rv = false;
        type = type_identity(&ref, &rv);
        if (!type || !close()) return nullptr;
    } else {
        int frame = fn.frame;
        Node *stop = cleanups;
        bool saved = unevaluated;
        unevaluated = true;
        Node *operand = expr(0);
        unevaluated = saved;
        if (!operand || !close()) return nullptr;
        type = operand->function_designator ? operand->type->base : operand->type;
        if (polymorphic(type) && (lvalue(operand) || operand->xvalue)) {
            Node *address = node(ADDR, operand);
            if (!address || !(address->type = pointer(type))) return nullptr;
            Node *call_node = runtime_call("__tcpp_typeid", address);
            if (!call_node || !(call_node->type = pointer(info))) return nullptr;
            Node *value = node(DEREF, call_node);
            if (value) value->type = info;
            return postfix(value);
        }
        fn.frame = frame;
        cleanups = stop;
    }
    if (type->kind == RECORD && !type->size) return bad("typeid requires a complete class");
    Symbol *desc = type_descriptor(type);
    Node *result = node(VAR);
    if (!desc || !result) return nullptr;
    result->symbol = desc;
    result->type = info;
    return postfix(result);
}

Node *Parser::dynamic_pointer() {
    bool ref = false, rv = false;
    if (!expect("<", "expected '<' after dynamic_cast")) return nullptr;
    Type *to = declaration_type(&ref, &rv);
    if (!to || !expect(">", "expected '>'") || !expect("(", "expected '('")) return nullptr;
    Node *value = expr(0);
    if (!value || !close()) return nullptr;
    if (ref) {
        if (to->kind != RECORD || value->type->kind != RECORD ||
            (!lvalue(value) && !(rv && value->xvalue)))
            return bad("dynamic_cast reference requires a class glvalue");
        value = node(ADDR, value);
        if (!value || !(value->type = pointer(value->left->type)) || !(to = pointer(to))) return nullptr;
    }
    if (to->kind != POINTER || !pointer_like(value->type))
        return bad("dynamic_cast requires class pointers or references");
    Type *from = value->type->base, *target = to->base;
    if (from->kind != RECORD || !from->size ||
        (target->kind != VOID_TYPE && (target->kind != RECORD || !target->size)) ||
        !retains_cv(target, from)) return bad("invalid dynamic_cast object types");
    to = qualified_type(to, false);
    if (!to) return nullptr;
    int up = base_offset(from, target);
    if (up == -2) return bad("ambiguous dynamic_cast base");
    Node *result = nullptr;
    if (up >= 0) {
        if (!check_base(from, target)) return nullptr;
        result = pointer_adjust(to, value, up);
    } else {
        if (!polymorphic(from)) return bad("dynamic_cast requires a polymorphic source");
        Node *key = target->kind == VOID_TYPE ? node(NUM) : descriptor_address(target);
        Node *source = descriptor_address(from);
        if (!key || !source) return nullptr;
        result = runtime_call("__tcpp_dynamic", value, key, source);
        if (result && ref) result = runtime_call("__tcpp_checked_ref", result);
        if (result) result->type = to;
    }
    if (!result) return nullptr;
    if (ref) {
        result = node(DEREF, result);
        if (!result) return nullptr;
        result->type = target;
        result->xvalue = rv;
    }
    return postfix(result);
}

Node *Parser::pointer_cast(bool change_const) {
    next();
    bool ref = false, rv = false;
    if (!expect("<", "expected '<' after cast name")) return nullptr;
    Type *to = declaration_type(&ref, &rv);
    if (!to || !expect(">", "expected '>'") || !expect("(", "expected '('")) return nullptr;
    Node *value = expr(0);
    if (!value || !close()) return nullptr;
    Type *from = value->type;
    if (to->signature || from->signature) return bad("unsupported function pointer cast");
    if (ref) {
        if (value->bits || (!lvalue(value) && !(rv && (value->xvalue || from->kind == RECORD))) ||
            !cast_pointee(to, from, change_const))
            return bad("invalid reference cast");
        Node *address = node(ADDR, value);
        if (!address || !(address->type = pointer(to))) return nullptr;
        Node *result = node(DEREF, address);
        if (!result) return nullptr;
        result->type = to;
        result->xvalue = rv;
        return postfix(result);
    }
    bool valid = false;
    if (to->kind == POINTER && pointer_like(from))
        valid = cast_pointee(to->base, from->base, change_const);
    else if (!change_const && to->kind == POINTER)
        valid = from->kind < FLOAT_TYPE || from->kind == SCOPED_ENUM;
    else if (!change_const && to->kind < UNSCOPED_ENUM)
        valid = (pointer_like(from) || from->kind == NULLPTR_TYPE) ? to->size == 8 : to->kind == from->kind;
    if (!valid) return bad(change_const ? "invalid const_cast" : "invalid reinterpret_cast");
    Node *result = node(change_const ? CONVERT : REINTERPRET, value);
    if (!result || !(result->type = qualified_type(to, false))) return nullptr;
    return postfix(result);
}

static const Operator *operator_token(Token token) {
    for (size_t i = 0; i < sizeof(operators) / sizeof(*operators); ++i)
        if (matches(token, operators[i].text)) return &operators[i];
    return nullptr;
}

// Preserve the method identity until emission. A virtual member uses its
// slot even for a pure virtual declaration that has no code address.
Node *Parser::method_value(Type *type, Symbol *method, Node *source) {
    Node *slot = hidden(type);
    Node *value = node(METHOD_VALUE, source);
    if (!slot || !value) return nullptr;
    value->type = type;
    value->symbol = method;
    value->result_slot = slot->value;
    return value;
}

// Itanium data member pointers are signed byte offsets. Offset zero
// designates the first field, while the null representation is -1.
Node *Parser::null_member(Type *type, Node *source) {
    if (method_pointer(type))
        return method_value(type, nullptr, source && source->kind != NUM ? source : nullptr);
    // A call returning nullptr_t still has to run, even though the final
    // offset is known. Only replace a literal with an immediate.
    if (source && source->kind != NUM) {
        Node *cast = node(CONVERT, source);
        if (cast) cast->type = type;
        return cast;
    }
    Node *value = node(NUM);
    if (value) {
        value->type = type;
        value->value = -1;
    }
    return value;
}

Node *Parser::method_address(Type *qualifier, Symbol *method, MemberUsing *entry) {
    if (method->is_static || method->arity < 1 || method->constructor || method->destructor ||
        method->deleted || (entry && entry->overload))
        return bad("expected an unambiguous non-static member function");
    if (!accessible(entry ? entry->owner : method->owner, entry ? entry->access : method->access, qualifier)) return nullptr;
    if (method->infer_return && !method->return_known) return bad("address before return type deduction");
    if (!unevaluated && !discarded) {
        method->body_requested = true;
        if (method->deferred_body && !instantiate_member(method)) return nullptr;
    }
    // An implicit object participates in the ABI, never in the type's
    // explicit parameter list. Leave the method declaration untouched.
    Symbol *sig = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
    if (!sig) return bad("out of memory");
    *sig = *method;
    sig->params = method->params->next;
    --sig->arity;
    Type *type = member_pointer(method->owner, function_type(sig));
    return type ? method_value(type, method) : nullptr;
}

// Taking an address selects a signature without binding a receiver.
// Only the winning specialization needs a concrete function symbol.
Node *Parser::conversion_address(Type *owner, Type *expected) {
    bool ref = false, rv = false;
    Type *target = conversion_target(nullptr, &ref, &rv, true);
    if (!target) return nullptr;
    Node object = {};
    object.kind = VAR;
    object.type = owner;
    ConversionChoice choice = {};
    if (!conversion_method(&object, ref ? target->base : target, true, &choice, ref, rv, true, true, expected))
        return bad("no matching conversion function address");
    if (choice.ambiguous) return bad("ambiguous conversion function address");
    Symbol *method = choice.source ? materialize_function(choice.source, choice.binding) : choice.method;
    if (!method || !check_base(owner, method->owner, owner)) return nullptr;
    if (method_pointer(expected) && !matches_instance(expected->base, method, true))
        return bad("incompatible conversion function address");
    return method_address(owner, method, nullptr);
}

Node *Parser::member_address(Type *owner, Token name, Type *expected) {
    Type *qualifier = owner;
    owner = member_owner(owner, name);
    if (!owner) return bad("expected non-static data member");
    if (!check_base(qualifier, owner, qualifier)) return nullptr;
    MemberUsing *entry = introduced(owner, name);
    Symbol *method = entry ? entry->functions : lookup(name, owner);
    if (method) {
        if (method->overload) {
            if (!method_pointer(expected)) return bad("ambiguous member function address");
            Symbol *match = nullptr;
            for (Symbol *s = method; s; s = s->overload) {
                if (s->is_static || !matches_instance(expected->base, s, true)) continue;
                if (match) return bad("ambiguous member function address");
                match = s;
            }
            if (!match) return bad("no matching member function address");
            method = match;
        }
        return method_address(qualifier, method, entry);
    }
    Field *fields = entry ? entry->field : owner->fields;
    for (Field *f = fields; f; f = f->next) {
        Field *selected = variant_named(f, name);
        if (!selected && !same(f->name, name)) continue;
        if ((selected ? selected : f)->bit_width) return bad("cannot form a pointer to a bit-field");
        if (f->reference || !accessible(owner, entry ? entry->access : f->access, qualifier))
            return bad("cannot take address of reference or private member");
        Node *value = node(NUM);
        if (!value || !(value->type = member_pointer(entry ? entry->declaring : owner, selected ? selected->type : f->type))) return nullptr;
        value->value = f->offset;
        return value;
    }
    return bad("expected non-static data member");
}

Node *Parser::member_access(Node *object, Node *offset, bool arrow) {
    if (offset->type->kind != MEMBER_POINTER) return bad("expected pointer to member");
    if (arrow) {
        if (!pointer_like(object->type)) return bad("expected pointer to class");
        object = node(DEREF, object);
        if (!object) return nullptr;
        object->type = object->left->type->base;
    }
    if (object->type->kind != RECORD) return bad("expected class object");
    object = base_object(object, offset->type->member_of);
    if (!object) return nullptr;
    Type *field = offset->type->base;
    if (method_pointer(offset->type)) {
        Lexer look = lexer;
        Token after = tok;
        while (matches(after, ")"))
            if (!next_token(&look, &after, &state->error)) return nullptr;
        if (!is(")") || !matches(after, "(")) return bad("bound member function requires a call");
        if (!accepts_object(field->signature, object))
            return bad("member function cannot bind to this object");
        Node *target = node(METHOD_TARGET, object, offset);
        if (target) target->type = field;
        return target;
    }
    field = cv_type(field, field->read_only || object->type->read_only,
                    field->is_volatile || object->type->is_volatile);
    if (!field) return nullptr;
    // Form a byte address after adjusting the receiver to its base.
    Node *address = node(ADDR, object);
    if (!address || !(address->type = pointer(&char_type))) return nullptr;
    Node *sum = node(ADD, address, offset);
    if (!sum || !(sum->type = pointer(field))) return nullptr;
    Node *result = node(DEREF, sum);
    if (result) {
        result->type = field;
        result->xvalue = !lvalue(object);
    }
    return result;
}

// Build a private ABI parameter list. Adding this can push an entire
// two-word parameter onto the stack, and a hidden result comes before this.
Node *Parser::method_call(Node *target) {
    Symbol *signature = target->type->signature;
    Node *raw = nullptr;
    if (!expect("(", "expected member call") || !arguments(&raw, ")", nullptr, signature->params))
        return nullptr;
    Symbol *call = (Symbol *)temporary.alloc(sizeof(Symbol));
    Parameter *receiver = (Parameter *)temporary.alloc(sizeof(Parameter));
    if (!call || !receiver) return bad("out of memory");
    *call = *signature;
    ++call->arity;
    call->params = receiver;
    receiver->type = pointer(target->left->type);
    if (!receiver->type) return nullptr;
    Parameter *tail = receiver;
    for (Parameter *p = signature->params; p; p = p->next) {
        tail->next = (Parameter *)temporary.alloc(sizeof(Parameter));
        if (!tail->next) return bad("out of memory");
        tail = tail->next;
        *tail = *p;
    }
    if (!parameter_slots(call)) return nullptr;
    Node *self = hidden(receiver->type);
    if (!self) return nullptr;
    target->result_slot = self->value;
    Node *owner = temporary_owner(target->left);
    if (owner) self->after_call = owner->third;
    self->next = raw;
    return finish_call(call, nullptr, self, false, false, true, nullptr, target);
}

Node *Parser::apply_operator(const Operator *op, Node *lhs, Node *rhs) {
    if (operator_type(lhs->type) || operator_type(rhs->type)) {
        Node *result = operator_call(operator_code(op->text), lhs, rhs, op->precedence == 1);
        if (result || state->error.message) return result;
    }
    if (op->kind == MEMBER) return member_access(lhs, rhs, op->text[0] == '-');
    if (op->kind == SEQUENCE) return sequence_before(lhs, rhs);
    if (op->precedence != 1 || op->kind == ASSIGN) return binary(op->kind, lhs, rhs);
    if (!writable(lhs) || lhs->type->kind == RECORD) return bad("assignment requires a variable");
    Node *operation = binary(op->kind, lhs, rhs);
    Node *original = operation ? operation->left : nullptr;
    while (original && original != lhs && original->kind == CONVERT) original = original->left;
    if (!operation || !accepts(lhs->type, operation) || original != lhs)
        return bad("invalid compound assignment");
    Node *n = node(COMPOUND, lhs, operation->right);
    if (n) {
        n->type = lhs->type;
        n->calculation_type = operation->type;
        n->value = op->kind;
    }
    return n;
}

// Locate only the ellipsis at this parenthesis level. Reparse the pattern
// as a cast-expression for each binding, then build the ordinary operator
// tree in the requested direction. The initializer is parsed exactly once.
Node *Parser::fold(bool *found) {
    Lexer look = lexer, right = {};
    Token previous = tok, part = {}, left_op = {}, right_op = {};
    bool before = false, after = false, query = false;
    int nesting = 0;
    while (next_token(&look, &part, &state->error)) {
        if (part.kind == TK_END || (!nesting && matches(part, ";"))) return bad("unterminated expression");
        if (!nesting && matches(part, ")")) break;
        if (matches(part, "...") && matches(previous, "sizeof")) {
            query = true;
        } else if (!nesting && matches(part, "...")) {
            if (*found) return bad("multiple fold operators");
            *found = true;
            if (!matches(previous, "(")) left_op = previous;
            if (!next_token(&look, &part, &state->error)) return nullptr;
            if (matches(part, ")")) break;
            right_op = part;
            right = look;
        } else if (pack_name(part) && !query) {
            if (*found) after = true;
            else before = true;
        }
        if (matches(part, "(") || matches(part, "[") || matches(part, "{")) ++nesting;
        if (matches(part, ")") || matches(part, "]") || matches(part, "}")) {
            if (--nesting < 0) return bad("unbalanced fold expression");
            query = false;
        }
        previous = part;
    }
    if (!*found || state->error.message) return nullptr;
    if (before == after) return bad("fold requires one unexpanded parameter pack");
    if (left_op.length && right_op.length && !same(left_op, right_op))
        return bad("mismatched fold operators");
    const Operator *op = operator_token(left_op.length ? left_op : right_op);
    if (!op || op->kind == CHOOSE) return bad("invalid fold operator");
    Lexer left = lexer;
    Node **values = (Node **)temporary.alloc(sizeof(Node *) * (pack_size + 1));
    if (!values) return bad("out of memory");
    int size = 0;
    for (int side = 0; side < 2; ++side) {
        if (side ? !right_op.length : !left_op.length) continue;
        bool pattern = side ? after : before;
        PackItem *item = pattern ? pack : nullptr;
        if (pattern && !item) continue;
        do {
            lexer = side ? right : left;
            expanding = item;
            next();
            Node *value = expr(14);
            expanding = nullptr;
            if (!value || tok.text != (side ? part.text : left_op.text))
                return bad("expected cast-expression in fold");
            values[size++] = value;
            if (item) item = item->next;
        } while (item);
    }
    lexer = look;
    next();
    if (!size) {
        if (op->kind != LAND && op->kind != LOR && op->kind != SEQUENCE)
            return bad("empty unary fold has no identity");
        Node *identity = node(NUM);
        if (identity) {
            identity->type = op->kind == SEQUENCE ? &void_type : &bool_type;
            identity->value = op->kind == LAND;
        }
        return identity;
    }
    Node *result = values[before ? size - 1 : 0];
    for (int i = 1; result && i < size; ++i)
        result = before ? apply_operator(op, values[size - 1 - i], result) :
                          apply_operator(op, result, values[i]);
    if (result) result->declared_type = nullptr;
    return result;
}

Node *Parser::va_operand() {
    Node *ap = expr();
    if (!ap || !unit->va_list_type || !pointer_like(ap->type) ||
        !same_type(ap->type->base, unit->va_list_type->base))
        return bad("expected a writable va_list");
    return ap;
}

Node *Parser::va_builtin() {
    Token op = tok;
    next();
    if (!expect("(", "expected '(' after variadic builtin")) return nullptr;
    Node *ap = va_operand();
    if (!ap) return nullptr;
    if (!matches(op, "__builtin_va_end")) {
        if (!expect(",", "expected second variadic builtin operand")) return nullptr;
        if (matches(op, "__builtin_va_start")) {
            if (!fn.symbol || !fn.symbol->variadic)
                return bad("va_start requires a variadic function");
            Parameter *last = fn.symbol->params;
            while (last && last->next) last = last->next;
            Node *named = expr();
            if (!last || !named || named->kind != VAR || named->symbol ||
                named->value != last->local_slot || last->reference)
                return bad("va_start requires the last named parameter");
            if (!close()) return nullptr;
            Node *n = node(VA_START, ap);
            if (n) {
                n->type = &void_type;
                n->symbol = fn.symbol;
                n->value = fn.save_area;
            }
            return n;
        }
        if (matches(op, "__builtin_va_arg")) {
            bool ref = false;
            Type *type = declaration_type(&ref);
            if (!type || !close()) return nullptr;
            if (ref || !(type->kind == POINTER || type->kind == SCOPED_ENUM ||
                type->kind == DOUBLE_TYPE || (type->kind < UNSCOPED_ENUM && type->size >= 4)))
                return bad("va_arg requires a supported type after default argument promotions");
            Node *value = node(VA_ARG, ap);
            if (value) value->type = type;
            return value;
        }
        // Copy the cursor, not the backing storage. Normal record assignment
        // evaluates each address once, including forwarded array parameters.
        Node *source = va_operand();
        if (!source) return nullptr;
        Node *from = node(DEREF, source);
        Node *to = node(DEREF, ap);
        if (!from || !to) return nullptr;
        from->type = to->type = unit->va_list_type->base;
        ap = node(ASSIGN, to, from);
        if (!ap) return nullptr;
        ap->type = from->type;
    }
    if (!close()) return nullptr;
    // SysV va_end has no storage to release, but its operand has effects.
    Node *result = node(CONVERT, ap);
    if (result) result->type = &void_type;
    return result;
}

Node *Parser::function_use(Symbol *sym, Type *expected) {
    if (is("(")) return call(sym, nullptr);
    if (sym->overload) {
        bool ambiguous = false;
        sym = select_address(sym, expected, &ambiguous);
        if (!sym) return bad(ambiguous ? "ambiguous overloaded function address" : "no matching function address");
    }
    return function_address(sym);
}

Node *Parser::function_address(Symbol *sym, Type *qualifier, MemberUsing *via) {
    if (sym->hidden_friend) return bad("hidden friend requires an associated argument");
    if (sym->deleted) return bad("address of deleted function");
    if (!unevaluated && !discarded) request_storage(unit, sym);
    if (sym->owner && !sym->is_static) {
        if (!qualifier) return bad("member address requires a qualified name");
        return method_address(qualifier, sym, nullptr);
    }
    if (sym->owner) {
        if (!via && !accessible(sym->owner, sym->access)) return nullptr;
        if (!unevaluated && !discarded) {
            sym->body_requested = true;
            if (sym->deferred_body && !instantiate_member(sym)) return nullptr;
        }
    }
    if (sym->infer_return && !sym->return_known) return bad("address before return type deduction");
    Node *target = node(VAR);
    if (!target) return nullptr;
    target->symbol = sym;
    Node *n = node(ADDR, target);
    if (!n || !(n->type = pointer(function_type(sym)))) return nullptr;
    n->function_designator = true;
    n->declared_type = n->type->base;
    return n;
}

Node *Parser::unary(Type *expected) {
    if ((member_receiver || active_lambda || (signature_object && unevaluated)) && take("this")) {
        Node *object = member_receiver || (signature_object && unevaluated) ? receiver() : lexical_object();
        if (!object) return nullptr;
        Node *address = node(ADDR, object);
        if (!address || !(address->type = pointer(object->type))) return nullptr;
        address->this_pointer = member_receiver != nullptr;
        return postfix(address);
    }
    if (is("(") && (pack_type.length || pack_argument.length) && !expanding) {
        bool found = false;
        Node *result = fold(&found);
        if (found || state->error.message) return postfix(result);
    }
    if (take("typeid")) return type_information();
    if (take("dynamic_cast")) return dynamic_pointer();
    if (is("reinterpret_cast") || is("const_cast")) return pointer_cast(is("const_cast"));
    if (take("__is_base_of")) {
        if (!expect("(", "expected '(' after __is_base_of")) return nullptr;
        bool first_ref = false, second_ref = false;
        Type *base = declaration_type(&first_ref);
        if (!base || !expect(",", "expected a derived type")) return nullptr;
        Type *derived = declaration_type(&second_ref);
        if (!derived || !close()) return nullptr;
        if (!first_ref && !second_ref && base->kind == RECORD && derived->kind == RECORD &&
            base->name != derived->name && !derived->size)
            return bad("expected complete derived type");
        Node *value = node(NUM);
        if (value) {
            value->type = &bool_type;
            value->value = !first_ref && !second_ref && !union_type(base) && base_offset(derived, base) != -1;
        }
        return value;
    }
    bool rank = is("__array_rank");
    if (rank || is("__array_extent")) {
        next();
        if (!expect("(", "expected '(' after array query")) return nullptr;
        bool ref = false, rv = false;
        Type *type = type_identity(&ref, &rv);
        if (!type) return nullptr;
        int64_t dimension = 0;
        if (!rank) {
            if (!expect(",", "expected array dimension")) return nullptr;
            Node *index = expr();
            if (!index || index->type->kind >= FLOAT_TYPE || !evaluate(index, &dimension) || dimension < 0)
                return bad("expected a nonnegative constant array dimension");
        }
        if (!close()) return nullptr;
        Node *value = node(NUM);
        if (!value) return nullptr;
        value->type = &ulong_type;
        // Zero denotes an unknown bound, but the dimension still counts.
        while (!ref && type->kind == ARRAY) {
            if (rank) ++value->value;
            else if (dimension) --dimension;
            else {
                value->value = type->extent;
                break;
            }
            type = type->base;
        }
        return value;
    }
    bool sign_test = is("__is_signed"), unsigned_test = is("__is_unsigned");
    bool array_test = is("__is_array"), void_test = is("__is_void");
    bool null_test = is("__is_null_pointer"), scalar_test = is("__is_scalar");
    bool fundamental_test = is("__is_fundamental");
    if (sign_test || unsigned_test || array_test || void_test || null_test || scalar_test ||
        fundamental_test || is("__is_object")) {
        next();
        if (!expect("(", "expected '(' after type trait")) return nullptr;
        bool ref = false, rv = false;
        Type *type = type_identity(&ref, &rv);
        if (!type || !close()) return nullptr;
        // Test the original category before consulting the target's
        // representation. An enum never inherits its underlying signedness.
        bool arithmetic = type->kind < UNSCOPED_ENUM || floating(type);
        bool null_type = type->kind == NULLPTR_TYPE;
        bool scalar_type = arithmetic || enum_type(type) || null_type ||
                           type->kind == POINTER || type->kind == MEMBER_POINTER;
        Node *value = node(NUM);
        if (!value) return nullptr;
        value->type = &bool_type;
        value->value = !ref && (sign_test ? arithmetic && signed_bits(type) :
                                unsigned_test ? arithmetic && !signed_bits(type) :
                                null_test ? null_type :
                                scalar_test ? scalar_type :
                                fundamental_test ? arithmetic || null_type || type->kind == VOID_TYPE :
                                array_test ? type->kind == ARRAY :
                                void_test ? type->kind == VOID_TYPE :
                                type->kind != VOID_TYPE && type->kind != FUNCTION_TYPE);
        return value;
    }
    bool data_test = is("__is_member_object_pointer"), method_test = is("__is_member_function_pointer");
    bool member_test = is("__is_member_pointer") || data_test || method_test;
    bool integral_test = is("__is_integral"), real_test = is("__is_floating_point");
    bool enum_test = is("__is_enum");
    bool virtual_dtor = is("__has_virtual_destructor");
    bool poly_test = is("__is_polymorphic"), abstract_test = is("__is_abstract"), final_test = is("__is_final");
    if (virtual_dtor || enum_test || member_test || integral_test || real_test || poly_test || abstract_test || final_test ||
        is("__is_trivial") || is("__is_class") || is("__is_union")) {
        bool record_test = is("__is_class"), union_test = is("__is_union");
        next();
        if (!expect("(", "expected '(' after type trait")) return nullptr;
        bool ref = false, rv = false;
        Type *type = type_identity(&ref, &rv);
        if (!type || !close()) return nullptr;
        if (!member_test && !enum_test && !record_test && !union_test && !integral_test && !real_test && type->kind == RECORD && !type->size)
            return bad("triviality requires a complete record");
        Node *value = node(NUM);
        if (value) {
            value->type = &bool_type;
            value->value = !ref && (method_test ? method_pointer(type) :
                                    data_test ? type->kind == MEMBER_POINTER && !method_pointer(type) :
                                    member_test ? type->kind == MEMBER_POINTER :
                                    enum_test ? enum_type(type) :
                                    integral_test ? type->kind < UNSCOPED_ENUM :
                                    real_test ? floating(type) :
                                    union_test ? union_type(type) :
                                    record_test ? type->kind == RECORD && !union_type(type) :
                                    virtual_dtor ? special(type, false) && special(type, false)->virtual_slot :
                                    poly_test ? polymorphic(type) :
                                    abstract_test ? type->kind == RECORD && abstract_object(type) :
                                    final_test ? type->info && type->info->sealed :
                                    type->kind != VOID_TYPE && type->kind != FUNCTION_TYPE && !has_defaults(type, false) && !nontrivial(type, 0, true));
        }
        return value;
    }
    if (take("noexcept")) {
        if (!expect("(", "expected '(' after noexcept")) return nullptr;
        Node *operand = query_operand(0);
        if (!operand || !close()) return nullptr;
        Node *result = node(NUM);
        if (result) {
            result->type = &bool_type;
            result->value = !can_throw(operand);
        }
        return result;
    }
    if (take("[")) return postfix(lambda());
    if (is("__builtin_abort")) {
        Symbol *target = lookup(tok);
        if (!target) {
            target = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
            if (!target) return bad("out of memory");
            target->name = tok;
            target->link_name = "abort";
            target->nonthrowing = true;
            target->type = &void_type;
            target->next = unit->symbols;
            unit->symbols = target;
        }
        next();
        return call(target, nullptr);
    }
    if (take("static_cast")) {
        if (!expect("<", "expected '<' after static_cast")) return nullptr;
        bool ref = false, rv = false;
        Type *target = type_id(&ref, &rv);
        if (!target || !expect(">", "expected '>'") || !expect("(", "expected '('"))
            return nullptr;
        if (ref) {
            Node *value = expr(0);
            if (!value || !close()) return nullptr;
            if (value->type->kind == RECORD && base_offset(target, value->type) < 0 &&
                !(value = reference_input(target, value, rv, true))) return nullptr;
            Type *ptr = pointer(target), *source = pointer(value->type);
            if (!ptr || !source) return nullptr;
            Node *address = nullptr;
            int down = base_offset(target, value->type);
            if (down >= 0 && shared_origin(target, value->type)) return bad("static downcast through virtual base");
            if (down >= 0 && !check_base(target, value->type)) return nullptr;
            if (!value->bits && (lvalue(value) || (rv && value->xvalue)) &&
                (compatible(ptr, source) || (down >= 0 && retains_cv(target, value->type)))) {
                address = node(ADDR, value);
                if (!address) return nullptr;
                address->type = source;
                address = down > 0 ? pointer_adjust(ptr, address, -down) : convert(ptr, address);
                if (address) address->type = ptr;
            } else {
                address = reference_address(ptr, value, rv);
            }
            if (!address) return nullptr;
            Node *result = node(DEREF, address);
            if (!result) return nullptr;
            result->type = target;
            result->xvalue = rv;
            return postfix(result);
        }
        Node *operand = scalar(expr(0, target), target, true);
        if (!operand || !close()) return nullptr;
        if (target->kind == RECORD) {
            if (abstract_object(target)) return bad("abstract cast target");
            Node *object = hidden(target);
            if (!object) return nullptr;
            Symbol *ctor = special(target, true);
            Node *init = nullptr;
            if (ctor || constructor_template(target))
                init = constructor_args(ctor, object, false, false, operand, false, true);
            else {
                operand = class_input(target, operand, true);
                if (!operand || !accepts(target, operand)) return bad("invalid class cast");
                operand = base_object(operand, target);
                if (!operand) return nullptr;
                init = copy_part(object, operand, false, false, 0);
            }
            return postfix(class_prvalue(object, init));
        }
        if (target->kind == POINTER && pointer_like(operand->type) &&
            target->base->kind == RECORD && operand->type->base->kind == RECORD &&
            retains_cv(target->base, operand->type->base)) {
            int up = base_offset(operand->type->base, target->base);
            int down = base_offset(target->base, operand->type->base);
            if (up >= 0 && !check_base(operand->type->base, target->base)) return nullptr;
            if (down >= 0 && shared_origin(target->base, operand->type->base)) return bad("static downcast through virtual base");
            if (down >= 0 && !check_base(target->base, operand->type->base)) return nullptr;
            if (up >= 0 || down >= 0)
                return postfix(pointer_adjust(target, operand, up >= 0 ? up : -down));
        }
        if (method_pointer(target) && method_pointer(operand->type) && !accepts(target, operand))
            return postfix(method_adjust(target, operand, true));
        if (target->kind != VOID_TYPE && (!accepts(target, operand) &&
             !(target->kind < VOID_TYPE && operand->type->kind < VOID_TYPE &&
               (enum_type(target) || operand->type->kind == SCOPED_ENUM)) &&
             !(target->kind == BOOL_TYPE && pointer_like(operand->type)) &&
             !(target->kind == POINTER && operand->type->kind == POINTER &&
               operand->type->base->kind == VOID_TYPE &&
               retains_cv(target->base, operand->type->base))))
            return bad("invalid static_cast");
        if (method_pointer(target)) operand = convert(target, operand);
        if (!operand) return nullptr;
        Node *cast = node(CONVERT, operand);
        if (cast) cast->type = target;
        return postfix(cast);
    }
    if (is("::")) {
        Lexer look = lexer;
        Token keyword;
        if (!next_token(&look, &keyword, &state->error)) return nullptr;
        if (matches(keyword, "operator")) {
            lexer = look;
            next();
            Token name = keyword;
            if (!operator_name(&name)) return nullptr;
            if ((allocation_name(name) || deallocation_name(name)) && !global_storage(name)) return nullptr;
            Symbol *op = lookup(name);
            return op ? postfix(function_use(op, expected)) : bad("unknown global operator");
        }
        if (matches(keyword, "new") || matches(keyword, "delete")) {
            lexer = look;
            next();
            return storage(matches(keyword, "new"), true);
        }
    }
    if (take("new")) return storage(true);
    if (take("delete")) return storage(false);
    if (is("__builtin_va_start") || is("__builtin_va_arg") ||
        is("__builtin_va_copy") || is("__builtin_va_end")) return postfix(va_builtin());
    if (is("sizeof") || is("alignof") || is("__alignof") || is("__alignof__")) {
        bool align = !is("sizeof");
        next();
        if (!align && take("...")) {
            if (!expect("(", "expected '(' after sizeof...")) return nullptr;
            Closure *source = outer_pack(tok);
            if (!source && !pack_name(tok) && !(expanding && (same(tok, expanding->type_name) ||
                same(tok, expanding->argument)))) return bad("sizeof... requires a parameter pack");
            next();
            if (!close()) return nullptr;
            Node *count = node(NUM);
            if (count) {
                count->value = source ? source->pack_size : pack_size;
                count->type = &ulong_type;
            }
            return count;
        }
        bool paren = take("(");
        Type *type = nullptr;
        if (paren && starts_type() && (align || !type_expression())) {
            bool ref = false, rv = false;
            type = type_id(&ref, &rv, nullptr, align);
        } else {
            if (align) return bad("alignof requires a parenthesized type");
            Node *operand = query_operand(paren ? 0 : 14);
            if (operand && operand->bits) return bad("sizeof applied to a bit-field");
            if (operand)
                type = operand->type;
        }
        if (align && type && type->kind == ARRAY && !type->extent) type = type->base;
        if (!type || !type->size || (paren && !close()))
            return bad("invalid size query");
        Node *size = node(NUM);
        if (size) {
            size->type = &ulong_type;
            size->value = align ? type->align : type->size;
        }
        return size;
    }
    if (is("&") || is("*")) {
        bool address = is("&");
        next();
        if (address && (record(tok) || alias(tok) || generic(tok)) && starts_type()) {
            Lexer saved = lexer;
            Token first = tok;
            Type *type = base_type();
            if (!type) return nullptr;
            if (type->kind == RECORD && take("::") && (identifier() || is("operator") || is("template"))) {
                if (take("operator")) return conversion_address(type, expected);
                bool dependent = take("template");
                Type *owner = member_owner(type, tok);
                Generic *model = member_template(owner, tok);
                if (model && !model->is_static) {
                    if (!check_base(type, owner, type)) return nullptr;
                    next();
                    if (dependent && !is("<")) return bad("expected member template-id");
                    if (is("(")) return bad("member address requires a qualified name");
                    return template_call(model, nullptr, nullptr, -1, nullptr, nullptr, expected, type);
                }
                if (dependent && !model) return bad("expected member template-id");
                MemberUsing *entry = introduced(owner, tok);
                Symbol *found = entry ? entry->functions : owner ? lookup(tok, owner) : nullptr;
                if (owner && !model && (!found || (!found->is_static && !(found->overload &&
                    address_signature(expected) && !method_pointer(expected))) ||
                    (found->overload && method_pointer(expected)))) {
                    Token name = tok;
                    next();
                    return member_address(type, name, expected);
                }
            }
            tok = first;
            lexer = saved;
        }
        Node *operand = expr(14, address ? expected : nullptr);
        if (!operand)
            return nullptr;
        if (operator_type(operand->type)) {
            Node *result = operator_call(address ? "@an" : "@ml", operand);
            if (result || state->error.message) return result;
        }
        if (!address && operand->type->kind == RECORD) {
            Closure *c = lambda_type(operand->type);
            if (c) {
                operand = lambda_pointer(operand, c, nullptr);
            } else operand = pointer_operand(operand);
            if (!operand) return nullptr;
        }
        if (address && operand->function_designator) {
            if (operand->kind == VAR) {
                Node *address_value = node(CONVERT, operand);
                if (address_value) address_value->type = operand->type;
                return address_value;
            }
            operand->function_designator = false;
            operand->declared_type = nullptr;
            return operand;
        }
        if (!address && operand->type->signature) {
            Node *function = node(CONVERT, operand);
            if (!function) return nullptr;
            function->type = operand->type;
            function->function_designator = true;
            return function;
        }
        if (address && operand->bits) return bad("cannot take address of a bit-field");
        if (address ? !lvalue(operand) : !pointer_like(operand->type))
            return bad("invalid address or dereference");
        Node *n = node(address ? ADDR : DEREF, operand);
        if (!n)
            return nullptr;
        n->type = address ? pointer(operand->type) : operand->type->base;
        if (!n->type || !n->type->size)
            return bad("incomplete type");
        return n;
    }
    if (take("+")) {
        Node *positive = expr(14);
        if (positive && operator_type(positive->type)) {
            Node *overloaded = operator_call("@pl", positive);
            if (overloaded || state->error.message) return overloaded;
            Closure *c = lambda_type(positive->type);
            if (c) return lambda_pointer(positive, c, nullptr);
            positive = promote_enum(scalar(pointer_operand(positive), &int_type));
        }
        if (!positive || positive->type->kind == MEMBER_POINTER || positive->type->kind == SCOPED_ENUM ||
            positive->type->kind == VOID_TYPE || positive->type->kind == NULLPTR_TYPE || positive->type->kind == RECORD)
            return bad("invalid unary plus");
        positive = promote_enum(positive);
        if (!positive) return nullptr;
        Node *result = node(CONVERT, positive);
        if (!result) return nullptr;
        Type *type = positive->type;
        if (type->kind == ARRAY) type = pointer(type->base);
        if (!type) return nullptr;
        result->type = type->size < 4 || promote_bits(positive) ? &int_type : qualified_type(type, false);
        return result->type ? result : nullptr;
    }
    if (is("-") || is("!") || is("~") || is("++") || is("--")) {
        Kind kind = is("-") ? NEG : is("!") ? NOT : is("~") ? INV : PREINC;
        int delta = is("--") ? -1 : 1;
        next();
        Node *operand = expr(14);
        if (!operand)
            return nullptr;
        if (operator_type(operand->type)) {
            if (kind == PREINC) return increment_method(operand, delta, false);
            Node *result = operator_call(kind == NEG ? "@mi" : kind == INV ? "@co" : "@nt", operand);
            if (result || state->error.message) return result;
        }
        if (kind != PREINC) operand = promote_enum(scalar(operand, kind == NOT ? &bool_type : &int_type, kind == NOT));
        if (!operand) return nullptr;
        if ((kind == NEG || kind == INV) && promote_bits(operand)) operand = convert(&int_type, operand);
        if (!operand) return nullptr;
        if (operand->type->kind == NULLPTR_TYPE) return bad("invalid unary operator on nullptr_t");
        if (operand->type->kind == MEMBER_POINTER) return bad("invalid unary operator on member pointer");
        if (enum_type(operand->type)) return bad("invalid unary operator on enum");
        if (kind == INV && floating(operand->type)) return bad("expected integer operand");
        if (kind == PREINC && (!writable(operand) || operand->type->signature || operand->type == &bool_type))
            return bad("increment requires a variable");
        if ((kind == INV || kind == NEG) && pointer_like(operand->type))
            return bad("invalid unary operator for pointer");
        Node *n = node(kind, operand);
        if (n && (kind == PREINC || (kind != NOT && (wide_integer(operand->type) || floating(operand->type) || operand->type->kind == UINT_TYPE))))
            n->type = operand->type;
        if (n && kind == NOT) n->type = &bool_type;
        if (n)
            n->value = delta;
        return n;
    }
    Node *n = nullptr;
    if (take("(")) {
        if (starts_type() && !type_expression(true)) {
            bool ref = false, rv = false;
            Type *target = type_id(&ref, &rv);
            if (!target || !close()) return nullptr;
            if (target->kind == FUNCTION_TYPE || target->kind == ARRAY || rv)
                return bad("unsupported cast type");
            Node *operand = expr(14, target);
            if (!ref && target->signature && operand && operand->type->kind == RECORD)
                operand = scalar(operand, target, true);
            if (!operand)
                return nullptr;
            if (ref) {
                if (operand->bits || !lvalue(operand) || !same_unqualified_type(target, operand->type))
                    return bad("expected a matching lvalue for reference cast");
                Node *addr = node(ADDR, operand);
                if (!addr || !(addr->type = pointer(target))) return nullptr;
                Node *result = node(DEREF, addr);
                if (result) result->type = target;
                return result;
            }
            if (target->kind == MEMBER_POINTER || operand->type->kind == MEMBER_POINTER) {
                operand = scalar(operand, target, true);
                if (operand && method_pointer(target) && method_pointer(operand->type) && !accepts(target, operand))
                    return method_adjust(target, operand, true);
                if (!operand || (target->kind != VOID_TYPE && !accepts(target, operand)))
                    return bad("unsupported member pointer cast");
                if (method_pointer(target)) operand = convert(target, operand);
                if (!operand) return nullptr;
            }
            if (target->kind == RECORD || (operand->type->kind == RECORD && target->kind != VOID_TYPE) ||
                (pointer_like(target) && floating(operand->type)) ||
                (floating(target) && pointer_like(operand->type)) ||
                (operand->type->kind == VOID_TYPE && target->kind != VOID_TYPE))
                return bad("unsupported cast");
            if (target->kind == POINTER && target->base->kind == RECORD &&
                pointer_like(operand->type) && operand->type->base->kind == RECORD) {
                Type *from = operand->type->base;
                int up = base_offset(from, target->base);
                if (up >= 0) return pointer_adjust(target, operand, up);
                int down = base_offset(target->base, from);
                if (up == -2 || down == -2) return bad("ambiguous base class cast");
                if (down >= 0) {
                    if (shared_origin(target->base, from)) return bad("downcast through virtual base");
                    return pointer_adjust(target, operand, -down);
                }
            }
            Node *cast = node(CONVERT, operand);
            if (cast)
                cast->type = target;
            return cast;
        }
        n = expr(0, expected);
        if (!n || !close())
            return nullptr;
        n->declared_type = nullptr;
    } else if (starts_type() && (type_expression(true) || generic(tok))) {
        Generic *primary = class_placeholder(nullptr);
        if (primary) {
            ClassInit init = {};
            Type *deduced = deduce_class(primary, &init, nullptr);
            if (!deduced) return nullptr;
            Node *object = hidden(deduced);
            Node *action = init_class(object, &init);
            return action ? postfix(object_expression(object, action, object)) : nullptr;
        }
        Type *type = base_type();
        if (!type) return nullptr;
        if (enum_type(type) && is("::")) {
            // A namespace or a using-alias may precede the enum name.
            // Lookup the raw member in the canonical enum scope, ignoring
            // any identically named variable in the caller's namespace.
            Token member, key;
            if (!next_token(&lexer, &member, &state->error) || member.kind != TK_WORD ||
                !combine(&key, *type->name, member)) return bad("expected enumerator name");
            Enumerator *entry = enumerator(key);
            if (!entry) return bad("unknown enumerator");
            n = enum_value(entry);
            next();
        } else if (take("::")) {
            bool disambiguator = take("template");
            if (type->kind == RECORD && !disambiguator && take("operator")) {
                Node *result = named_conversion(base_object(lexical_object(), type));
                if (!result) return nullptr;
                call_target(result)->virtual_slot = 0;
                return postfix(result);
            }
            if (type->kind != RECORD || !identifier()) return bad("expected static member name");
            Token member_name = tok;
            Type *declaring = member_owner(type, tok);
            if (declaring && !check_base(type, declaring)) return nullptr;
            Generic *g = member_template(declaring, tok);
            Symbol *member_sym = declaring ? lookup(tok, declaring) : nullptr;
            next();
            if (disambiguator && (!g || !is("<"))) return bad("expected member template-id");
            MemberUsing *entry = introduced(declaring, member_name);
            if (entry && entry->functions && entry->functions->is_static) n = introduced_call(entry, nullptr);
            else if (g && g->is_static) n = template_call(g, nullptr, nullptr, -1, nullptr, nullptr, expected);
            else if (g) n = member_template_call(g, nullptr);
            else if (is("(") && mixed_members(member_sym)) {
                n = mixed_call(member_sym, nullptr);
                if (n) call_target(n)->virtual_slot = 0;
            } else if (member_sym && (member_sym->is_static || (!is("(") && member_sym->overload &&
                     address_signature(expected) && !method_pointer(expected))))
                n = static_member(member_sym, nullptr, nullptr, expected);
            else {
                n = implicit_member(type, member_name);
                if (n) call_target(n)->virtual_slot = 0;
            }
        } else {
            n = functional(type);
        }
        if (!n) return nullptr;
    } else if (tok.kind == TK_QUOTED) {
        n = quoted();
        if (!n)
            return nullptr;
    } else if (tok.kind == TK_DECIMAL || is("true") || is("false") || is("nullptr")) {
        n = node(NUM);
        if (!n)
            return nullptr;
        if (tok.kind == TK_DECIMAL) {
            n = number_literal(n);
            if (!n) return nullptr;
        } else {
            n->value = is("true");
            if (!is("nullptr"))
                n->type = &bool_type;
            else
                n->type = &nullptr_type;
            next();
        }
    } else if (is("operator")) {
        Token name = tok;
        next();
        if (starts_type()) return postfix(named_conversion(lexical_object()));
        if (!operator_name(&name)) return nullptr;
        if ((allocation_name(name) || deallocation_name(name)) && !global_storage(name)) return nullptr;
        Generic *model = nullptr;
        Symbol *function = operator_lookup(name, &model);
        if (model && (model->operator_template || is("<") || !function)) n = template_call(model);
        else if (function) n = function_use(function);
        else return bad("unknown operator function");
    } else if (identifier()) {
        Token name = tok;
        Local *local = locals;
        while (local && !same(local->name, name))
            local = local->next;
        Type *owner = class_scope ? class_scope : fn.symbol ? fn.symbol->owner : nullptr;
        bool implicit = false, enclosing = false;
        if (!local && owner) {
            implicit = member_owner(owner, name) != nullptr;
            // An enclosing class can supply an unqualified enumerator to
            // a nested class, including its out-of-class enum definitions.
            for (Type *outer = owner; !implicit && unit->member_enums; ) {
                MemberAlias *parent = unit->member_aliases;
                while (parent && (!parent->nested_class || parent->info.type->name != outer->name))
                    parent = parent->next;
                if (!parent) break;
                outer = parent->owner;
                if (member_enumerator(outer, name)) {
                    owner = outer;
                    implicit = true;
                } else if (member_owner(outer, name)) break;
            }
            if (!implicit && active_lambda && member_owner(active_lambda->context, name)) {
                owner = active_lambda->context;
                implicit = enclosing = true;
            }
        }
        // sizeof and decltype can inspect an enclosing lambda parameter
        // without capturing it. Never supply a fictitious run-time slot.
        if (!local && !implicit && unevaluated && active_lambda && expanding &&
            !pack_type.length && same(name, expanding->argument)) {
            Node *decl = node(VAR);
            if (!decl) return nullptr;
            decl->type = expanding->type;
            decl->declared_type = expanding->type;
            decl->declared_reference = expanding->reference;
            decl->declared_rvalue = expanding->rvalue;
            next();
            return postfix(decl);
        }
        if (!local && !implicit) {
            for (Local *outer = enclosing_locals; outer; outer = outer->next) {
                if (!same(name, outer->name)) continue;
                if (!outer->linkage) {
                    if (!outer->constant_value || !outer->type->read_only || outer->type->kind >= FLOAT_TYPE)
                        return bad("use of automatic variable in local class method");
                    Node *value = node(NUM);
                    if (!value) return nullptr;
                    value->type = outer->type;
                    value->value = *outer->constant_value;
                    next();
                    return postfix(value);
                }
                local = outer;
                break;
            }
        }
        bool template_value = instantiating &&
            ((instantiating->value_parameter && same(name, instantiating->parameter)) ||
             ((instantiating->extent || instantiating->two_values()) && same(name, instantiating->second)) ||
             (instantiating->exception_parameter.length && same(name, instantiating->exception_parameter)) ||
             (instantiating->callback_parameter.length && same(name, instantiating->callback_parameter)));
        Symbol *sym = local || implicit || template_value ? nullptr : lookup(name);
        if (sym && sym->block_only)
            sym = nullptr;
        if (local && local->scope == prototype_scope && !unevaluated)
            return bad("function parameter requires an unevaluated operand here");
        if (local && local->linkage)
            sym = local->linkage;
        if (!local && !implicit && !template_value) {
            Generic *g = generic(name, true);
            if (g && (!sym || sym->arity >= 0))
                return postfix(template_call(g, nullptr, nullptr, -1, nullptr, nullptr, expected));
        }
        if (!local && !sym && !implicit) {
            Enumerator *e = enumerator(name);
            if (!e)
                return bad("undeclared identifier");
            next();
            Node *value = nullptr;
            if (!e->reference && method_pointer(e->type)) return postfix(method_value(e->type, e->address));
            if (e->address) {
                if (e->reference && e->type->kind == FUNCTION_TYPE) {
                    Node *function = function_use(e->address);
                    if (function && function->function_designator) function->declared_reference = true;
                    return function ? postfix(function) : nullptr;
                }
                Node *target = node(VAR);
                if (!target) return nullptr;
                target->symbol = e->address;
                target->type = e->address->type;
                if (e->reference) {
                    target->type = e->type;
                    target->declared_type = e->type;
                    target->declared_reference = true;
                    target->constant_object = e->address->constant_object;
                    target->constant_address = e->address->constant_address;
                    target->constant_value = e->address->constant_value;
                    return postfix(target);
                }
                value = node(ADDR, target);
            } else value = node(NUM);
            if (!value) return nullptr;
            value->value = e->value;
            value->type = e->type;
            return postfix(value);
        }
        next();
        if (sym && sym->arity >= 0) {
            n = function_use(sym, expected);
        } else if (!local && sym && sym->object_reference) {
            n = static_object(sym);
        } else if (!local && sym && sym->bound_object) {
            Type *type = sym->type;
            n = stored_part(type, 0, sym->bound_object, sym->bound_offset);
            if (!n) return nullptr;
            n->declared_type = type;
            n->bits = sym->bound_bits;
        } else if (implicit) {
            Type *declaring = member_owner(owner, name);
            if (declaring && !check_base(owner, declaring)) return nullptr;
            Generic *g = member_template(declaring, name);
            Symbol *found = declaring ? lookup(name, declaring) : nullptr;
            MemberUsing *entry = introduced(declaring, name);
            if (entry && entry->functions && entry->functions->is_static) n = introduced_call(entry, nullptr);
            else if (g && g->is_static) n = template_call(g, nullptr, nullptr, -1, nullptr, nullptr, expected);
            else if (g) n = member_template_call(g, enclosing ? lexical_object() : nullptr);
            else if (is("(") && mixed_members(found)) n = mixed_call(found, nullptr);
            else if (found && (found->is_static || (found->overload && address_signature(expected) &&
                     !method_pointer(expected)))) n = static_member(found, nullptr, nullptr, expected);
            else n = enclosing ? member(lexical_object(), name) : implicit_member(owner, name);
            if (n && fn.symbol && matches(fn.symbol->name, "$invoke") && (n->kind == MEMBER || n->kind == DEREF)) {
                n->captured_name = true;
                if (active_lambda && !enclosing)
                    for (Local *entry = active_lambda->constants; entry; entry = entry->next)
                        if (same(entry->name, name)) n->constant_object = entry->constant_object;
            }
        } else {
            n = node(VAR);
            if (!n)
                return nullptr;
            n->symbol = sym;
            if (local && !local->type) return bad("variable used before deduction");
            n->type = local ? local->type : sym->type;
            n->constant_value = local ? (local->structured ? nullptr : local->constant_value) : sym->constant_value;
            n->constant_address = local ? local->constant_address : sym->constant_address;
            n->constant_object = local ? local->constant_object :
                                 sym == initializing_record && !scalar_array(sym->type) && !pointer_table(sym->type) ? nullptr : sym->constant_object;
            // Copying an empty closure reads no value, including when the
            // named object itself was not declared constexpr.
            if (!n->constant_object && n->type->kind == RECORD && !n->type->fields &&
                lambda_type(n->type)) {
                n->constant_object = (ConstantObject *)unit->persistent.alloc(sizeof(ConstantObject));
                if (!n->constant_object) return bad("out of memory");
            }
            if (local)
                n->value = local->slot;
            if (local && local->reference && local->type->base->kind == FUNCTION_TYPE) {
                n->function_designator = true;
            } else if (local && local->reference) {
                n = node(DEREF, n);
                if (!n) return nullptr;
                n->type = local->type->base;
                if (local->structured) n->constant_value = local->constant_value;
            }
            n->declared_type = n->type;
            n->declared_rvalue = local && local->rvalue;
            n->automatic_name = local && !local->linkage && !local->structured &&
                                (!local->reference || local->indirect) && !matches(name, "this");
            if (local) n->bits = local->bits;
            n->declared_reference = local && local->reference && !local->indirect &&
                                    (!local->structured || local->structured_reference);
            if (local && owner && matches(name, "this")) {
                // The hidden ABI slot is a variable, but 'this' is a pointer prvalue.
                Node *self = receiver();
                n = node(CONVERT, n);
                if (!n || !self || !(n->type = pointer(self->type))) return nullptr;
                n->this_pointer = fn.symbol && fn.symbol->constructor;
            }
        }
        if (!n)
            return nullptr;
    } else {
        return bad("expected expression");
    }
    return postfix(n);
}

// Match the original template pattern by parameter slot, not by spelling.
// A nested local hiding a parameter is not a dependent receiver.
bool Parser::dependent_receiver(Node *n) {
    if (!discarded || !instantiating || !instantiating->function || !fn.symbol ||
        !same(fn.symbol->name, instance_name)) return false;
    if (n->deferred_member) return true;
    while (n->kind == DEREF) n = n->left;
    if (n->kind != VAR || n->symbol) return false;
    Parameter *param = fn.symbol->params;
    if (fn.symbol->owner && !fn.symbol->is_static) param = param->next;
    Pattern *pattern = instantiating->parameters;
    for (; param && pattern; param = param->next) {
        if (param->local_slot == n->value) return pattern->dependent || pattern->nested_pack || pattern->array_bound;
        if (!pattern->expansion) pattern = pattern->next;
    }
    return false;
}

// A destructor expression ends the lifetime without freeing storage.
// Unqualified virtual calls use the complete destructor, never D0.
Node *Parser::destroy_named(Node *object, bool qualified) {
    if (!object || !identifier()) return bad("expected destructor type name");
    Type *type = base_type();
    if (!type || !type->size || !same_unqualified_type(type, object->type))
        return bad("destructor name does not match object type");
    if (!expect("(", "expected destructor call") || !close()) return nullptr;
    Symbol *method = special(type, false);
    if (method) {
        Node *invoke = call(method, object, true);
        if (invoke && !qualified) invoke->virtual_slot = method->virtual_slot;
        return invoke;
    }
    // Evaluate even a trivial receiver exactly once. Materializing the
    // address also protects it across calls to several member destructors.
    Node *address = node(ADDR, object);
    if (!address || !(address->type = pointer(object->type))) return nullptr;
    Node *saved = hidden(address->type);
    Node *store = node(ASSIGN, saved, address);
    Node *part = node(DEREF, saved);
    if (!saved || !store || !part) return nullptr;
    store->type = address->type;
    part->type = object->type;
    Node *first = node(EXPR, store);
    Node *stop = cleanups;
    if (!first || !schedule(part, 0)) return nullptr;
    first->next = cleanup(stop);
    if (cleanups != stop && !first->next) return nullptr;
    cleanups = stop;
    Node *result = node(SEQUENCE, node(BLOCK, first), node(NUM));
    if (!result || !result->left || !result->right) return nullptr;
    result->type = &void_type;
    return result;
}

Node *Parser::postfix(Node *n) {
    if (!n) return nullptr;
    while (is("[") || is(".") || is("->") || is("(")) {
        if ((is("[") || is("(")) && dependent_receiver(n)) {
            // Parse dependent postfix syntax without looking for operator[]
            // or operator() on the substituted type in a discarded arm.
            if (take("[")) {
                if (!expr(0) || !expect("]", "expected ']'")) return nullptr;
            } else {
                next();
                Node *args = nullptr;
                if (!arguments(&args, ")")) return nullptr;
            }
            n = node(NUM);
            if (!n) return nullptr;
            n->deferred_member = true;
        } else if (is("(") && n->kind == METHOD_TARGET) {
            n = method_call(n);
            if (!n) return nullptr;
        } else if (is("(") && n->type->signature) {
            n = indirect_call(n);
            if (!n) return nullptr;
        } else if (is("(")) {
            if (n->type->kind == RECORD) {
                Closure *closure = lambda_type(n->type);
                if (closure) {
                    n = lambda_call(closure, n);
                    if (!n) return nullptr;
                    continue;
                }
                Token key = {TK_WORD, tok.at, "@cl", 3};
                n = member(n, key);
                if (!n) return nullptr;
                continue;
            }
            break;
        } else if (is("[") && n->type->kind == RECORD) {
            Token subscript = {TK_WORD, tok.at, "@ix", 3};
            if (member_owner(n->type, subscript)) n = member(n, subscript);
            else {
                if (state->error.message) return nullptr;
                n = pointer_operand(n);
                if (n && n->type->kind != POINTER) return bad("no subscript operator or pointer conversion");
            }
            if (!n) return nullptr;
        } else if (take("[")) {
            Node *index = expr(0);
            if (!index || !expect("]", "expected ']'"))
                return nullptr;
            Node *sum = binary(ADD, n, index);
            if (!sum || !pointer_like(sum->type))
                return bad("invalid subscript");
            n = node(DEREF, sum);
            if (!n)
                return nullptr;
            n->type = sum->type->base;
        } else {
            bool arrow = is("->");
            next();
            if (dependent_receiver(n) && identifier()) {
                // Parse arguments for syntax and nondependent name lookup.
                // No concrete member or call target is needed in this arm.
                next();
                Node *args = nullptr;
                if (take("(") && !arguments(&args, ")")) return nullptr;
                n = node(NUM);
                if (!n) return nullptr;
                n->deferred_member = true;
                continue;
            }
            if (arrow) {
                for (int i = 0; n->type->kind == RECORD; ++i) {
                    if (i >= 64) return bad("operator-> recursion limit exceeded");
                    n = operator_call("@pt", n);
                    if (!n) return bad("no matching operator->");
                }
                if (!pointer_like(n->type))
                    return bad("expected pointer to record");
                n = node(DEREF, n);
                if (!n)
                    return nullptr;
                n->type = n->left->type->base;
            }
            bool qualified = false;
            while (identifier()) {
                Lexer look = lexer;
                Token sep;
                if (!next_token(&look, &sep, &state->error)) return nullptr;
                if (!matches(sep, "::")) break;
                Type *base = record(tok);
                if (!base) base = alias(tok);
                if (!base || base->kind != RECORD || n->type->kind != RECORD)
                    return bad("expected qualified base member");
                n = base_object(n, base);
                if (!n) return nullptr;
                qualified = true;
                next();
                next();
            }
            if (take("~")) {
                n = destroy_named(n, qualified);
                if (!n) return nullptr;
                continue;
            }
            bool disambiguator = take("template");
            Token name = tok;
            next();
            if (matches(name, "operator") && starts_type()) {
                n = named_conversion(n);
                if (!n) return nullptr;
                if (qualified) call_target(n)->virtual_slot = 0;
                continue;
            }
            if (!operator_name(&name)) return nullptr;
            if (disambiguator && (!is("<") || !member_template(member_owner(n->type, name), name)))
                return bad("expected member template-id");
            n = member(n, name);
            if (!n) return nullptr;
            if (qualified) call_target(n)->virtual_slot = 0;
        }
    }
    if (is("++") || is("--")) {
        if (operator_type(n->type)) {
            int change = is("--") ? -1 : 1;
            next();
            return increment_method(n, change, true);
        }
        if (!writable(n) || n->type->kind == NULLPTR_TYPE || n->type->kind == MEMBER_POINTER || n->type->signature || n->type == &bool_type || enum_type(n->type))
            return bad("increment requires a variable");
        int delta = is("--") ? -1 : 1;
        next();
        n = node(POSTINC, n);
        if (n)
            n->type = n->left->type;
        if (n)
            n->value = delta;
    }
    return n;
}

// With no declared constructors, T(arg) in C++17 copies or moves a
// single class operand. Arbitrary parenthesized aggregate lists are C++20.
Node *Parser::record_operand(Node *object) {
    // T({a,b}) supplies one braced argument to the implicit transfer
    // constructor. This does not enable C++20 aggregate T(a,b).
    if (is("{")) {
        Node *init = subobject_initializer(object);
        return init && close() ? init : nullptr;
    }
    Node *source = expr();
    if (!source || !close()) return nullptr;
    if (source->type->kind != RECORD) return bad("expected class object for copy initialization");
    source = class_input(object->type, source, true);
    if (!source) return nullptr;
    source = base_object(source, object->type);
    if (!source) return nullptr;
    return copy_part(object, source, false, false, 0);
}

Node *Parser::temporary_record(Type *t, bool copy_list) {
    if (abstract_object(t)) return bad("cannot instantiate an abstract class");
    if (is("{") && initializer_list_type(t)) return list_literal(t);
    Node *object = hidden(t);
    if (!object) return nullptr;
    Node *init = nullptr;
    Symbol *ctor = special(t, true);
    if (ctor || constructor_template(t)) {
        if (!is("(") && !is("{")) return bad("expected object initializer");
        init = construct(ctor, object, copy_list);
    } else if (take("(")) {
        if (take(")")) {
            Node *zero = node(ZERO_FILL, object);
            if (!zero) return nullptr;
            init = fill_defaults(t, nullptr, node(BLOCK, zero), object->value);
        } else init = record_operand(object);
    } else {
        if (!is("{")) return bad("expected record initializer");
        init = initializer(t, object->value, nullptr, 0, 0);
    }
    return class_prvalue(object, init);
}

// Preserve a conversion's class prvalue so copy_part can redirect a
// hidden result slot directly to the destination, even for deleted copies.
Node *Parser::class_input(Type *type, Node *arg, bool direct) {
    if (!arg || arg->type->kind != RECORD || accepts(type, arg)) return arg;
    ConversionChoice choice = {};
    if (!class_choice(type, arg, direct, &choice) || !choice.method) return arg;
    if (choice.ambiguous) return bad("ambiguous class conversion");
    return apply_conversion(&choice, arg);
}

Node *Parser::implicit_object(Type *type, Node *arg) {
    type = qualified_type(type, false);
    if (!type || abstract_object(type)) return bad("invalid class conversion target");
    Symbol *ctor = special(type, true);
    if (!ctor && !constructor_template(type)) {
        Node *value = class_input(type, arg, false);
        if (!value || !accepts(type, value)) return bad("no class conversion");
        return value;
    }
    Node *object = hidden(type);
    if (!object) return nullptr;
    Node *init = constructor_args(ctor, object, true, false, arg, false, false);
    return class_prvalue(object, init);
}

// A converted argument uses the same prvalue storage and destruction
// rules as a written T(expr). The ABI may adopt it without a copy.
Node *Parser::class_prvalue(Node *object, Node *init) {
    if (!init) return nullptr;
    Type *t = object->type;
    if (nontrivial(t, 0)) return object_expression(object, init, object);
    Node *value = node(TEMPORARY, init);
    if (value) {
        value->value = object->value;
        value->type = t;
    }
    return value;
}

Node *Parser::expr(int minimum, Type *expected) {
    if (++depth > 192)
        return bad("expression nesting limit exceeded");
    Node *lhs = minimum <= 1 && take("throw") ? raise_expression() : unary(expected);
    while (lhs && tok.kind == TK_PUNCT) {
        const Operator *op = operator_token(tok);
        if (!op || op->precedence < minimum)
            break;
        bool assignment = op->precedence == 1;
        if (assignment && !operator_type(lhs->type) && !writable(lhs))
            return bad("assignment requires a variable");
        next();
        if (op->kind == CHOOSE) {
            lhs = scalar(lhs, &bool_type, true);
            if (!lhs) return nullptr;
            if (lhs->type->kind == SCOPED_ENUM) return bad("scoped enum is not a condition");
            Node *yes = expr(0);
            if (!yes || !expect(":", "expected ':'"))
                return nullptr;
            Node *no = expr();
            if (!no)
                return nullptr;
            Closure *left = lambda_type(yes->type);
            Closure *right = lambda_type(no->type);
            if (left != right && (left || right)) {
                if (left && !left->generic) yes = lambda_pointer(yes, left, nullptr);
                if (right && !right->generic) no = lambda_pointer(no, right, nullptr);
                if (!yes || !no) return nullptr;
                if (left && left->generic) yes = lambda_pointer(yes, left, no->type);
                if (right && right->generic && yes) no = lambda_pointer(no, right, yes->type);
                if (!yes || !no) return nullptr;
            }
            lhs = node(CHOOSE, lhs, yes);
            if (lhs) {
                Type *a = yes->type, *b = no->type;
                if (a->kind == VOID_TYPE || b->kind == VOID_TYPE) {
                    if (yes->kind == RAISE || no->kind == RAISE) {
                        Node *other = yes->kind == RAISE ? no : yes;
                        lhs->type = other->type;
                        lhs->xvalue = other->xvalue;
                        lhs->bits = other->bits;
                    } else {
                        if (a->kind != b->kind) return bad("conditional requires two void operands");
                        lhs->type = &void_type;
                    }
                    lhs->third = no;
                    continue;
                }
                if (((lvalue(yes) && lvalue(no)) || (yes->xvalue && no->xvalue)) && same_type(a, b)) {
                    lhs->xvalue = yes->xvalue;
                    if (yes->bits || no->bits) {
                        Field *x = yes->bits, *y = no->bits;
                        lhs->bits = !x || (y && y->bit_width > x->bit_width) ? y : x;
                        lhs->mixed_bits = yes->mixed_bits || no->mixed_bits || !x || !y ||
                                          x->bit_width != y->bit_width || x->bit_shift != y->bit_shift;
                    }
                    lhs->type = a;
                    lhs->third = no;
                    continue;
                }
                if (a->kind == RECORD && same_unqualified_type(a, b) && nontrivial(a, 0)) {
                    Node *dest = hidden(a);
                    if (!dest) return nullptr;
                    Node *test = node(IF, lhs->left, copy_part(dest, yes, false, false, 0, true));
                    if (!test || !test->right) return nullptr;
                    test->third = copy_part(dest, no, false, false, 0, true);
                    if (!test->third) return nullptr;
                    lhs = object_expression(dest, test, dest);
                    continue;
                }
                if (a->kind == ARRAY)
                    a = pointer(a->base);
                if (b->kind == ARRAY)
                    b = pointer(b->base);
                if (!a || !b)
                    return nullptr;
                if (pointer_like(a) || pointer_like(b) || a->kind == MEMBER_POINTER || b->kind == MEMBER_POINTER) {
                    if (accepts(a, no))
                        lhs->type = a;
                    else if (accepts(b, yes))
                        lhs->type = b;
                    else
                        return bad("incompatible conditional pointers");
                    lhs->type = qualified_type(lhs->type, false);
                    if (!lhs->type) return nullptr;
                    lhs->right = convert(lhs->type, yes);
                    no = convert(lhs->type, no);
                } else {
                    if ((a->kind == UNSCOPED_ENUM || b->kind == UNSCOPED_ENUM || wide_character(a) || wide_character(b)) &&
                        !same_unqualified_type(a, b)) {
                        yes = promote_enum(yes);
                        no = promote_enum(no);
                        if (!yes || !no) return nullptr;
                        a = yes->type;
                        b = no->type;
                    }
                    if (!compatible(a, b))
                        return bad("incompatible conditional operands");
                    lhs->type = enum_type(a) ? a :
                                a->kind == DOUBLE_TYPE || b->kind == DOUBLE_TYPE ? &double_type :
                                floating(a) || floating(b) ? &float_type :
                                wide_integer(a) || wide_integer(b) ? wide_common(a, b) :
                                a->kind == UINT_TYPE || b->kind == UINT_TYPE ? &uint_type : a;
                    lhs->right = convert(lhs->type, yes);
                    no = convert(lhs->type, no);
                }
                lhs->third = no;
            }
        } else {
            Node *rhs = nullptr;
            if (op->kind == ASSIGN && lhs->type->kind == RECORD && is("{")) {
                rhs = temporary_record(lhs->type);
            } else {
                rhs = expr(op->precedence + !assignment, assignment ? lhs->type : nullptr);
            }
            if (!rhs)
                return nullptr;
            lhs = apply_operator(op, lhs, rhs);
        }
    }
    --depth;
    return lhs;
}

Symbol *Parser::special(Type *owner, bool constructor) {
    if (owner->kind != RECORD)
        return nullptr;
    for (Symbol *s = unit->symbols; s; s = s->next)
        if (s->owner && s->owner->name == owner->name &&
            (constructor ? s->constructor && !s->template_constructor : s->destructor))
            return s;
    return nullptr;
}

// Cleanup lists are persistent during one function. Each exit captures the
// current head and the first entry belonging to the enclosing scope.
Node *Parser::cleanup(Node *stop) {
    return cleanups == stop ? nullptr : node(BLOCK, cleanups, stop);
}

Node *Parser::leave_scope(Node *body, Node *stop) {
    if (body && cleanups != stop) {
        body->next = cleanup(stop);
        cleanups = stop;
        body = node(BLOCK, body);
    }
    if (body) body->lexical_scope = true;
    return body;
}

bool Parser::nontrivial(Type *type, int level, bool trait) {
    if (level > 64)
        return true;
    if (type->kind == ARRAY)
        return nontrivial(type->base, level + 1, trait);
    if (type->kind != RECORD)
        return false;
    if (has_vptr(type) || constructor_template(type)) return true;
    for (Symbol *s = special(type, true); s; s = s->overload)
        if (!trait || (!s->defaulted && !s->deleted) || s->defaulted_late) return true;
    Symbol *dtor = special(type, false);
    if (dtor && (!trait || !dtor->defaulted || dtor->defaulted_late)) return true;
    for (Field *f = type->fields; f; f = f->next)
        if (f->initializer || nontrivial(f->type, level + 1, trait))
            return true;
    return false;
}

bool Parser::literal_record(Type *type) {
    if (!integer_record(type)) return false;
    Symbol *dtor = special(type, false);
    if (dtor && (!dtor->defaulted || dtor->defaulted_late)) return false;
    for (Field *f = type->fields; f; f = f->next) {
        Type *part = f->type->kind == RECORD ? f->type : record_element(f->type);
        if (part && !literal_record(part)) return false;
    }
    return true;
}

// Destructor-only aggregates need cleanup but no constructor call.
bool Parser::needs_constructor(Type *type, int level) {
    if (level > 64) return true;
    if (type->kind == ARRAY) return needs_constructor(type->base, level + 1);
    if (type->kind != RECORD) return false;
    if (has_vptr(type) || special(type, true) || constructor_template(type)) return true;
    for (Field *f = type->fields; f; f = f->next)
        if (f->initializer || needs_constructor(f->type, level + 1)) return true;
    return false;
}

// Local slots count down from the frame pointer. Globals use a symbol
// relocation followed by the byte offset of the complete subobject.
Node *Parser::stored_part(Type *type, int slot, Symbol *global, int offset) {
    Node *dest = node(VAR);
    if (!dest) return nullptr;
    if (global) {
        dest->symbol = global;
        dest->type = global->type;
        dest = node(MEMBER, dest);
        if (!dest) return nullptr;
        dest->value = offset;
    } else dest->value = slot - offset;
    dest->type = type;
    return dest;
}

Node *Parser::direct_base(Node *object, Field *field) {
    if (!object) return nullptr;
    Node *part = node(MEMBER, object);
    if (part) {
        part->type = field->type;
        part->value = field->offset;
        part->bits = field->bit_width ? field : nullptr;
        if (union_type(object->type)) part->variant = field;
        part->base_subobject = !field->name.length && field->type->kind == RECORD &&
                               object->type->kind == RECORD;
        if (field->context_index) {
            part->construction = context_word(construction_context(object), field->context_index);
            if (!part->construction) return nullptr;
        }
    }
    return part;
}

Node *Parser::base_action(Node *call_node) {
    if (!call_node) return nullptr;
    Type *owner = call_node->symbol->owner;
    if (owner->info && owner->info->virtuals) {
        Node *arg = call_node->left;
        if (!arg || arg->kind != ADDR || !arg->left || !arg->left->construction)
            return bad("missing base construction context");
        call_node->construction = arg->left->construction;
    }
    call_node->symbol = base_entry(unit, call_node->symbol);
    if (!call_node->symbol) return bad("cannot allocate base entry");
    return node(EXPR, call_node);
}

// Only a constructor whose first argument refers to its own class can
// suppress the implicit copy. A converting constructor alone cannot.
static bool transfer_parameter(Symbol *s) {
    Parameter *p = s->params->next;
    return p && p->reference && same_unqualified_type(s->owner, p->type->base) &&
           (!p->next || p->next->has_default);
}

// A user-provided default or converting constructor alone does not
// preclude trivial assignment. Exclude transfers requiring user code.
bool Parser::trivial_assignment(Type *type, int level) {
    if (level > 64 || type->read_only) return false;
    if (type->kind == ARRAY) return trivial_assignment(type->base, level + 1);
    if (type->kind != RECORD) return true;
    Token key = {TK_WORD, tok.at, "@aS", 3};
    if (has_vptr(type) || lookup(key, type) || special(type, false)) return false;
    for (Symbol *s = special(type, true); s; s = s->overload)
        if (transfer_parameter(s) && s->params->next->rvalue) return false;
    for (Field *f = type->fields; f; f = f->next)
        if (f->reference || !trivial_assignment(f->type, level + 1)) return false;
    return true;
}

// Copy subobjects in declaration order. Reference fields are stored as
// pointers and retain the original referent. Default initializers never run.
Node *Parser::copy_fields(Node *dest, Node *source, bool assign, int level) {
    if (level > 64) return bad("excessive member copy depth");
    Node *group = node(BLOCK);
    if (!group) return nullptr;
    Node **tail = &group->left;
    Type *type = dest->type;
    bool array = type->kind == ARRAY;
    int count = array ? type->size / type->base->size : 0;
    if (count > 1024) return bad("too many array elements in member copy");
    Field *field = lifetime_fields(type);
    bool install = !assign && has_vptr(type);
    for (int i = 0; array ? i < count : field || install; ++i) {
        if (install && (!field || field->name.length)) {
            *tail = install_table(type, dest);
            if (!*tail) return nullptr;
            tail = &(*tail)->next;
            install = false;
            if (!field) break;
        }
        Field item = {};
        if (array) {
            item.type = type->base;
            item.offset = i * type->base->size;
            field = &item;
        }
        if (field->sharing < 0 || (field->sharing > 0 && dest->base_subobject)) {
            field = field->next;
            continue;
        }
        if (assign && (field->reference || field->type->read_only))
            return bad("assignment deleted for reference or const member");
        if (field->rvalue && (!source->xvalue || source->type->read_only))
            return bad("copy deleted for rvalue reference member");
        Node *to = assign && field->sharing > 0 ? base_object(dest, field->type, true) : direct_base(dest, field);
        Node *from = field->sharing > 0 ? base_object(source, field->type, true) : direct_base(source, field);
        if (!to || !from) return nullptr;
        if (source->type->read_only && !field->mutable_field && !field->reference) {
            from->type = qualified_type(from->type, true);
            if (!from->type) return nullptr;
        }
        from->xvalue = source->xvalue;
        *tail = copy_part(to, from, assign, !array && !field->name.length, level + 1);
        if (!assign && field->sharing > 0) *tail = complete_action(dest, *tail);
        if (!*tail) return nullptr;
        tail = &(*tail)->next;
        field = field->next;
    }
    return group;
}

Node *Parser::copy_part(Node *dest, Node *source, bool assign, bool base, int level, bool converting) {
    if (!dest || !source) return nullptr;
    Type *type = dest->type;
    if (type->kind == RECORD) {
        if (!assign && !base && same_unqualified_type(type, source->type)) {
            if (source->kind == SEQUENCE && source->result_slot) {
                Node *init = node(INITIALIZE_INTO, source->left, dest);
                if (init) init->result_slot = source->result_slot;
                return init;
            }
            if (source->kind == CALL && !source->symbol->indirect_return) {
                // The ABI transports a trivially copyable result in registers.
                Node *store = node(ASSIGN, dest, source);
                if (!store) return nullptr;
                store->type = type;
                return node(EXPR, store);
            }
        }
        Token key = {TK_WORD, tok.at, "@aS", 3};
        Symbol *head = assign ? lookup(key, type) : special(type, true);
        for (Symbol *s = head; s; s = s->overload) {
            if (!transfer_parameter(s)) continue;
            Node *invoke = finish_call(head, dest, source, false, converting);
            if (!invoke) return nullptr;
            if (base && assign) invoke->virtual_slot = 0;
            return base && !assign ? base_action(invoke) : node(EXPR, invoke);
        }
    }
    if (type->kind == ARRAY || (type->kind == RECORD && !union_type(type))) {
        // A function returning a reference can have side effects. Bind its
        // result once even when an implicit copy visits multiple fields.
        // The implicit object pointer is fixed for this invocation. Reading
        // its initialized fields separately also supports [*this] during
        // construction without taking an address of the unfinished object.
        bool self = source->kind == DEREF && source->left->kind == VAR && !source->left->symbol &&
                    source->left->value == 8 && fn.symbol && fn.symbol->owner && !fn.symbol->is_static;
        if (!level && source->kind != VAR && !self) {
            Node *ptr = hidden(pointer(source->type));
            Node *addr = node(ADDR, source);
            if (!ptr || !addr) return nullptr;
            addr->type = ptr->type;
            Node *save = node(EXPR, binary(ASSIGN, ptr, addr));
            Node *once = node(DEREF, ptr);
            if (!save || !once) return nullptr;
            once->type = source->type;
            once->xvalue = !lvalue(source);
            save->next = copy_fields(dest, once, assign, level);
            return save->next ? node(BLOCK, save) : nullptr;
        }
        return copy_fields(dest, source, assign, level);
    }
    Node *store = node(ASSIGN, dest, source);
    if (!store) return nullptr;
    store->type = type;
    return node(EXPR, store);
}

// A parenthesized local name keeps its eligibility. Member access,
// dereference, calls and compound expressions create distinct nodes.
Node *Parser::return_input(Type *target, Node *value) {
    if (!value->automatic_name || !lvalue(value) || value->type->kind == ARRAY) return value;
    Symbol *ctor = special(target, true);
    if (value->type->kind == RECORD && base_offset(value->type, target) >= 0) {
        // Implicit moves of subobjects are suppressed by an explicit copy
        // constructor or destructor. A declared move still participates.
        bool implicit = !special(target, false);
        for (Symbol *s = ctor; s; s = s->overload) {
            if (!transfer_parameter(s)) continue;
            implicit = false;
            Parameter *p = s->params->next;
            if (!s->direct_only && p->rvalue && (!value->type->read_only || p->type->base->read_only)) {
                value->xvalue = true;
                return value;
            }
        }
        if (implicit && !value->type->read_only) value->xvalue = true;
        return value;
    }
    // Probe as an xvalue without changing the declaration, emitting a
    // constructor, or scheduling destruction. Access and deletion are
    // checked on the selected function, never reasons to retry.
    Node trial = *value;
    trial.xvalue = true;
    ConversionChoice choice = {};
    if (trial.type->kind == RECORD) {
        if (!class_choice(target, &trial, false, &choice) || choice.ambiguous)
            return state->error.message ? nullptr : value;
        if (choice.method) {
            if (choice.method->ref_qualifier == 'R') return value;
            value->xvalue = true;
            return apply_conversion(&choice, value);
        }
    }
    Generic *templates = constructor_template(target);
    if (!ctor && !templates) return value;
    Node object = {};
    object.kind = VAR;
    object.type = target;
    Symbol *signature = select_constructor(templates, ctor, &object, &trial, true, true);
    if (!signature) return state->error.message ? nullptr : value;
    Parameter *p = signature->params;
    if (p && (p->rvalue || (!p->reference && p->type->kind == RECORD))) value->xvalue = true;
    return value;
}

// Copy-initialize the function result before destroying any local objects.
// The incoming buffer is a real object location, including for small classes
// that cannot be transported in registers under the C++ ABI.
Node *Parser::return_object(Node *value) {
    Type *type = fn.symbol->type;
    Node *dest = fn.symbol->indirect_return ? node(RESULT_OBJECT) : hidden(type);
    if (!dest) return nullptr;
    dest->type = type;
    Symbol *ctor = special(type, true);
    Symbol *dtor = special(type, false);
    if (dtor && (dtor->deleted || !accessible(type, dtor->access)))
        return bad("unavailable destructor for function result");
    Node *init = nullptr;
    value = class_input(type, value, false);
    if (!value) return nullptr;
    if (value->type->kind == RECORD && base_offset(value->type, type) >= 0) {
        value = base_object(value, type);
        init = copy_part(dest, value, false, false, 0, true);
    } else if (ctor || constructor_template(type)) {
        init = constructor_args(ctor, dest, true, false, value, false, false);
    } else return bad("incompatible return type");
    if (!init) return nullptr;
    Node *result = dest;
    if (fn.symbol->indirect_return) {
        result = node(ADDR, dest);
        if (!result || !(result->type = pointer(type))) return nullptr;
    }
    Node *ret = node(RETURN, result, cleanup(nullptr));
    if (!ret) return nullptr;
    ret->third = init;
    ret->result_slot = dest->value;
    return ret;
}

// Merge constructor initializers by declaration number, or append the
// missing suffix of an aggregate. A slot/global names an actual object in
// storage. A receiver denotes a subobject reached through this or new.
Node *Parser::fill_defaults(Type *type, Node *object, Node *group, int slot, Symbol *global,
                       int offset, int skip, int level, bool list, bool constexpr_ctor) {
    if (!group || level > 64) return bad("excessive member initializer depth");
    if (union_type(type) && (skip || (object && group->left))) return group;
    if (union_type(type) && !list && !special(type, true)) {
        bool preset = false, deleted = false;
        for (Field *f = type->fields; f; f = f->next) {
            if (f->has_default) preset = true;
            if (needs_constructor(f->type, level + 1)) deleted = true;
        }
        if (deleted && !preset) return bad("union default constructor is deleted");
    }
    if (type->kind == MEMBER_POINTER) {
        Node *value = null_member(type);
        if (!value) return nullptr;
        if (!object) return init_value(type, slot, global, offset, value);
        Node *assign = node(ASSIGN, object, value);
        if (!assign) return nullptr;
        assign->type = type;
        return node(EXPR, assign);
    }
    bool array = type->kind == ARRAY;
    int count = array ? type->size / type->base->size : 0;
    if (array) {
        if (skip >= count) return group;
        if (!has_defaults(type) && !needs_constructor(type, level)) {
            if (reference_fields(type)) return bad("missing reference element initializer");
            return group;
        }
        if (count - skip > 1024) return bad("too many default-initialized array elements");
    }
    Node **link = &group->left;
    if (!object) while (*link) link = &(*link)->next;
    Field *field = lifetime_fields(type);
    if (!object && type->info && type->info->virtuals) {
        object = stored_part(type, slot, global, offset);
        if (!object) return nullptr;
    }
    bool install = has_vptr(type);
    for (int i = 0; array ? i < count : field || install; ++i) {
        // During the base constructor the base table is active. Switch
        // before evaluating even the first member initializer.
        if (install && (!field || field->name.length)) {
            Node *set = install_table(type, object ? object : stored_part(type, slot, global, offset));
            if (!set) return nullptr;
            set->next = *link;
            *link = set;
            link = &set->next;
            install = false;
            if (!field) break;
        }
        Field *f = field;
        if (field) field = field->next;
        if (i < skip || (f && (f->sharing < 0 || (f->sharing > 0 && object->base_subobject)))) continue;
        if (*link && (*link)->value == i + 1) {
            if (f && f->sharing > 0 && object->construction) {
                Node *prior = *link;
                Node *following = prior->next;
                prior->next = nullptr;
                *link = complete_action(object, prior);
                if (!*link) return nullptr;
                (*link)->value = i + 1;
                (*link)->next = following;
            }
            link = &(*link)->next;
            continue;
        }
        // An abstract class can never be responsible for constructing
        // a virtual base. It need not have a viable default initializer.
        if (f && f->sharing > 0 && abstract_object(type)) continue;
        Type *part = array ? type->base : f->type;
        int pos = array ? i * part->size : f->offset;
        bool base = f && !f->name.length;
        Symbol *ctor = special(part, true);
        bool preset = f && f->has_default;
        if (union_type(type) && !preset) continue;
        // Aggregate value-initialization can synthesize a null member
        // pointer. A C++17 constexpr constructor must initialize it itself
        // or use an in-class initializer before the body can run.
        if (constexpr_ctor && !preset && part->kind == MEMBER_POINTER)
            return bad("uninitialized constexpr member");
        if (preset && checking_defaults && same_type(checking_defaults, type))
            return bad("recursive default member initializer");
        // An in-class default argument can name a nested class before
        // the enclosing definition closes, but cannot use its defaults.
        if (preset && class_scope && !class_scope->size) {
            for (MemberAlias *m = unit->member_aliases; m; m = m->next)
                if (m->nested_class && m->owner == class_scope && m->info.type->name == type->name)
                    return bad("default member initializer required before end of enclosing class");
        }
        if (!preset && !has_defaults(part) && !needs_constructor(part, level + 1)) {
            if ((f && f->reference) || reference_fields(part)) return bad("missing reference member initializer");
            continue;
        }
        Node *dest = nullptr;
        if (object) {
            dest = base ? direct_base(object, f) : node(MEMBER, object);
            if (!dest) return nullptr;
            dest->type = part;
            dest->value = pos;
            dest->base_subobject = base;
            if (union_type(type)) dest->variant = f;
        }
        Node *init = nullptr;
        if (preset && f->initializer) {
            Node *self = object ? object : stored_part(type, slot, global, offset);
            if (!self) return nullptr;
            if (self->type->read_only) {
                self = node(MEMBER, self);
                if (!self) return nullptr;
                self->type = f->initializer->owner;
            }
            if (!dest) dest = direct_base(self, f);
            if (!dest) return nullptr;
            if (part->kind == ARRAY || part->kind == RECORD) {
                init = default_expression(f->initializer, self, dest);
            } else {
                Symbol *callback = f->initializer->callback;
                if (callback && global) {
                    if (!data_address(global, offset + pos, callback, 0)) return nullptr;
                    continue;
                }
                Node *value = callback ? function_address(callback) : default_expression(f->initializer, self);
                if (part->kind == POINTER && part->signature && !f->reference) value = scalar(value, part);
                // The definition already checked the initializer form. Replay
                // the enum conversion on the new object's scalar expression.
                if (enum_type(part)) value = enum_input(part, value);
                if (f->reference) value = member_reference(f, value);
                if (!value || !accepts(part, value)) return bad("invalid member initializer expression");
                Node *store = node(ASSIGN, dest, convert(part, value));
                if (!store || !store->right) return nullptr;
                store->type = part;
                init = node(EXPR, store);
            }
        } else if (preset) {
            if (global && f->referent) {
                if (!data_address(global, offset + pos, global, offset + f->referent->offset)) return nullptr;
                continue;
            }
            Node *value = nullptr;
            if (f->referent) {
                Node *source = object ? direct_base(object, f->referent) : node(VAR);
                if (!source) return nullptr;
                if (!object) {
                    source->type = f->referent->type;
                    source->value = slot - offset - f->referent->offset;
                }
                value = node(ADDR, source);
            } else if (method_pointer(part)) {
                value = null_member(part);
            } else {
                value = node(NUM);
                if (value) value->value = f->initial;
            }
            if (!value) return nullptr;
            value->type = part;
            if (!object) init = init_value(part, slot, global, offset + pos, value, union_type(type) ? f : nullptr);
            else {
                Node *assign = node(ASSIGN, dest, value);
                if (!assign) return nullptr;
                assign->type = part;
                init = node(EXPR, assign);
            }
        } else if (ctor || constructor_template(part)) {
            if (!dest) dest = stored_part(part, slot, global, offset + pos);
            if (!dest) return nullptr;
            Generic *templates = constructor_template(part);
            if (templates) ctor = select_constructor(templates, ctor, dest, nullptr, false);
            if (!ctor) return nullptr;
            Node *invoke = finish_call(ctor, dest, nullptr, false, false, templates != nullptr);
            if (!invoke) return nullptr;
            if (list && invoke->symbol->direct_only)
                return bad("omitted element selects an explicit constructor");
            init = base ? base_action(invoke) : node(EXPR, invoke);
        } else init = fill_defaults(part, dest, node(BLOCK), slot, global, offset + pos, 0, level + 1, list);
        if (f && f->sharing > 0) init = complete_action(object, init);
        if (!init) return nullptr;
        init->value = i + 1;
        init->next = *link;
        *link = init;
        link = &init->next;
    }
    return group;
}

bool Parser::schedule(Node *object, int level, bool base) {
    if (level > 64)
        return fail("object nesting limit exceeded");
    Type *type = object->type;
    if (type->kind == ARRAY && nontrivial(type->base, level + 1)) {
        if (type->size / type->base->size > 1024)
            return fail("unsupported nontrivial array construction");
        for (int i = 0; i < type->size; i += type->base->size) {
            Node *element = node(MEMBER, object);
            if (!element)
                return false;
            element->type = type->base;
            element->value = i;
            if (!schedule(element, level + 1))
                return false;
        }
    }
    if (type->kind != RECORD)
        return true;
    Symbol *dtor = special(type, false);
    // A user-defined destructor handles its own member cleanups.
    if (dtor) {
        if (!accessible(type, dtor->access, access_object(object)))
            return false;
        Node *invoke = call(dtor, object, true);
        if (!invoke) return false;
        Node *action = base ? base_action(invoke) : node(EXPR, invoke);
        if (!action)
            return false;
        action->next = cleanups;
        cleanups = action;
    } else {
        if (union_type(type)) return true;
        for (Field *f = lifetime_fields(type); f; f = f->next) {
            if (f->sharing < 0 || (base && f->sharing > 0) || !nontrivial(f->type, level + 1))
                continue;
            Node *field = direct_base(object, f);
            if (!field) return false;
            if (!schedule(field, level + 1, !f->name.length))
                return false;
        }
    }
    return true;
}

Node *Parser::prototype(Type *type, Token name) {
    for (Local *l = locals; l && l->scope == scope; l = l->next)
        if (same(l->name, name) && (!l->linkage || l->linkage->arity < 0))
            return bad("local object conflicts with function declaration");
    if (!declarator(type, name, nullptr, false, false, false, true, false, true))
        return nullptr;
    Local *entry = (Local *)temporary.alloc(sizeof(Local));
    if (!entry) return bad("out of memory");
    *entry = {name, type, 0, scope, locals, false, false, false, false, false, false, lookup(name), nullptr, nullptr, nullptr, nullptr};
    locals = entry;
    return node(BLOCK);
}

bool Parser::placeholder(bool *read_only, bool *vol) {
    Lexer save = lexer;
    Token first = tok;
    bool c = false, v = false;
    if (!qualifiers(&c, &v)) return false;
    if (!take("auto")) {
        lexer = save;
        tok = first;
        return false;
    }
    if (!qualifiers(&c, &v)) return false;
    if (v && !vol) return fail("volatile auto unsupported in this context");
    *read_only = c;
    if (vol) *vol = v;
    return true;
}

Type *Parser::deduce(Node *value, bool read_only, bool reference, bool star, bool vol) {
    if (!value) return nullptr;
    Type *type = value->type;
    if (reference && value->function_designator) return type->base;
    if (!reference && type->kind == ARRAY) type = pointer(type->base);
    if (!type || type->kind == VOID_TYPE || (star && type->kind != POINTER)) {
        fail("cannot deduce auto type");
        return nullptr;
    }
    if (star && (read_only || vol)) {
        Type *base = cv_type(type->base, read_only || type->base->read_only, vol || type->base->is_volatile);
        return base ? pointer(base) : nullptr;
    }
    return cv_type(type, read_only || (reference && type->read_only), vol || (reference && type->is_volatile));
}

// Resolve a reference conversion before deciding who owns a temporary.
// finish_call already represents a reference result as a glvalue.
Node *Parser::reference_input(Type *type, Node *value, bool rvalue, bool direct) {
    if (accepts(type, value)) return value;
    if (value->type->kind == RECORD) {
        ConversionChoice choice = {};
        if (conversion_method(value, type, direct, &choice, true, rvalue)) {
            if (choice.ambiguous) return bad("ambiguous reference conversion");
            return apply_conversion(&choice, value);
        }
    }
    if (!rvalue && !type->read_only) return value;
    if (type->kind == RECORD) return implicit_object(type, value);
    return value->type->kind == RECORD ? scalar(value, type, direct) : value;
}

Node *Parser::reference_address(Type *target, Node *value, bool rvalue) {
    Type *type = target->base;
    if (type->kind == FUNCTION_TYPE) {
        if (!value->function_designator || !same_type(type, value->type->base))
            return bad("expected a matching function reference");
        return value;
    }
    if (rvalue && lvalue(value)) return bad("rvalue reference cannot bind to an lvalue");
    if (!rvalue && type->is_volatile && (!lvalue(value) || value->bits))
        return bad("volatile lvalue reference requires an addressable lvalue");
    if (!retains_cv(type, value->type) &&
        (same_unqualified_type(type, value->type) || base_offset(value->type, type) >= 0))
        return bad("reference discards qualifiers");
    Type *source = pointer(value->type);
    if (!source) return nullptr;
    Node *address = nullptr;
    if (!value->bits && (lvalue(value) || ((rvalue || type->read_only) && value->xvalue)) && compatible(target, source)) {
        address = node(ADDR, value);
    } else if ((rvalue || type->read_only) && value->type->kind == RECORD && compatible(target, source)) {
        address = node(ADDR, value);
    } else if ((rvalue || type->read_only) &&
               ((type->kind < VOID_TYPE && value->type->kind < VOID_TYPE) ||
                ((type->kind == POINTER || type->kind == NULLPTR_TYPE || type->kind == MEMBER_POINTER) &&
                 accepts(type, value)))) {
        Node *slot = hidden(type);
        if (!slot) return nullptr;
        Node *init = init_value(type, slot->value, nullptr, 0, value);
        if (!init) return nullptr;
        address = node(TEMPORARY, init);
        if (address) address->value = slot->value;
    } else {
        return bad("reference requires a compatible lvalue");
    }
    if (address && address->kind == ADDR && type->kind == RECORD &&
        value->type->kind == RECORD && type->name != value->type->name) {
        address->left = base_object(value, type);
        if (!address->left) return nullptr;
    }
    if (address) address->type = target;
    return address;
}

Node *Parser::binding(Type *type, Token name, Node *value, bool reference, bool rvalue, int alignment, bool direct) {
    if (!type || !value) return nullptr;
    if (reference && !(value = reference_input(type, value, rvalue, direct))) return nullptr;
    // A class prvalue already occupies its final storage. A local binding
    // (including a lifetime-extending reference) owns its cleanup instead.
    Node *owner = temporary_owner(value);
    if (owner && (reference || (owner == value && !alignment))) {
        if (!schedule(owner->right, 0)) return nullptr;
        owner->third = nullptr;
        if (!reference) {
            if (!add_local(name, type, false, value->result_slot)) return nullptr;
            locals->barrier = true;
            return value->left;
        }
    }
    if (reference) {
        type = pointer(type);
        if (!type) return nullptr;
        value = reference_address(type, value, rvalue);
        if (!value) return nullptr;
    }
    if (!add_local(name, type, false, 0, alignment)) return nullptr;
    locals->reference = reference;
    locals->rvalue = rvalue;
    locals->barrier = true;
    if (type->kind == RECORD && nontrivial(type, 0)) {
        Node *object = stored_part(type, locals->slot, nullptr, 0);
        if (!object || !schedule(object, 0)) return nullptr;
    }
    return init_value(type, locals->slot, nullptr, 0, value);
}

Node *Parser::hidden(Type *type, int alignment) {
    if (!type || !type->size || fn.frame > 16777216 - type->size)
        return bad("invalid hidden object size");
    fn.frame = align_to(fn.frame + type->size, alignment ? alignment : type->align);
    Node *var = node(VAR);
    if (var) {
        var->type = type;
        var->value = fn.frame;
    }
    return var;
}

static bool initializer_list_type(Type *type) {
    const char *prefix = "std$initializer_list$";
    return type->kind == RECORD && type->name && type->name->length > strlen(prefix) &&
           !memcmp(type->name->text, prefix, strlen(prefix));
}

// Local lists own a read-only backing array for the enclosing frame.
// Copying a list copies just the pointer and size. Evaluate elements once,
// in source order, before publishing the descriptor.
Node *Parser::list_literal(Type *list, bool deferred) {
    if (!take("{")) return bad("expected an initializer list");
    Node *values = nullptr;
    if (!arguments(&values, "}")) return nullptr;
    return list_values(list, values, deferred);
}

Node *Parser::list_values(Type *list, Node *values, bool deferred) {
    if (!list) {
        Token name = {TK_WORD, tok.at, "std$initializer_list", 20};
        Generic *g = generic(name);
        if (!g || g->value_parameter || g->pack.length || g->second.length || g->alias_template)
            return bad("expected <initializer_list>");
        if (!values) return bad("cannot deduce an empty initializer list");
        Type *first = deduce(values, false, false, false);
        for (Node *v = values->next; v; v = v->next) {
            Type *next_type = deduce(v, false, false, false);
            if (!first || !next_type || !same_type(first, next_type))
                return bad("inconsistent initializer list deduction");
        }
        if (!first || !(list = instantiate(g, nullptr, nullptr, nullptr, first))) return nullptr;
    }
    Field *data = list->fields;
    if (!initializer_list_type(list) || !data || data->type->kind != POINTER ||
        !data->type->base->read_only || !data->next || data->next->type->kind != ULONG_TYPE ||
        data->next->next || data->offset != 0 || data->next->offset != 8 || list->size != 16)
        return bad("invalid initializer_list layout");
    Type *element = data->type->base;
    if (!element->size || nontrivial(element, 0) || element->kind == ARRAY)
        return bad("expected a complete trivial list element");
    int count = 0;
    for (Node *v = values; v; v = v->next)
        if (++count > (16777216 - fn.frame) / element->size) return bad("initializer list too large");
    if (deferred) {
        // The global auto probe needs only a type. Do not allocate a
        // backing array until the final destination has been declared.
        Node *literal = node(BLOCK, values);
        if (!literal) return nullptr;
        literal->type = list;
        literal->value = count;
        return literal;
    }
    fn.frame = align_to(fn.frame + count * element->size, element->align);
    int backing = fn.frame;
    Node *object = hidden(list), *group = node(BLOCK);
    if (!object || !group) return nullptr;
    Node **tail = &group->left;
    int offset = 0;
    while (values) {
        Node *v = values;
        values = v->next;
        v->next = nullptr;
        if (element->kind < SCOPED_ENUM && !list_integer(element, v))
            return bad("narrowing initializer list element");
        *tail = init_value(element, backing, nullptr, offset, v);
        if (!*tail) return nullptr;
        tail = &(*tail)->next;
        offset += element->size;
    }
    Node *start = node(NUM), *size = node(NUM);
    if (!start || !size) return nullptr;
    if (count) {
        start->kind = VAR;
        start->type = element;
        start->value = backing;
        start = node(ADDR, start);
        if (!start) return nullptr;
    }
    start->type = data->type;
    size->value = count;
    size->type = &ulong_type;
    *tail = init_value(data->type, object->value, nullptr, 0, start);
    if (!*tail) return nullptr;
    (*tail)->next = init_value(&ulong_type, object->value, nullptr, 8, size);
    if (!(*tail)->next) return nullptr;
    Node *result = node(TEMPORARY, group, size);
    if (result) {
        result->value = object->value;
        result->type = list;
    }
    return result;
}

// A static descriptor must never point into an activation record. Emit
// a private array and a target relocation, including for inline variables.
Node *Parser::store_list(Node *literal, Symbol *storage, int offset) {
    if (!literal || literal->kind != BLOCK) return bad("expected a braced static list");
    Type *element = literal->type->fields->type->base;
    int count = (int)literal->value;
    if (count) {
        if (element->kind == RECORD) return bad("expected scalar static list elements");
        Symbol *array = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
        Type *type = (Type *)unit->persistent.alloc(sizeof(Type));
        if (!array || !type) return bad("out of memory");
        *type = {ARRAY, count * element->size, element->align, element, nullptr, nullptr, nullptr, true, false, nullptr, nullptr, nullptr, count, nullptr};
        array->name = {TK_WORD, tok.at, "$list", 5};
        array->link_name = ".Llist";
        array->type = type;
        array->defined = array->internal = true;
        array->arity = -1;
        array->offset = (unit->data.size + type->align - 1) & ~(size_t)(type->align - 1);
        array->size = type->size;
        if (!unit->data.resize(array->offset + array->size)) return bad("static list too large");
        array->next = unit->symbols;
        unit->symbols = array;
        if (storage->constant_object && !offset && initializer_list_type(storage->type) &&
            element->kind < VOID_TYPE) {
            array->constant_object = (ConstantObject *)unit->persistent.alloc(sizeof(ConstantObject));
            if (!array->constant_object) return bad("out of memory");
            storage->constant_object->elements = array->constant_object;
            array->constant_object->array_symbol = array;
            array->constant_object->count = count;
            storage->constant_object->count = count;
        }
        int pos = 0;
        for (Node *v = literal->left; v; v = v->next) {
            if (element->kind < SCOPED_ENUM && !list_integer(element, v))
                return bad("narrowing initializer list element");
            if (!init_value(element, 0, array, pos, v)) return nullptr;
            pos += element->size;
        }
        if (!data_address(storage, offset, array, 0)) return nullptr;
    }
    Node *size = node(NUM);
    if (!size) return nullptr;
    size->type = &ulong_type;
    size->value = count;
    return init_value(&ulong_type, 0, storage, offset + 8, size);
}

// For ranges, unqualified begin/end are looked up only through the
// associated namespace. An unrelated global function must not be used.
Symbol *Parser::range_function(Type *type, Token name) {
    for (ScopeName *s = names; s; s = s->next) {
        if (!same(s->qualified, *type->name)) continue;
        for (ScopeName *f = names; f; f = f->next)
            if (same(f->area, s->area) && same(f->spelling, name)) return lookup(f->qualified);
        return nullptr;
    }
    return lookup(name);
}

// Bind the range once, then materialize begin and end in that order.
// C++17 allows the iterator and sentinel to have different types.
Node *Parser::range_element(Node *loop, Node *range, Node *group) {
    if (!range) return nullptr;
    // The hidden range reference outlives every per-iteration binding.
    if (range->kind == SEQUENCE && range->result_slot) {
        if (!schedule(range->right, 0)) return nullptr;
        range->third = nullptr;
    }
    Type *iterator = nullptr;
    Node *start = range, *finish = nullptr;
    Node **tail = &group->left;
    if (range->type->kind == ARRAY) {
        Type *element = range->type->base;
        if (range->type->read_only) element = qualified_type(element, true);
        iterator = pointer(element);
    } else if (range->type->kind == RECORD) {
        Token first = {TK_WORD, tok.at, "begin", 5};
        Token last = {TK_WORD, tok.at, "end", 3};
        bool methods = member_owner(range->type, first) && member_owner(range->type, last);
        Symbol *open = methods ? member_symbol(range->type, first) : range_function(range->type, first);
        Symbol *close_range = methods ? member_symbol(range->type, last) : range_function(range->type, last);
        if (!open || !close_range || open->arity < 0 || close_range->arity < 0)
            return bad("range requires callable begin and end");
        Type *holder = pointer(range->type);
        Node *slot = hidden(holder), *address = node(ADDR, range);
        if (!slot || !address) return nullptr;
        address->type = holder;
        *tail = init_value(holder, slot->value, nullptr, 0, address);
        if (!*tail) return nullptr;
        tail = &(*tail)->next;
        Node *object = node(DEREF, slot);
        if (!object) return nullptr;
        object->type = range->type;
        start = finish_call(open, methods && !open->is_static ? object : nullptr, methods ? nullptr : object);
        if (!start) return nullptr;
        finish = finish_call(close_range, methods && !close_range->is_static ? object : nullptr, methods ? nullptr : object);
        if (!finish) return nullptr;
        iterator = deduce(start, false, false, false);
    } else return bad("range requires an array or record");

    Type *sentinel = finish ? deduce(finish, false, false, false) : iterator;
    if (!iterator || !sentinel || (iterator->kind != RECORD &&
        (iterator->kind != POINTER || !iterator->base->size || iterator->signature)))
        return bad("expected an iterator object or pointer");
    Node *begin = hidden(iterator), *end = hidden(sentinel);
    if (!begin || !end) return nullptr;
    if (!finish) {
        Node *count = node(NUM);
        if (!count) return nullptr;
        count->value = range->type->size / iterator->base->size;
        finish = binary(ADD, begin, count);
    }
    *tail = init_value(iterator, begin->value, nullptr, 0, start);
    if (!*tail) return nullptr;
    tail = &(*tail)->next;
    *tail = init_value(sentinel, end->value, nullptr, 0, finish);
    if (!*tail) return nullptr;
    if (!schedule(begin, 0) || !schedule(end, 0)) return nullptr;
    // Each use owns its argument links and ABI slots. Only storage is shared.
    Node *step = stored_part(iterator, begin->value, nullptr, 0);
    Node *read = stored_part(iterator, begin->value, nullptr, 0);
    if (!step || !read) return nullptr;
    Node *condition = operator_call("@ne", begin, end);
    if (!condition && !state->error.message) condition = binary(NE, begin, end);
    loop->right = scalar(condition, &bool_type, true);
    if (!loop->right || loop->right->type->kind == VOID_TYPE || loop->right->type->kind == SCOPED_ENUM)
        return bad("invalid range comparison");
    if (iterator->kind == RECORD) {
        loop->third = increment_method(step, 1, false);
        if (!loop->third) return nullptr;
        Node *item = operator_call("@ml", read);
        return item && item->type->kind != VOID_TYPE ? item : bad("iterator cannot be dereferenced");
    }
    loop->third = node(PREINC, step);
    if (!loop->third) return nullptr;
    loop->third->value = 1;
    loop->third->type = iterator;
    Node *item = node(DEREF, read);
    if (item) item->type = iterator->base;
    return item;
}

// Only a fixed subobject path can be kept across top-level arena resets.
// The same path supplies the addend for a reference's ELF relocation.
static Symbol *static_subobject(Node *source, int *offset) {
    while (source && source->kind == MEMBER) {
        *offset += source->value;
        source = source->left;
    }
    return source && source->kind == VAR ? source->symbol : nullptr;
}

Node *Parser::reference_initializer(Type *expected) {
    bool equal = take("=");
    bool braces = take("{");
    if (!equal && !braces) return bad("static reference requires an initializer");
    Node *value = expr(1, expected);
    if (!value) return nullptr;
    if (braces) {
        take(",");
        if (!expect("}", "expected end of reference initializer")) return nullptr;
    }
    return value;
}

bool Parser::global_reference(Type *target, Token name, Node *value, bool internal, Type *owner, int access, bool shared, bool required) {
    Symbol *prior = lookup(name, owner);
    if (!value || !lvalue(value) || (prior && (!prior->object_reference || prior->defined)))
        return fail("expected distinct global reference to an lvalue");
    Node *address = reference_address(target, value);
    int offset = 0;
    Symbol *object = address && address->kind == ADDR ? static_subobject(address->left, &offset) : nullptr;
    // A reference initialized from a previous address slot must load it
    // after its initializer runs. It cannot become a constant relocation.
    if (!object) {
        if (required || shared || owner || !address || address->kind != ADDR ||
            address->left->kind != DEREF || address->left->left->kind != VAR ||
            !address->left->left->symbol || !address->left->left->symbol->object_reference)
            return fail("expected static object or subobject");
        address = address->left->left;
    }
    bool member = owner != nullptr;
    if (!declarator(target, name, owner, member && !prior, access, internal, false, false, false, false,
                    shared, false, false, false, member, false, false, address, nullptr, 0, false, true)) return false;
    Symbol *sym = lookup(name, owner);
    if (!sym) return fail("missing global reference");
    sym->object_reference = true;
    sym->bound_object = object;
    sym->bound_offset = offset;
    sym->bound_variant = value->variant;
    sym->bound_mutable = value->mutable_member;
    // Flattening the relocation must not make an inactive enclosing
    // variant readable through a reference to one of its scalar fields.
    if (object && object->constant_object) {
        Node *part = address->left;
        while (part->kind == MEMBER) {
            if (part->mutable_member || (part->variant && !object->constant_object->selected(offset, part->variant)))
                sym->bound_inactive = true;
            offset -= part->value;
            part = part->left;
        }
        if (!part->constant_object) sym->bound_inactive = true;
    }
    return member || semi();
}

// Unnamed padding can occupy storage without contributing binding names.
static bool binding_fields(Type *type) {
    for (Field *f = type->fields; f; f = f->next)
        if (f->name.length || binding_fields(f->type)) return true;
    return false;
}

bool Parser::name_binding(Symbol *storage, Local *list, bool internal) {
    int count = 0;
    for (Local *l = list; l; l = l->next) ++count;
    Token *parts = (Token *)temporary.alloc(sizeof(Token) * count);
    if (!parts) return fail("out of memory");
    int index = 0;
    for (Local *l = list; l; l = l->next) {
        Token part = l->name;
        if (area.length) {
            ScopeName *s = names;
            while (s && !same(s->qualified, part)) s = s->next;
            if (!s || !same(s->area, area)) return fail("invalid structured binding scope");
            part = s->spelling;
        }
        parts[index++] = part;
    }
    storage->link_name = binding_linkage(&unit->persistent, area, parts, count);
    storage->internal = unnamed_scope || internal;
    return storage->link_name || fail("out of memory");
}

// Only a complete specialization with a member named value opts in.
// Once selected, an invalid size or element is a diagnostic, even if the
// class also happens to have the right number of public fields.
Symbol *Parser::tuple_size_member(Type *type) {
    Token name = {TK_WORD, tok.at, "std$tuple_size", 14};
    Generic *g = generic(name);
    if (!g || g->value_parameter || g->second.length || g->pack.length || g->alias_template)
        return nullptr;
    Type *size = instantiate(g, nullptr, nullptr, nullptr, type);
    if (!size || !size->size) return nullptr;
    Token value = {TK_WORD, tok.at, "value", 5};
    Type *owner = member_owner(size, value);
    if (!owner) return nullptr;
    Symbol *member = lookup(value, owner);
    if (!member || !member->is_static || member->arity >= 0 || member->type->kind >= FLOAT_TYPE ||
        !member->constant_value || *member->constant_value < 0) {
        fail("expected nonnegative constant tuple_size::value");
        return nullptr;
    }
    if (!check_base(size, owner, size) || !accessible(owner, member->access, size)) return nullptr;
    return member;
}

Node *Parser::tuple_get(Node *object, int index) {
    Token get = {TK_WORD, tok.at, "get", 3};
    Type *type = object->type;
    Type *owner = member_owner(type, get);
    if (state->error.message) return nullptr;
    for (Generic *m = member_template(owner, get); m; m = m->next) {
        if (m->owner->name != owner->name || !same(m->name, get) || !m->value_parameter) continue;
        Node *base = base_object(object, owner);
        return base ? member_template_call(m, base, index) : nullptr;
    }
    // A specialization's internal key has no namespace entry of its
    // own. Its primary template supplies the associated namespace.
    Token associated = *type->name;
    for (ClassArguments *a = unit->class_arguments; a; a = a->next) {
        if (!same(a->key, associated)) continue;
        associated = a->primary;
        break;
    }
    // Free get is found via ADL only, independently of the caller's scope.
    for (ScopeName *s = names; s; s = s->next) {
        if (!same(s->qualified, associated)) continue;
        ScopeName *f = names;
        while (f && (!same(f->area, s->area) || !same(f->spelling, get))) f = f->next;
        if (!f) return bad("missing get in associated namespace");
        get = f->qualified;
        break;
    }
    Generic *g = generic(get, true);
    if (!g || g->variable) return bad("missing get for structured binding");
    return template_call(g, nullptr, nullptr, index, object);
}

// Each namespace binding has a data symbol holding the result address.
// Scalar prvalues need separate static storage, since the initializer's
// stack disappears before the next element (or main) can use the result.
bool Parser::global_tuple_element(Token name, Alias *element, Node *value, bool rv) {
    if (lookup(name) || enumerator(name) || record(name)) return fail("conflicting namespace binding");
    Type *target = pointer(element->type);
    if (!target) return false;
    if (!lvalue(value) && !value->xvalue) {
        if ((!rv && !element->type->read_only) || element->type->kind >= VOID_TYPE ||
            !accepts(element->type, value)) return fail("unsupported static tuple temporary");
        Symbol *temp = static_storage(element->type, false);
        if (!temp || !dynamic_initializer(temp, value)) return false;
        value = node(VAR);
        if (!value) return false;
        value->type = temp->type;
        value->symbol = temp;
        value->xvalue = rv;
    }
    Node *address = reference_address(target, value, rv);
    if (!address || address->kind != ADDR) return fail("expected static tuple element address");
    bool prior = global_expression;
    bool ok = declarator(target, name, nullptr, false, 0, false, false, false, false,
                         false, false, false, false, false, false, false, false, address);
    global_expression = prior;
    if (!ok) return false;
    Symbol *slot = lookup(name);
    if (!slot) return fail("missing tuple element storage");
    slot->object_reference = true;
    slot->tuple_binding = true;
    slot->tuple_reference = element->reference;
    slot->tuple_rvalue = element->rvalue;
    return true;
}

Node *Parser::tuple_bindings(Type *type, Node *object, bool as_lvalue, Local *list, Symbol *size) {
    int count = 0;
    for (Local *l = list; l; l = l->next) ++count;
    if (count != *size->constant_value) return bad("structured binding count differs from tuple_size");
    Token name = {TK_WORD, tok.at, "std$tuple_element", 17};
    Generic *g = generic(name);
    if (!g || !g->value_parameter || !g->second.length || !g->value_type ||
        g->value_type->kind >= FLOAT_TYPE || g->alias_template)
        return bad("expected indexed tuple_element template");
    Token key = {TK_WORD, tok.at, "type", 4};
    Node *block = node(BLOCK);
    if (!block) return nullptr;
    Node **tail = &block->left;
    int index = 0;
    for (Local *l = list; l; l = l->next) {
        FunctionBinding args = {};
        args.value_type = g->value_type;
        if (narrowed(args.value_type, index) != index) return bad("tuple_element index out of range");
        args.value = index;
        args.second = type;
        Type *element = instantiate(g, nullptr, nullptr, nullptr, nullptr, &args);
        if (!element) return nullptr;
        Type *owner = member_owner(element, key);
        MemberAlias *alias = member_alias(owner, key);
        if (!alias) return bad("missing tuple_element::type");
        if (!check_base(element, owner, element) || !accessible(owner, alias->access, element)) return nullptr;
        // Each call gets a distinct expression for the same hidden object.
        Node *view = node(MEMBER, object);
        if (!view) return nullptr;
        view->type = type;
        view->xvalue = !as_lvalue;
        Node *value = tuple_get(view, index);
        if (!value) return nullptr;
        bool rv = !lvalue(value) && (!alias->info.reference || alias->info.rvalue);
        if (!fn.symbol) {
            if (!global_tuple_element(l->name, &alias->info, value, rv)) return nullptr;
        } else {
            *tail = binding(alias->info.type, l->name, value, true, rv);
            if (!*tail) return nullptr;
            locals->structured = true;
            locals->structured_reference = alias->info.reference;
            locals->rvalue = alias->info.rvalue;
            tail = &(*tail)->next;
        }
        ++index;
    }
    return block;
}

Node *Parser::decompose(Node *loop, bool reference, bool read_only, bool forwarding, Node **iteration_stop, int alignment) {
    bool global = !fn.symbol;
    Local *names_list = nullptr;
    Local **last = &names_list;
    do {
        if (!identifier() || (global && !qualify())) return bad("expected structured binding name");
        for (Alias *a = aliases; a; a = a->next)
            if (a->function == fn.symbol && a->scope == scope && same(a->name, tok))
                return bad("structured binding conflicts with type");
        Local *entry = (Local *)temporary.alloc(sizeof(Local));
        if (!entry) return bad("out of memory");
        entry->name = tok;
        *last = entry;
        last = &entry->next;
        next();
    } while (take(","));
    if (!expect("]", "expected ']'")) return nullptr;
    bool range = loop && take(":");
    bool paren = !range && take("(");
    bool braces = !range && !paren && take("{");
    if (!range && !paren && !braces && !expect("=", "expected structured binding initializer")) return nullptr;
    Node *group = node(BLOCK);
    if (!group) return nullptr;
    Node *source = expr();
    if (!source || (paren && !close())) return nullptr;
    if (braces) {
        take(",");
        if (!expect("}", "expected one structured binding initializer")) return nullptr;
    }
    if (range) {
        source = range_element(loop, source, group);
        *iteration_stop = cleanups;
    }
    if (!source || (!lvalue(source) && source->type->kind != RECORD))
        return bad("expected array or record object");
    if (!lvalue(source) && reference && !read_only && !forwarding)
        return bad("cannot bind mutable lvalue reference to temporary");
    if (forwarding && read_only && lvalue(source))
        return bad("cannot bind const rvalue reference to lvalue");
    Type *type = source->type;
    if (alignment && alignment < type->align) return bad("alignment weaker than natural alignment");
    bool array = type->kind == ARRAY;
    if (!array && type->kind != RECORD) return bad("cannot decompose scalar");
    if (union_type(type)) return bad("cannot decompose a union");
    Node *bindings = node(BLOCK);
    if (!bindings) return nullptr;
    Node **tail = &bindings->left;
    Node *object = nullptr;
    Symbol *backing = nullptr;
    int start = 0;
    if (global) {
        if (reference_fields(type)) return bad("unsupported static reference fields");
        if (reference && lvalue(source)) {
            backing = static_subobject(source, &start);
            if (!backing) return bad("expected static object for structured reference");
            Type *target = pointer(type);
            Symbol *slot = target ? static_storage(target, false) : nullptr;
            if (!slot || !name_binding(slot, names_list, false) ||
                !data_address(slot, 0, backing, start)) return nullptr;
        } else {
            if (nontrivial(type, 0)) return bad("unsupported nontrivial static binding");
            backing = static_storage(type, false, alignment);
            if (!backing || !name_binding(backing, names_list, read_only && !reference)) return nullptr;
            Node *dest = node(VAR);
            if (!dest) return nullptr;
            dest->type = type;
            dest->symbol = backing;
            Node *copy = node(ASSIGN, dest, source);
            if (!copy) return nullptr;
            copy->type = type;
            if (!lifetime_function(backing, node(EXPR, copy), false)) return nullptr;
        }
        object = stored_part(type, 0, backing, start);
        *tail = node(BLOCK);
    } else if (!alignment && source->kind == SEQUENCE && source->result_slot) {
        object = source->right;
        *tail = source->left;
        if (!schedule(object, 0)) return nullptr;
    } else if (reference) {
        Type *ptr = pointer(type);
        Node *storage = hidden(ptr), *address = node(ADDR, source);
        if (!storage || !address) return nullptr;
        address->type = ptr;
        *tail = init_value(ptr, storage->value, nullptr, 0, address);
        object = node(DEREF, storage);
        if (object) object->type = type;
    } else {
        object = hidden(type, alignment);
        if (!object) return nullptr;
        if (nontrivial(type, 0)) {
            *tail = copy_part(object, source, false, false, 0);
            if (!*tail || !schedule(object, 0)) return nullptr;
        } else {
            if (copies_reference(type, source)) return bad("copy deleted for rvalue reference member");
            Node *copy = node(ASSIGN, object, source);
            if (!copy) return nullptr;
            copy->type = type;
            *tail = node(EXPR, copy);
        }
    }
    if (!object || !*tail) return nullptr;
    tail = &(*tail)->next;
    // The bundled tuple stores each element followed by the remaining
    // tuple. Only unwrap that primary, never an unrelated two-field class.
    bool tuple = false;
    if (!array) {
        for (ClassArguments *a = unit->class_arguments; a; a = a->next) {
            if (!same(a->key, *type->name)) continue;
            tuple = matches(a->primary, "std$tuple") && a->has_pack;
            break;
        }
    }
    if (!array && !tuple) {
        Type *subject = qualified_type(type, read_only || (reference && type->read_only));
        if (!subject) return nullptr;
        Symbol *size = tuple_size_member(subject);
        if (state->error.message) return nullptr;
        if (size) {
            bool as_lvalue = reference && (!forwarding || lvalue(source));
            *tail = tuple_bindings(subject, object, as_lvalue, names_list, size);
            if (!*tail) return nullptr;
            if (!range) return semi() ? bindings : nullptr;
            loop->fourth = bindings;
            return group;
        }
    }
    Type *declaring = type;
    Field *field = type->fields;
    int offset = 0;
    while (field && !field->name.length) {
        Field *data = nullptr;
        while (field && !field->name.length) {
            if (binding_fields(field->type)) {
                if (data) return bad("structured binding has multiple data-bearing bases");
                data = field;
            }
            field = field->next;
        }
        if (!data) break;
        if (field) return bad("structured binding mixes derived and inherited fields");
        declaring = data->type;
        offset += data->offset;
        field = declaring->fields;
    }
    for (Field *f = field; f; f = f->next)
        if (anonymous_union(f)) return bad("cannot decompose a class with an anonymous union");
    for (Local *l = names_list; l; l = l->next) {
        if (array ? offset >= type->size : !field) return bad("too many structured binding names");
        if (!array && (!check_base(type, declaring, type) ||
                       !accessible(declaring, field->access, type))) return nullptr;
        Node *part = node(MEMBER, object);
        if (!part) return nullptr;
        part->type = array ? type->base : field->type;
        part->value = array ? offset : offset + field->offset;
        bool ref_member = field && field->reference;
        if (ref_member) {
            // A const containing object does not make its referent const.
            part = node(DEREF, part);
            if (!part) return nullptr;
            part->type = field->type->base;
        } else if ((!field || !field->mutable_field) && (read_only || (reference && type->read_only)))
            part->type = qualified_type(part->type, true);
        else if (array && !reference)
            part->type = qualified_type(part->type, false);
        if (!part->type) return nullptr;
        if (global) {
            if (lookup(l->name) || enumerator(l->name) || record(l->name))
                return bad("conflicting namespace binding");
            Symbol *entry = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
            if (!entry) return bad("out of memory");
            entry->name = l->name;
            entry->arity = -1;
            entry->defined = true;
            entry->type = part->type;
            entry->bound_object = backing;
            entry->bound_offset = start + part->value;
            entry->bound_bits = field && field->bit_width ? field : nullptr;
            entry->next = unit->bindings;
            unit->bindings = entry;
        } else {
            *tail = binding(part->type, l->name, part, true);
            if (!*tail) return nullptr;
            locals->structured = true;
            locals->bits = field && field->bit_width ? field : nullptr;
            // The hidden reference is constant only when it denotes a
            // fixed subobject of a constexpr object with static storage.
            if (reference && field && !field->mutable_field && !ref_member &&
                part->type->kind < VOID_TYPE && source->kind == VAR &&
                source->symbol && source->symbol->is_constexpr && source->constant_object) {
                Node query = *part;
                query.left = source;
                query.bits = locals->bits;
                int64_t *known = (int64_t *)temporary.alloc(sizeof(int64_t));
                if (!known) return bad("out of memory");
                if (evaluate(&query, known)) locals->constant_value = known;
            }
            locals->structured_reference = ref_member;
            locals->rvalue = ref_member && field->rvalue;
            tail = &(*tail)->next;
        }
        if (array) offset += part->type->size;
        else if (tuple) {
            Field *rest = field->next;
            if (!matches(field->name, "__tc_head") || !rest || rest->next ||
                !matches(rest->name, "__tc_tail") || rest->type->kind != RECORD)
                return bad("incompatible tuple storage");
            offset += rest->offset;
            field = rest->type->fields;
        } else field = field->next;
    }
    if (array ? offset != type->size : field != nullptr)
        return bad("too few structured binding names");
    if (!range) return semi() ? bindings : nullptr;
    loop->fourth = bindings;
    return group;
}

// Both the byte offset and the enclosing ELF section must satisfy the
// declaration. A stricter object alignment never changes array stride.
static size_t data_offset(Unit *unit, Type *type, int alignment) {
    if (!alignment) alignment = type->align;
    if (alignment > unit->data_alignment) unit->data_alignment = alignment;
    return (unit->data.size + alignment - 1) & ~(size_t)(alignment - 1);
}

// The normal return path only reads the first word. Weak linkage lets
// separately compiled objects share a single exception channel.
Symbol *exception_storage(Unit *unit) {
    if (unit->exceptions) return unit->exceptions;
    Symbol *s = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
    if (!s) return nullptr;
    s->name = {TK_WORD, {}, "$eh1", 4};
    s->link_name = "__tinycpp_exception_state_v1";
    s->defined = s->is_inline = true;
    s->arity = -1;
    s->type = &ulong_type;
    s->offset = data_offset(unit, &ulong_type, 8);
    s->size = 16;
    if (!unit->data.resize(s->offset + s->size)) return nullptr;
    s->next = unit->symbols;
    unit->symbols = s;
    unit->exceptions = s;
    return s;
}

// An anonymous union introduces names, but occupies exactly one object.
// Namespace members refer to the same internal symbol. Automatic members
// alias the same frame position and all disappear at the end of the block.
bool Parser::union_bindings(Type *type, bool persistent, int alignment) {
    if (!type->fields || !type->size) return fail("empty anonymous union");
    for (Symbol *method = unit->symbols; method; method = method->next)
        if (method->owner == type) return fail("anonymous union requires non-static data members");
    Symbol *backing = nullptr;
    int slot = 0;
    if (persistent) {
        if (fn.symbol) ++static_index;
        backing = static_storage(type, false, alignment);
        if (!backing) return false;
    } else {
        Token hidden = {};
        if (!add_local(hidden, type, false, 0, alignment)) return false;
        slot = locals->slot;
    }
    for (Field *f = type->fields; f; f = f->next) {
        if (!f->name.length || f->access || f->reference || f->bit_width || f->has_default || f->type->read_only ||
            (f->type->kind >= VOID_TYPE && f->type->kind != POINTER && !scalar_array(f->type)))
            return fail("expected public scalar or array in anonymous union");
        if (fn.symbol) {
            if (!add_local(f->name, f->type, false, slot, 0, backing)) return false;
            continue;
        }
        Token saved = tok;
        tok = f->name;
        if (!qualify()) return false;
        Token name = tok;
        tok = saved;
        if (lookup(name) || enumerator(name) || alias(name) || generic(name))
            return fail("conflicting anonymous union member");
        Symbol *alias = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
        if (!alias) return fail("out of memory");
        alias->name = name;
        alias->type = f->type;
        alias->arity = -1;
        alias->defined = true;
        alias->bound_object = backing;
        alias->next = unit->bindings;
        unit->bindings = alias;
    }
    return semi();
}

// Each declaration gets a stable key within its enclosing function.
// Copies of an inline definition must share both storage and guard.
Symbol *Parser::static_storage(Type *type, bool guard, int alignment) {
    if (alignment && alignment < type->align) {
        fail("alignment weaker than natural alignment");
        return nullptr;
    }
    Symbol *s = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
    if (!s) {
        fail("out of memory");
        return nullptr;
    }
    char digits[16];
    integer_key(fn.symbol ? static_index : ++unit->unnamed_count, digits);
    Token prefix = {TK_WORD, tok.at, guard ? "$guard" : "$local", 6};
    const char *container = fn.symbol ? fn.symbol->link_name : "$binding";
    Token owner = {TK_WORD, tok.at, container, strlen(container)};
    Token suffix = {TK_WORD, tok.at, digits, 16};
    if (!combine(&s->name, prefix, owner) || !combine(&s->name, s->name, suffix)) return nullptr;
    s->link_name = s->name.text;
    s->type = type;
    s->arity = -1;
    s->defined = true;
    s->is_inline = fn.symbol && !fn.symbol->internal && (fn.symbol->is_inline || instantiating);
    s->internal = !s->is_inline;
    s->offset = data_offset(unit, type, alignment);
    s->size = type->size;
    if (!unit->data.resize(s->offset + s->size)) {
        fail("data section too large");
        return nullptr;
    }
    s->next = unit->symbols;
    unit->symbols = s;
    return s;
}

// Build the same actions as for an automatic object, then serialize
// its fields. No automatic slot, guard, or startup function is emitted.
bool Parser::constant_definition(Symbol *storage, Node *value, ClassInit *parsed) {
    Type *type = storage->type;
    int saved_frame = fn.frame;
    Node *stop = cleanups;
    Node *dest = hidden(type);
    if (!dest) return false;
    Symbol *ctor = special(type, true);
    Node *init = nullptr;
    if (parsed) init = init_class(dest, parsed);
    else if (value) init = init_value(type, dest->value, nullptr, 0, value);
    else if (ctor || constructor_template(type)) init = construct(ctor, dest, take("="));
    else if (take("=") || is("{")) init = initializer(type, dest->value, nullptr, 0, 0);
    else if (needs_constructor(type, 0) || has_defaults(type))
        init = fill_defaults(type, nullptr, node(BLOCK), dest->value);
    else if (!type->fields && !union_type(type)) init = node(BLOCK);
    cleanups = stop;
    fn.frame = saved_frame;
    storage->constant_object = constant_record(&unit->persistent, init, dest->value, storage);
    if (!storage->constant_object ||
        !storage->constant_object->write_data(unit->data.data + storage->offset, type, 0))
        return fail("expected constant construction");
    for (ConstantCell *c = storage->constant_object->fields; c; c = c->next) {
        if (c->callback && !method_data(storage, c->slot, c->callback, c->value)) return false;
        if (!c->array) continue;
        Symbol *source = c->array->root_array()->array_symbol;
        Type *range = c->array->array_type ? c->array->array_type : source->type;
        int stride = range->kind == ARRAY ? range->base->size : range->size;
        if (!data_address(storage, c->slot, source, c->array->row_offset + (int)c->value * stride))
            return false;
    }
    if (type->kind == ARRAY) {
        storage->constant_object->array_type = type;
        storage->constant_object->count = type->extent;
    }
    return true;
}

// A guard only controls construction. A type with a nontrivial destructor
// also needs registration in the dynamic order of completed initializers.
bool Parser::static_destructor(Type *type, int depth) {
    if (depth > 64) return true;
    if (type->kind == ARRAY) return static_destructor(type->base, depth + 1);
    if (type->kind != RECORD) return false;
    Symbol *dtor = special(type, false);
    if (dtor && (!dtor->defaulted || dtor->deleted || dtor->defaulted_late || dtor->virtual_slot)) return true;
    for (Field *f = type->fields; f; f = f->next)
        if (static_destructor(f->type, depth + 1)) return true;
    return false;
}

Node *Parser::guarded_static(Node *action) {
    if (!action) return nullptr;
    Node *guard = node(VAR);
    if (!guard) return nullptr;
    guard->type = &int_type;
    guard->symbol = static_storage(&int_type, true);
    return guard->symbol ? node(STATIC_INIT, guard, action) : nullptr;
}

Node *Parser::static_record(Symbol *storage, Node *value) {
    Type *type = storage->type;
    if (abstract_object(type)) return bad("cannot instantiate an abstract class");
    if (static_destructor(type, 0)) return bad("unsupported static local destructor");
    Node *object = node(VAR);
    if (!object) return nullptr;
    object->type = type;
    object->symbol = storage;
    Node *stop = cleanups;
    Node *action = nullptr;
    Symbol *ctor = special(type, true);
    if (value) {
        if (!same_unqualified_type(type, value->type)) return bad("invalid static copy");
        action = copy_part(object, value, false, false, 0);
    } else if (ctor || constructor_template(type)) {
        action = construct(ctor, object, take("="));
    } else if (take("=") || is("{")) {
        // A trivial aggregate can be assembled in a frame slot. A direct
        // constructor above must instead observe the final value of this.
        if (nontrivial(type, 0) || reference_fields(type)) return bad("unsupported static aggregate initializer");
        Node *scratch = hidden(type);
        if (!scratch) return nullptr;
        Node *init = initializer(type, scratch->value, nullptr, 0, 0);
        Node *store = node(ASSIGN, object, scratch);
        if (!init || !store) return nullptr;
        store->type = type;
        init->next = node(EXPR, store);
        if (!init->next) return nullptr;
        action = node(BLOCK, init);
    } else {
        if (is("(") || (type->read_only && !has_defaults(type)))
            return bad("expected static class initializer");
        if (!needs_constructor(type, 0) && !has_defaults(type) && !reference_fields(type))
            return node(BLOCK);
        action = fill_defaults(type, object, node(BLOCK));
    }
    return guarded_static(leave_scope(action, stop));
}

Node *Parser::static_local(Token name, Type *type, Node *value, bool required, int alignment) {
    if (!type || !type->size || (type->kind == ARRAY && !scalar_array(type)) || type->kind == FUNCTION_TYPE)
        return bad("expected static scalar, pointer, scalar array, initializer list or class");
    bool record = type->kind == RECORD && !initializer_list_type(type);
    for (Local *l = locals; l && l->scope == scope; l = l->next)
        if (same(l->name, name)) return bad("duplicate local declaration");
    ++static_index;
    Symbol *storage = static_storage(type, false, alignment);
    Local *entry = (Local *)temporary.alloc(sizeof(Local));
    if (!storage || !entry) return bad("cannot allocate static local");
    storage->is_constexpr = required;
    *entry = {name, type, 0, scope, locals, false, false, false, false, false, false, storage, nullptr, nullptr, nullptr, nullptr};
    locals = entry;
    if (type->kind == ARRAY) {
        if (value) return bad("expected static array initializer");
        bool init = is("=") || is("{");
        if (!init && (type->read_only || required)) return bad("static constant array requires an initializer");
        ConstantObject *range = (ConstantObject *)unit->persistent.alloc(sizeof(ConstantObject));
        if (!range) return bad("out of memory");
        range->array_type = type;
        range->array_symbol = storage;
        range->count = type->extent;
        range->address_only = !required;
        range->constructing = true;
        entry->constant_object = range;
        if (required) storage->constant_object = range;
        if (init && !declared_value(type, 0, storage)) return nullptr;
        storage->constant_object = range;
        range->constructing = false;
        return node(BLOCK);
    }
    if (record) {
        if (!required) {
            Node *init = static_record(storage, value);
            if (!init) return nullptr;
            ConstantObject *range = (ConstantObject *)unit->persistent.alloc(sizeof(ConstantObject));
            if (!range) return bad("out of memory");
            range->array_symbol = storage;
            range->array_type = type;
            range->count = 1;
            range->address_only = true;
            storage->constant_object = range;
            return init;
        }
        if (!literal_record(type)) return bad("expected literal class for static constexpr");
        if (!constant_definition(storage, value, nullptr)) return nullptr;
        entry->constant_object = storage->constant_object;
        return node(BLOCK);
    }
    if (initializer_list_type(type)) {
        if (required) {
            storage->constant_object = (ConstantObject *)unit->persistent.alloc(sizeof(ConstantObject));
            if (!storage->constant_object) return bad("out of memory");
        }
        if (!value) {
            bool equal = take("=");
            if (!equal && !is("{")) {
                entry->constant_object = storage->constant_object;
                return node(BLOCK);
            }
            value = list_literal(type, true);
        }
        Node *init = store_list(value, storage, 0);
        entry->constant_object = storage->constant_object;
        return init;
    }
    if (!value) {
        bool equal = take("=");
        bool braces = take("{");
        bool parens = !braces && !equal && take("(");
        if (!equal && !braces && !parens) {
            if (type->read_only) return bad("static constant requires an initializer");
            if (type->kind == MEMBER_POINTER) return init_value(type, 0, storage, 0, null_member(type));
            return node(BLOCK);
        }
        if (braces && take("}")) {
            value = type->kind == MEMBER_POINTER ? null_member(type) : node(NUM);
            if (value && (enum_type(type) || type->kind == NULLPTR_TYPE || type->kind == POINTER)) value->type = type;
        } else {
            value = expr();
            if (braces && !equal && enum_type(type)) value = enum_input(type, value);
            if (!value || (parens && !close())) return nullptr;
            if (braces) {
                take(",");
                if (!expect("}", "expected '}'")) return nullptr;
                if (type->kind < VOID_TYPE && !list_integer(type, value))
                    return bad("narrowing static initializer");
            }
        }
    }
    if (!value || !(value = scalar(value, type)) || !accepts(type, value))
        return bad("invalid static initializer type");
    int64_t constant;
    Symbol *target = nullptr;
    int adjustment;
    if ((method_pointer(type) && constant_method(value, &target, &adjustment)) ||
        (required && object_pointer(type)) || evaluate(value, &constant) ||
        (type->kind == POINTER && static_address(value, &target))) {
        Node *init = init_value(type, 0, storage, 0, value);
        if (required || (!floating(type) && type->kind != MEMBER_POINTER))
            entry->constant_value = storage->constant_value;
        entry->constant_object = storage->constant_object;
        entry->constant_address = storage->constant_address;
        return init;
    }
    if (required) return bad("expected constant initializer");
    Node *dest = node(VAR);
    if (!dest) return nullptr;
    dest->symbol = storage;
    dest->type = type;
    Node *assign = node(ASSIGN, dest, convert(type, value));
    if (!assign || !assign->right) return nullptr;
    assign->type = type;
    return guarded_static(node(EXPR, assign));
}

// Scan to the outer closing parenthesis. A trailing ellipsis expands
// the whole operand, while sizeof...(T) is one constant expression.
bool Parser::alignment_end(Lexer *end, bool *expand, int *sources) {
    if (!is("(")) return fail("expected '(' after alignas");
    Token part = {}, prior = {};
    int nesting = 0;
    Generic *outer = instantiating ? instantiating->enclosing : nullptr;
    int used = 0;
    while (next_token(end, &part, &state->error)) {
        if (part.kind == TK_END || matches(part, ";")) break;
        if (matches(part, ")") && !nesting) {
            *expand = matches(prior, "...");
            if (sources && *expand) {
                if (!used) return fail("alignment expansion requires a pack");
                if (used == 3 && pack_size != instantiating->enclosing_count)
                    return fail("mismatched alignment pack lengths");
                *sources = used;
            }
            return true;
        }
        if (pack_name(part)) used |= 1;
        if (outer && outer->pack.length && same(part, outer->pack)) used |= 2;
        if (matches(part, "(")) ++nesting;
        if (matches(part, ")")) --nesting;
        prior = part;
    }
    return fail("unterminated alignment specifier");
}

bool Parser::alignment_argument(int *alignment) {
    int32_t n = 0;
    if (starts_type() && !type_expression()) {
        bool ref = false, rv = false;
        Type *type = type_id(&ref, &rv, nullptr, true);
        if (!type || !type->size) return fail("expected complete type in alignas");
        n = type->align;
    } else {
        Node *value = expr();
        if (!value || value->type->kind >= SCOPED_ENUM || !constant(value, &n))
            return fail("expected constant integer alignment");
    }
    if (n < 0 || n > 4096 || (n & (n - 1))) return fail("unsupported object alignment");
    if (n > *alignment) *alignment = n;
    return true;
}

bool Parser::gnu_alignment(int *alignment, bool *fall) {
    while (take("__attribute__")) {
        if (!expect("(", "expected GNU attribute") || !expect("(", "expected GNU attribute"))
            return false;
        do {
            if (take("aligned") || take("__aligned__")) {
                int requested = 0;
                if (!take("(") || (starts_type() && !type_expression()) ||
                    !alignment_argument(&requested) || !close() || !requested)
                    return fail("expected positive GNU alignment");
                if (requested > *alignment) *alignment = requested;
            } else if (!take("unused") && !take("__unused__")) {
                return fail("unsupported GNU attribute");
            }
        } while (take(","));
        if (!close() || !close() || !attributes(fall)) return false;
    }
    return true;
}

// Object alignment is distinct from type alignment. The ELF linker accepts
// up to a page. Automatic objects can request a realigned frame.
bool Parser::object_alignment(int *alignment) {
    while (take("alignas")) {
        Lexer start = lexer, end = lexer;
        bool expand = false;
        int sources = 0;
        if (!alignment_end(&end, &expand, &sources)) return false;
        if (expand) {
            if (expanding || expanding_outer) return fail("nested alignment expansion");
            PackItem *inner = (sources & 1) ? pack : nullptr;
            PackItem *outer = (sources & 2) ? instantiating->enclosing_items : nullptr;
            // Compare cardinalities before entering the loop, including
            // mismatches where either side has no elements.
            while (inner || outer) {
                expanding = inner;
                expanding_outer = outer;
                lexer = start;
                next();
                if (!alignment_argument(alignment) || !take("...") || !is(")") || lexer.offset != end.offset)
                    return fail("invalid alignment pack pattern");
                if (inner) inner = inner->next;
                if (outer) outer = outer->next;
            }
            expanding = expanding_outer = nullptr;
            lexer = end;
            next();
        } else {
            next();
            if (!alignment_argument(alignment) || !close()) return false;
        }
        if (!attributes()) return false;
    }
    return true;
}

Node *Parser::declaration(Node *loop, Node **decision, Node **iteration_stop, int alignment) {
    bool specified = alignment || is("alignas");
    if (!object_alignment(&alignment)) return nullptr;
    Local *before = locals;
    bool persistent = take("static");
    bool required = take("constexpr"), read_only = false, vol = false;
    if (!persistent && required) persistent = take("static");
    if (!persistent && alignment > fn.stack_alignment) fn.stack_alignment = alignment;
    if (persistent && fn.symbol->is_constexpr) return bad("static local in constexpr function");
    if (persistent) implicit_constexpr = false;
    bool exact = exact_placeholder(), base_reference = false;
    bool inferred = exact || placeholder(&read_only, &vol);
    Generic *primary = inferred ? nullptr : class_placeholder(&read_only);
    if (primary) {
        if (persistent) return bad("unsupported static local class declaration");
        ClassInit init = {};
        Token name = {};
        Type *type = deduce_class(primary, &init, &name);
        if (!type || !semi()) return nullptr;
        type = qualified_type(type, read_only || required);
        if (!type || !add_local(name, type, false, 0, alignment)) return nullptr;
        locals->barrier = true;
        Node *object = stored_part(type, locals->slot, nullptr, 0);
        Node *action = init_class(object, &init);
        if (!action || !schedule(object, 0)) return nullptr;
        if (required) {
            locals->constant_object = constant_record(&temporary, action, locals->slot);
            if (!locals->constant_object) return bad("expected constant class initializer");
        }
        return action;
    }
    bool tag = is("struct") || is("class") || is("union");
    bool base_rvalue = false;
    Type *base = inferred ? nullptr : base_type(&base_reference, &base_rvalue);
    Type *deduced = nullptr;
    if (!inferred && !base) return nullptr;
    if (tag && base && union_type(base) && base->info->anonymous && is(";")) {
        if (required || decision || !union_bindings(base, persistent, alignment)) return bad("invalid anonymous union");
        return node(BLOCK);
    }
    if (tag && base && !required && !decision && take(";"))
        return specified ? bad("alignment requires an object") : node(BLOCK);
    if (base && take("const") && !base_reference) base = qualified_type(base, true);
    Node *group = node(BLOCK);
    if (!group)
        return nullptr;
    Node **tail = &group->left;
    do {
        if ((base_reference || exact) && is("*")) return bad("invalid pointer declarator");
        bool star = inferred && take("*");
        Type *type = inferred ? nullptr : stars(base);
        bool two = take("&&");
        bool one = !two && take("&");
        bool forwarding = inferred && !exact && !star && !read_only && !vol && two;
        bool reference = two || one || base_reference;
        bool rvalue = !one && (base_reference ? base_rvalue : two);
        bool result_ref = reference, result_rv = rvalue;
        bool grouped = !inferred && take("(");
        Type *method_class = grouped ? method_owner() : nullptr;
        bool const_method_pointer = false, volatile_method_pointer = false;
        if (method_class && !qualifiers(&const_method_pointer, &volatile_method_pointer)) return nullptr;
        if (grouped) {
            rvalue = false;
            reference = !method_class && take("&");
            if (!method_class && !reference && !take("*")) return bad("expected grouped pointer or reference");
        }
        if (exact && (reference || is("["))) return bad("invalid decltype(auto) declarator");
        if (persistent && (rvalue || is("["))) return bad("unsupported static local declarator");
        if (specified && reference) return bad("unsupported alignment on reference declaration");
        if (inferred && vol && is("[")) return bad("volatile structured bindings unsupported");
        if (inferred && !star && !required && !group->left && take("["))
            return decompose(loop, reference, read_only, two, iteration_stop, alignment);
        if ((!inferred && !type) || !identifier())
            return bad("expected local variable name");
        Token name = tok;
        next();
        if (grouped) {
            if (!close()) return nullptr;
            if (method_class) {
                Type *sig = callback_signature(type, true, true, result_ref, result_rv);
                type = cv_type(member_pointer(method_class, sig), const_method_pointer, volatile_method_pointer);
            } else if (is("(")) {
                type = callback_signature(type, reference, false, result_ref, result_rv);
            } else {
                if (result_ref || !is("[")) return bad("expected array declarator");
                type = array(type, 1);
                if (!reference) type = pointer(type);
            }
            if (!type) return nullptr;
        }
        if (loop && !group->left && !required && take(":")) {
            Node *item = range_element(loop, is("{") ? list_literal() : expr(), group);
            if (!item) return nullptr;
            *iteration_stop = cleanups;
            if (inferred) type = deduce(item, read_only, reference, star, vol);
            loop->fourth = binding(type, name, item, reference, rvalue && (!forwarding || !lvalue(item)), alignment);
            return loop->fourth ? group : nullptr;
        }
        if (inferred || reference) {
            bool equal = take("=");
            bool braces = !equal && take("{");
            bool parens = !equal && !braces && take("(");
            if (!equal && !braces && !parens) return bad("expected initializer");
            Local pending_name = {name, nullptr, 0, scope, locals, false, false, false, false, false, false, nullptr, nullptr, nullptr, nullptr, nullptr};
            locals = &pending_name;
            Node *value = equal && is("{") && inferred && !exact ? list_literal(nullptr, persistent) : expr(1, inferred ? nullptr : type);
            locals = pending_name.next;
            if (!value || (braces && !expect("}", "expected '}'")) || (parens && !close()))
                return nullptr;
            if (inferred) {
                if (forwarding && lvalue(value)) rvalue = false;
                if (exact && braces) return bad("decltype(auto) requires an expression");
                type = exact ? expression_type(value, &reference, &rvalue) : deduce(value, read_only, reference, star, vol);
                if (!type || type->kind == VOID_TYPE || (!reference && type->kind == ARRAY))
                    return bad("invalid deduced variable type");
                Type *part = star ? type->base : type;
                if (deduced && !same_type(deduced, part)) return bad("inconsistent auto deduction");
                deduced = part;
            }
            if (specified && reference) return bad("unsupported alignment on reference declaration");
            if (required) {
                if (reference || (type->kind >= VOID_TYPE && type->kind != NULLPTR_TYPE && type->kind != MEMBER_POINTER && !type->signature && !object_pointer(type) &&
                    !(persistent && initializer_list_type(type)) &&
                    !(literal_record(type) && !initializer_list_type(type)))) return bad("expected constexpr scalar or record");
                type = qualified_type(type, true);
            }
            if (persistent) {
                if (reference) {
                    if (rvalue || !lvalue(value)) return bad("expected lvalue for static reference");
                    type = pointer(type);
                    if (!type || !(value = reference_address(type, value))) return nullptr;
                }
                *tail = static_local(name, type, value, required, alignment);
                if (!*tail) return nullptr;
                locals->reference = reference;
                tail = &(*tail)->next;
                continue;
            }
            *tail = binding(type, name, value, reference, rvalue, alignment, !equal);
            if (!*tail) return nullptr;
            if (!required && (floating(type) || type->kind == MEMBER_POINTER)) locals->constant_value = nullptr;
            if (!required) locals->constant_address = nullptr;
            if (required && type->kind == RECORD) {
                locals->constant_object = constant_record(&temporary, *tail, locals->slot);
                if (!locals->constant_object) return bad("expected constant record initializer");
            } else if (required && !locals->constant_value && !locals->constant_address) return bad("expected constant initializer");
            tail = &(*tail)->next;
            continue;
        }
        if (type->kind == ARRAY && !type->extent && (is("=") || is("{"))) {
            type = array(type);
            if (!type) return nullptr;
        }
        if (required) {
            if (type->kind >= VOID_TYPE && type->kind != NULLPTR_TYPE && type->kind != MEMBER_POINTER && !type->signature &&
                !object_pointer(type) && !scalar_array(type) && !literal_record(type) &&
                !literal_record(record_element(type)))
                return bad("expected constexpr scalar, array or literal record");
            type = qualified_type(type, true);
            if (!type) return nullptr;
        }
        if (persistent) {
            type = array(type);
            if (!type) return nullptr;
            *tail = static_local(name, type, nullptr, required, alignment);
            if (!*tail) return nullptr;
            tail = &(*tail)->next;
            continue;
        }
        if (type->kind == FUNCTION_TYPE && !group->left && !persistent && !required)
            return specified ? bad("alignment on function declaration") : prototype(type, name);
        if (is("(") && !group->left && !special(type, true) && !constructor_template(type)) {
            Lexer look = lexer;
            Token first;
            if (!next_token(&look, &first, &state->error)) return nullptr;
            if (matches(first, ")")) return specified ? bad("alignment on function declaration") : prototype(type, name);
            if (first.kind == TK_WORD) {
                Token saved = tok;
                tok = first;
                bool parameter = starts_type();
                tok = saved;
                if (parameter) return specified ? bad("alignment on function declaration") : prototype(type, name);
            }
        }
        type = array(type);
        if (type && abstract_object(type)) return bad("cannot instantiate an abstract class");
        if (!type || !add_local(name, type, false, 0, alignment))
            return nullptr;
        Node *object = node(VAR);
        if (!object)
            return nullptr;
        object->type = type;
        object->value = locals->slot;
        locals->barrier = is("=") || is("{") || is("(") || nontrivial(type, 0) || has_defaults(type);
        Symbol *ctor = special(type, true);
        Node **initial = tail;
        if (ctor || constructor_template(type)) {
            *tail = construct(ctor, object, take("="));
            if (!*tail)
                return nullptr;
            tail = &(*tail)->next;
        } else if (!is("(") && !is("=") && !is("{") && (has_defaults(type) ||
                   needs_constructor(type, 0))) {
            if (type->read_only && !has_defaults(type)) return bad("object requires an initializer");
            *tail = fill_defaults(type, nullptr, node(BLOCK), locals->slot);
            if (!*tail) return nullptr;
            tail = &(*tail)->next;
        } else if (take("(")) {
            if (type->kind == RECORD && is("{")) *tail = record_operand(object);
            else {
                Node *value = scalar(expr(1, type), type, true);
                if (!value || !close()) return nullptr;
                if (type->kind == RECORD) value = class_input(type, value, true);
                *tail = init_value(type, locals->slot, nullptr, 0, value);
            }
            if (!*tail) return nullptr;
            tail = &(*tail)->next;
        } else if (is("=") || is("{")) {
            *tail = declared_value(type, locals->slot, nullptr);
            if (!*tail)
                return nullptr;
            tail = &(*tail)->next;
        } else if (type->read_only || reference_fields(type) || (fn.symbol && fn.symbol->is_constexpr)) {
            return bad("variable requires an initializer");
        } else implicit_constexpr = false;
        if (!required && (floating(type) || type->kind == MEMBER_POINTER)) locals->constant_value = nullptr;
        if (!required) locals->constant_address = nullptr;
        if (!required && *initial && (*initial)->kind == BLOCK && (*initial)->left &&
            (*initial)->left->kind == ZERO_FILL && (*initial)->left->left->kind == VAR &&
            (*initial)->left->left->value == locals->slot && (*initial)->left->left->type == type &&
            (scalar_array(type) || (integer_record(type) && !union_type(type))))
            (*initial)->local_aggregate = true;
        if (required && (type->kind == RECORD || scalar_array(type) || record_element(type))) {
            locals->constant_object = constant_record(&temporary, *initial, locals->slot);
            if (!locals->constant_object) return bad("expected constant aggregate initializer");
            if (type->kind == ARRAY || (type->kind == RECORD && (*initial)->kind == BLOCK &&
                (*initial)->left && (*initial)->left->kind == ZERO_FILL)) {
                locals->constant_object->array_type = type;
                locals->constant_object->count = type->extent;
                // Runtime still executes the stores. Each constant execution
                // gives this immutable aggregate a fresh identity instead.
                (*initial)->constant_object = locals->constant_object;
            }
        } else if (required && !locals->constant_value && !locals->constant_address) return bad("expected constant initializer");
        if (!schedule(object, 0))
            return nullptr;
    } while (take(","));
    if (decision && is(")")) {
        if (!locals || locals == before || locals->next != before || !locals->barrier ||
            locals->linkage || locals->type->kind == ARRAY || locals->type->kind == RECORD)
            return bad("expected one initialized condition variable");
        Node *test = node(VAR);
        if (!test) return nullptr;
        test->type = locals->type;
        test->value = locals->slot;
        test->constant_value = locals->constant_value;
        if (locals->reference) {
            test = node(DEREF, test);
            if (!test) return nullptr;
            test->type = locals->type->base;
        }
        if (test->type->kind == RECORD || test->type->kind == ARRAY)
            return bad("expected scalar condition");
        *decision = test;
        return group;
    }
    return semi() ? group : nullptr;
}

Node *Parser::block() {
    Alias *outer_aliases = aliases;
    Import *outer_imports = imports;
    ScopeName *outer_names = names;
    EnumTag *outer_tags = enum_tags;
    Enumerator *outer_values = enumerators;
    Node *stop = cleanups;
    Node *list = node(BLOCK);
    if (!list)
        return nullptr;
    list->lexical_scope = true;
    Node **tail = &list->left;
    while (!is("}")) {
        if (tok.kind == TK_END)
            return bad("expected '}'");
        *tail = statement();
        if (!*tail)
            return nullptr;
        tail = &(*tail)->next;
    }
    *tail = cleanup(stop);
    cleanups = stop;
    aliases = outer_aliases;
    imports = outer_imports;
    names = outer_names;
    enum_tags = outer_tags;
    enumerators = outer_values;
    next();
    return list;
}

Node *Parser::scoped_statement(bool for_body, bool fixed) {
    Node *stop = cleanups;
    Local *saved = locals;
    // A constexpr substatement is control-flow-limited. Both arms need
    // distinct markers, including the arm that will not be emitted.
    if (fixed) {
        Local *marker = (Local *)temporary.alloc(sizeof(Local));
        if (!marker) return bad("out of memory");
        marker->scope = scope;
        marker->next = locals;
        marker->barrier = true;
        locals = marker;
    }
    // A for-init variable cannot be redeclared by the outermost body.
    // Destruction of body objects still happens once per iteration.
    if (!for_body) ++scope;
    Alias *outer_aliases = aliases;
    Import *outer_imports = imports;
    ScopeName *outer_names = names;
    EnumTag *outer_tags = enum_tags;
    Enumerator *outer_values = enumerators;
    Node *n = for_body && take("{") ? block() : statement();
    aliases = outer_aliases;
    imports = outer_imports;
    names = outer_names;
    enum_tags = outer_tags;
    enumerators = outer_values;
    if (!for_body) --scope;
    locals = saved;
    return leave_scope(n, stop);
}

bool Parser::can_enter(Local *from, Local *to) {
    for (Local *l = to; l; l = l->next) {
        for (Local *p = from; p; p = p->next)
            if (p == l) return true;
        if (l->barrier)
            return fail(l->name.length ? "jump crosses variable initialization" :
                        l->type ? "jump enters try or handler" : "jump enters constexpr if");
    }
    return true;
}

Node *Parser::named_jump(bool definition) {
    if (!identifier()) return bad("expected label name");
    Token name = tok;
    next();
    if (definition) {
        for (JumpSite *p = labels; p; p = p->next)
            if (same(p->name, name)) return bad("duplicate label");
        if (!expect(":", "expected ':'")) return nullptr;
    } else if (!semi()) return nullptr;
    Node *n = node(definition ? NAMED_LABEL : GOTO_STMT);
    JumpSite *site = (JumpSite *)temporary.alloc(sizeof(JumpSite));
    if (!site || !n) return bad("out of memory");
    *site = {name, locals, cleanups, n, definition ? labels : branches};
    if (definition) {
        labels = site;
        n->left = statement();
        if (!n->left) return nullptr;
    } else {
        branches = site;
    }
    return n;
}

bool Parser::resolve_branches() {
    for (JumpSite *b = branches; b; b = b->next) {
        JumpSite *dest = labels;
        while (dest && !same(dest->name, b->name)) dest = dest->next;
        if (!dest) {
            state->error = {b->name.at, "undefined label"};
            return false;
        }
        if (!can_enter(b->locals, dest->locals)) {
            state->error.at = b->name.at;
            return false;
        }
        // The target cleanup list must be a suffix of the source list.
        if (b->cleanups != dest->cleanups) {
            Node *p = b->cleanups;
            while (p && p != dest->cleanups) p = p->next;
            if (p != dest->cleanups) return fail("jump enters object lifetime");
            b->statement->left = node(BLOCK, b->cleanups, dest->cleanups);
            if (!b->statement->left) return false;
        }
        b->statement->right = dest->statement;
    }
    return true;
}

Node *Parser::case_label() {
    if (!current_switch) return bad("case outside switch");
    if (!can_enter(switch_locals, locals)) return nullptr;
    bool fallback = is("default");
    next();
    Node *label = node(fallback ? DEFAULT_LABEL : CASE_LABEL);
    if (!label) return nullptr;
    if (!fallback) {
        Node *value = expr();
        if (!evaluate(value, &label->value) || floating(value->type) || value->type->kind == NULLPTR_TYPE)
            return bad("expected constant case value");
        Type *target = current_switch->left->type;
        if ((target->kind == SCOPED_ENUM || value->type->kind == SCOPED_ENUM) &&
            !compatible(target, value->type)) return bad("incompatible scoped case label");
        target = representation(target);
        int64_t v = label->value;
        bool large = wide_integer(value->type) && unsigned_integer(value->type) && v < 0;
        if ((target->kind == UINT_TYPE && (v < 0 || v > UINT32_MAX)) ||
            (!wide_integer(target) && target->kind != UINT_TYPE && (large || v < INT32_MIN || v > INT32_MAX)) ||
            (wide_integer(target) && (unsigned_integer(target) ? v < 0 && !large : large)))
            return bad("narrowing conversion in case label");
    }
    if (!expect(":", "expected ':' after case")) return nullptr;
    // The dispatch list is independent of the statement tree. A label may
    // appear in a nested loop, including a Duff's device fallthrough.
    for (Node *prev = current_switch->right; prev; prev = prev->third)
        if (prev->kind == label->kind && prev->value == label->value)
            return bad("duplicate switch label");
    label->third = current_switch->right;
    current_switch->right = label;
    label->left = statement();
    return label->left ? label : nullptr;
}

Node *Parser::selection_head(Node **init) {
    if (!expect("(", "expected '('")) return nullptr;
    Node *decision = nullptr;
    if (is("alignas") || (starts_type() && !type_expression())) {
        *init = declaration(nullptr, &decision);
        if (!*init || decision) return decision;
    } else if (!take(";")) {
        Node *first = expr(0);
        if (!first) return nullptr;
        if (!take(";")) return first;
        *init = node(EXPR, first);
        if (!*init) return nullptr;
    }
    if (!starts_type() || type_expression()) return expr(0);
    Node *second = declaration(nullptr, &decision);
    if (!second || !decision) return bad("expected condition declaration");
    if (*init) {
        (*init)->next = second;
        *init = node(BLOCK, *init);
    } else {
        *init = second;
    }
    return decision;
}

Node *Parser::selection() {
    Local *before = locals;
    Node *stop = cleanups, *init = nullptr;
    ++scope;
    Node *value = scalar(selection_head(&init), &int_type);
    if (!value || floating(value->type) || value->type->kind == VOID_TYPE ||
        value->type->kind == RECORD || value->type->kind == NULLPTR_TYPE || pointer_like(value->type))
        return bad("expected integer switch value");
    if (!close()) return nullptr;
    Node *n = node(SWITCH, value);
    if (!n) return nullptr;
    Node *outer = break_base, *saved = current_switch;
    Local *saved_locals = switch_locals;
    break_base = cleanups;
    current_switch = n;
    switch_locals = locals;
    n->third = scoped_statement(true);
    current_switch = saved;
    switch_locals = saved_locals;
    break_base = outer;
    --scope;
    locals = before;
    if (!n->third) return nullptr;
    if (init) {
        init->next = n;
        n = node(BLOCK, init);
    }
    return leave_scope(n, stop);
}

Node *Parser::exception_address() {
    Symbol *state_var = exception_storage(unit);
    if (!state_var) return bad("out of memory");
    Node *address = node(ADDR, stored_part(&ulong_type, 0, state_var, 0));
    if (!address || !address->left || !(address->type = pointer(&ulong_type))) return nullptr;
    return address;
}

// The last handler can run in a translation unit that knows only a
// base class. Emit the complete-object destructor in the throwing unit.
Node *Parser::exception_destructor(Type *type) {
    if (type->kind != RECORD || !nontrivial(type, 0)) return node(NUM);
    Type *pointer_type = pointer(type);
    if (!pointer_type) return nullptr;
    Node *object = node(DEREF, stored_part(pointer_type, 8, nullptr, 0));
    if (!object || !object->left) return nullptr;
    object->type = type;
    Node *saved = cleanups;
    cleanups = nullptr;
    bool ok = schedule(object, 0);
    Node *actions = cleanups;
    cleanups = saved;
    if (!ok) return nullptr;
    if (!actions) return node(NUM);
    Symbol *entry = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
    Parameter *param = (Parameter *)unit->persistent.alloc(sizeof(Parameter));
    if (!entry || !param) return bad("out of memory");
    param->type = pointer_type;
    param->local_slot = 8;
    entry->name = {TK_WORD, tok.at, "$drop", 5};
    entry->link_name = entry->name.text;
    entry->internal = entry->defined = entry->nonthrowing = true;
    entry->arity = entry->registers = 1;
    entry->type = &void_type;
    entry->params = param;
    Function wrapper = {entry, node(BLOCK, actions), 8, 0, 0};
    if (!wrapper.body || !emit_function(&wrapper)) return nullptr;
    entry->next = unit->symbols;
    unit->symbols = entry;
    Node *target = node(VAR);
    Node *address = node(ADDR, target);
    if (!target || !address || !(address->type = pointer(function_type(entry)))) return nullptr;
    target->symbol = entry;
    return address;
}

Node *Parser::raise_expression() {
    Node *value = nullptr;
    if (is(";") || is(")") || is(",") || is(":") || is("}") || is("]")) {
        value = runtime_call("__tcpp_eh_rethrow", exception_address());
    } else {
        Node *operand = expr();
        if (!operand) return nullptr;
        Type *type = deduce(operand, false, false, false);
        if (!type || !type->size || type->align > 16 || type->kind == FUNCTION_TYPE ||
            (type->kind == POINTER && type->base->kind == RECORD && !type->base->size))
            return bad("invalid or incomplete exception type");
        if (abstract_object(type)) return bad("abstract exception type");
        Node *destroy = exception_destructor(type);
        if (!destroy) return nullptr;
        Node *types = exception_types(type);
        Node *width = node(NUM);
        if (!width || !types) return nullptr;
        width->value = type->size;
        Node *allocate = runtime_call("__tcpp_eh_new", types, width, destroy);
        if (!allocate) return nullptr;
        Node *saved = hidden(allocate->type);
        Node *init = node(ASSIGN, saved, allocate);
        if (!saved || !init) return nullptr;
        init->type = saved->type;
        if (type->kind == RECORD && indirect_parameter(type, 0)) {
            Node *dest = context_word(saved, 4);
            if (!dest) return nullptr;
            dest->type = type;
            // A local declared inside the innermost try may be moved
            // into the exception. A caller-visible object must be copied.
            if (operand->kind == VAR && !operand->symbol && !operand->type->read_only) {
                for (Local *l = locals; l; l = l->next) {
                    if (!l->name.length && l->barrier && l->type) break;
                    if (l->slot != operand->value) continue;
                    bool parameter = false;
                    if (fn.symbol)
                        for (Parameter *p = fn.symbol->params; p; p = p->next)
                            if (p->local_slot == l->slot) parameter = true;
                    if (!parameter)
                        for (Symbol *ctor = special(type, true); ctor; ctor = ctor->overload)
                            if (transfer_parameter(ctor) && ctor->params->next->rvalue) operand->xvalue = true;
                    break;
                }
            }
            // Redirect a prvalue's result buffer to the final heap object.
            // If the initialization fails only the storage can be released.
            Node *raise = node(RAISE, saved, init);
            if (!raise) return nullptr;
            raise->type = &void_type;
            raise->third = copy_part(dest, operand, false, false, 0, true);
            if (!raise->third) return nullptr;
            raise->fourth = node(EXPR, runtime_call("__tcpp_eh_cancel", saved));
            return raise->fourth && raise->fourth->left ? raise : nullptr;
        }
        // ASSIGN evaluates its source first. An exception thrown while
        // computing the operand must leave no newly allocated object.
        Node *dest = context_word(init, 4);
        if (!dest) return nullptr;
        dest->type = type;
        Node *store = node(ASSIGN, dest, operand);
        if (!store) return nullptr;
        store->type = type;
        value = sequence_before(store, saved);
    }
    if (!value) return nullptr;
    Node *raise = node(RAISE, value);
    if (raise) raise->type = &void_type;
    return raise;
}

Type *Parser::catch_declaration(bool *reference, Token *name) {
    bool rv = false;
    Type *type = declaration_type(reference, &rv);
    if (!type || rv) {
        fail("invalid exception declaration");
        return nullptr;
    }
    if (take("(")) {
        Type *owner = method_owner();
        if (!owner && !expect("*", "expected pointer in exception declaration")) return nullptr;
        bool cv = false, vol = false;
        if (!qualifiers(&cv, &vol)) return nullptr;
        *reference = take("&");
        if (identifier()) {
            *name = tok;
            next();
        }
        if (!close()) return nullptr;
        Type *sig = callback_signature(type, owner != nullptr, owner != nullptr);
        if (!sig) return nullptr;
        type = cv_type(owner ? member_pointer(owner, sig) : sig, cv, vol);
    } else if (identifier()) {
        *name = tok;
        next();
    }
    if (!type || !type->size || type->kind == FUNCTION_TYPE || (!*reference && type->align > 16) ||
        (type->kind == POINTER && type->base->kind == RECORD && !type->base->size) ||
        (!*reference && abstract_object(type))) {
        fail("invalid or unsupported catch parameter");
        return nullptr;
    }
    return type;
}

// A deferred method or template must retain its handlers for the
// definition pass. Consume balanced groups only, without binding names.
bool Parser::skip_handlers() {
    if (!is("catch")) return fail("expected function handler");
    while (take("catch")) {
        for (int part = 0; part < 2; ++part) {
            const char *open = part ? "{" : "(";
            const char *end = part ? "}" : ")";
            if (!take(open)) return fail("expected catch declaration and body");
            int nesting = 1;
            while (nesting) {
                if (tok.kind == TK_END || state->error.message) return fail("unterminated function handler");
                if (is(open)) ++nesting;
                if (is(end)) --nesting;
                next();
            }
        }
    }
    return true;
}

Node *Parser::try_block(bool function_body) {
    if (fn.symbol && fn.symbol->is_constexpr) return bad("try block in constexpr function requires C++20");
    implicit_constexpr = false;
    if (!expect("{", "expected try body")) return nullptr;
    Node *region = node(PROTECTED_BLOCK);
    bool ctor = function_body && fn.symbol->constructor;
    Node *object = hidden(pointer(&ulong_type));
    if (!region || !object) return nullptr;
    region->result_slot = object->value;
    region->value = ctor;
    Local *saved = locals;
    Token marker = {};
    ++scope;
    if (!add_local(marker, &int_type)) return nullptr;
    locals->barrier = true;
    region->left = block();
    locals = saved;
    --scope;
    if (!region->left || !is("catch")) return bad("expected catch after try block");
    Node **tail = &region->right;
    bool fallback = false;
    while (take("catch")) {
        if (fallback) return bad("catch-all handler must be last");
        if (!expect("(", "expected catch declaration")) return nullptr;
        ++scope;
        if (!add_local(marker, &int_type)) return nullptr;
        locals->barrier = true;
        Node *handler = node(HANDLER);
        if (!handler) return nullptr;
        *tail = handler;
        tail = &handler->next;
        Node *binding = nullptr, *parameter_object = nullptr;
        fallback = take("...");
        if (!fallback) {
            Token name = {};
            bool ref = false;
            Type *type = catch_declaration(&ref, &name);
            if (!type) return nullptr;
            Node *key = descriptor_address(type);
            Node *mode = node(NUM);
            if (!key || !mode) return nullptr;
            if ((!ref || type->read_only) && (type->kind == POINTER || type->kind == MEMBER_POINTER))
                mode->value = type->kind == MEMBER_POINTER && !method_pointer(type) ? 2 : 1;
            Node *match = runtime_call("__tcpp_eh_match", object, key, mode);
            Type *ptr = pointer(type);
            if (!match || !ptr) return nullptr;
            match->type = ptr;
            Node *slot = hidden(ptr);
            handler->left = node(ASSIGN, slot, match);
            if (!slot || !handler->left) return nullptr;
            handler->left->type = ptr;
            bool construct = !ref && type->kind == RECORD && indirect_parameter(type, 0);
            if (name.length || construct) {
                Type *storage = ref ? ptr : type;
                if (!add_local(name, storage)) return nullptr;
                locals->reference = ref;
                locals->barrier = true;
                Node *dest = stored_part(storage, locals->slot, nullptr, 0);
                Node *source = ref ? slot : node(DEREF, slot);
                if (!source || !dest) return nullptr;
                source->type = storage;
                if (construct) {
                    parameter_object = dest;
                    handler->third = copy_part(dest, source, false, false, 0, true);
                    if (!handler->third) return nullptr;
                } else {
                    Node *copy = node(ASSIGN, dest, source);
                    if (!copy) return nullptr;
                    copy->type = storage;
                    binding = node(EXPR, copy);
                    if (!binding) return nullptr;
                }
            }
        }
        if (!close() || !expect("{", "expected catch body")) return nullptr;
        Node *enter = runtime_call("__tcpp_eh_enter", exception_address(), object);
        if (!enter) return nullptr;
        Node *previous = hidden(enter->type);
        Node *init = node(ASSIGN, previous, enter);
        if (!previous || !init) return nullptr;
        init->type = previous->type;
        Node *start = node(EXPR, init);
        Node *end = node(EXPR, runtime_call("__tcpp_eh_end", exception_address(), previous));
        if (!start || !end || !end->left) return nullptr;
        Node *outer = cleanups;
        end->next = outer;
        cleanups = end;
        if (parameter_object && !schedule(parameter_object, 0)) return nullptr;
        bool prior_handler = constructor_handler;
        if (ctor) constructor_handler = true;
        Node *body = block();
        constructor_handler = prior_handler;
        if (!body) return nullptr;
        if (ctor) {
            // Reaching the end of a constructor handler rethrows the
            // current exception after its block locals have been destroyed.
            Node *propagate = node(RAISE, runtime_call("__tcpp_eh_rethrow", exception_address()));
            if (!propagate || !propagate->left) return nullptr;
            propagate->type = &void_type;
            body->next = node(EXPR, propagate);
            if (!body->next) return nullptr;
        }
        start->next = binding ? binding : body;
        if (binding) binding->next = body;
        handler->right = leave_scope(node(BLOCK, start), outer);
        if (!handler->right) return nullptr;
        locals = saved;
        --scope;
    }
    return region;
}

Node *Parser::statement() {
    if (++depth > 192)
        return bad("statement nesting limit exceeded");
    Node *n = nullptr;
    bool fall = false;
    if (!attributes(&fall)) return nullptr;
    int alignment = 0;
    if (!gnu_alignment(&alignment, &fall)) return nullptr;
    if (alignment) {
        if (fall || !(is("static") || is("alignas") || starts_type()))
            return bad("alignment requires an object");
        n = declaration(nullptr, nullptr, nullptr, alignment);
        --depth;
        return n;
    }
    if (fall) {
        if (!current_switch || !take(";") || (!is("case") && !is("default")))
            return bad("fallthrough must precede a switch label");
        --depth;
        return node(BLOCK);
    }
    bool named = false;
    if (identifier()) {
        Lexer look = lexer;
        Token sep;
        named = next_token(&look, &sep, &state->error) && matches(sep, ":");
    }
    if (take("try")) {
        n = try_block();
    } else if (take("static_assert")) {
        if (!assertion()) return nullptr;
        n = node(BLOCK);
    } else if (is("enum") && enum_declaration_start()) {
        next();
        bool scoped = take("class") || take("struct");
        if (!attributes() || !enum_specifier(scoped, true)) return nullptr;
        n = node(BLOCK);
    } else if (is("typedef") || is("using")) {
        if (!top_level()) return nullptr;
        n = node(BLOCK);
    } else if (named) {
        n = named_jump(true);
    } else if (take("goto")) {
        if (fn.symbol->is_constexpr) return bad("goto in constexpr function");
        implicit_constexpr = false;
        n = named_jump(false);
    } else if (is("case") || is("default")) {
        n = case_label();
    } else if (take("{")) {
        Local *saved = locals;
        ++scope;
        n = block();
        --scope;
        locals = saved;
    } else if (is("static") || is("alignas") || (starts_type() && !type_expression())) {
        n = declaration();
    } else if (take("return")) {
        if (constructor_handler) return bad("return in constructor handler");
        if (discarded && fn.symbol->infer_return) {
            if (!is(";") && !expr(0)) return nullptr;
            if (!semi()) return nullptr;
            --depth;
            return node(BLOCK);
        }
        if (fn.symbol->infer_return && is(";")) {
            if (fn.symbol->infer_reference) return bad("missing reference return value");
            if (fn.symbol->return_known && fn.symbol->type != &void_type)
                return bad("inconsistent auto return type");
            fn.symbol->return_known = true;
        }
        if (fn.symbol->type == &void_type && is(";")) {
            --depth;
            if (!semi())
                return nullptr;
            return node(RETURN, node(NUM), cleanup(nullptr));
        }
        Node *value = !fn.symbol->infer_return && fn.symbol->type->kind == RECORD && is("{") ?
                      temporary_record(fn.symbol->type, true) : expr(0, fn.symbol->infer_return ? nullptr : fn.symbol->type);
        if (value && dependent_receiver(value)) {
            if (!semi()) return nullptr;
            --depth;
            return node(BLOCK);
        }
        if (value && fn.symbol->infer_return) {
            bool ref = fn.symbol->infer_reference;
            bool rv = fn.symbol->infer_forwarding && (fn.symbol->infer_const || !lvalue(value));
            Type *result = fn.symbol->exact_return ? expression_type(value, &ref, &rv) :
                           !ref && value->type->kind == VOID_TYPE ? &void_type :
                           deduce(value, fn.symbol->infer_const, ref, false);
            if (ref && result) result = pointer(result);
            if (!result || result->kind == ARRAY ||
                (result->kind == RECORD && !result->size))
                return bad("unsupported deduced return type");
            if (fn.symbol->return_known && (ref != fn.symbol->returns_reference ||
                                            rv != fn.symbol->returns_rvalue ||
                                            !same_type(fn.symbol->type, result)))
                return bad("inconsistent auto return type");
            fn.symbol->type = result;
            if (result->kind == RECORD && !parameter_slots(fn.symbol)) return nullptr;
            fn.symbol->returns_reference = ref;
            fn.symbol->returns_rvalue = rv;
            fn.symbol->return_known = true;
        }
        if (value && fn.symbol->type == &void_type) {
            if (value->type->kind != VOID_TYPE) return bad("void function cannot return a value");
            if (!semi()) return nullptr;
            --depth;
            return node(RETURN, value, cleanup(nullptr));
        }
        if (value && fn.symbol->returns_reference && fn.symbol->type->base->kind == FUNCTION_TYPE) {
            value = reference_address(fn.symbol->type, value, fn.symbol->returns_rvalue);
            if (!value) return nullptr;
        } else if (value && fn.symbol->returns_reference) {
            value = reference_input(fn.symbol->type->base, value, fn.symbol->returns_rvalue);
            if (!value) return nullptr;
            if (value->bits || (fn.symbol->returns_rvalue ? !value->xvalue : !lvalue(value)) ||
                (value->kind == VAR && !value->symbol))
                return bad("cannot return a reference to a local or temporary");
            Node *address = node(ADDR, value);
            if (!address || !(address->type = pointer(value->type))) return nullptr;
            value = address;
        }
        if (value && fn.symbol->type->kind == RECORD)
            value = return_input(fn.symbol->type, value);
        if (value && fn.symbol->type->kind == RECORD && !nontrivial(fn.symbol->type, 0) &&
            !accepts(fn.symbol->type, value)) {
            value = implicit_object(fn.symbol->type, value);
            if (!value) return nullptr;
        }
        value = scalar(value, fn.symbol->type);
        if (value && fn.symbol->type == &bool_type &&
            (value->type->kind == SCOPED_ENUM || value->type->kind == NULLPTR_TYPE))
            return bad("return requires an implicit boolean conversion");
        if (value && fn.symbol->type == &bool_type && value->type != &bool_type)
            value = node(NOT, node(NOT, value));
        if (value && fn.symbol->type->kind == RECORD && nontrivial(fn.symbol->type, 0)) {
            if (!semi()) return nullptr;
            --depth;
            return return_object(value);
        }
        if (value && !accepts(fn.symbol->type, value))
            return bad("incompatible return type");
        if (value && semi())
            n = node(RETURN, convert(fn.symbol->type, value), cleanup(nullptr));
    } else if (take("if")) {
        bool fixed = take("constexpr");
        Local *saved = locals;
        Node *stop = cleanups, *init = nullptr;
        ++scope;
        Node *cond = scalar(selection_head(&init), &bool_type, true);
        if (!cond || !close()) return nullptr;
        if (cond->type->kind == SCOPED_ENUM) return bad("scoped enum is not a condition");
        int64_t choice = 0;
        if (fixed && !evaluate(cond, &choice))
            return bad("if constexpr requires a constant expression");
        bool outer_discard = discarded;
        discarded = outer_discard || (fixed && !choice);
        Node *yes = scoped_statement(true, fixed);
        if (!yes) return nullptr;
        Node *no = nullptr;
        if (take("else")) {
            discarded = outer_discard || (fixed && choice);
            no = scoped_statement(true, fixed);
            if (!no) return nullptr;
        }
        discarded = outer_discard;
        if (fixed) {
            n = choice ? yes : no ? no : node(BLOCK);
        } else {
            n = node(IF, cond, yes);
            if (n) n->third = no;
        }
        if (init) {
            init->next = n;
            n = node(BLOCK, init);
        }
        n = leave_scope(n, stop);
        --scope;
        locals = saved;
    } else if (take("do")) {
        n = node(LOOP);
        if (!n)
            return nullptr;
        n->value = 1;
        Node *outer = loop_base, *saved_break = break_base;
        loop_base = cleanups;
        break_base = cleanups;
        ++loops;
        n->fourth = scoped_statement();
        --loops;
        break_base = saved_break;
        loop_base = outer;
        if (!n->fourth || !expect("while", "expected while after do") ||
            !expect("(", "expected '('"))
            return nullptr;
        n->right = scalar(expr(0), &bool_type, true);
        if (!n->right || !close() || !semi())
            return nullptr;
        if (n->right->type->kind == SCOPED_ENUM) return bad("scoped enum is not a condition");
    } else if (take("switch")) {
        n = selection();
    } else if (is("for") || is("while")) {
        bool is_for = is("for");
        next();
        if (!expect("(", "expected '('"))
            return nullptr;
        Local *saved = locals;
        ++scope;
        Node *stop = cleanups;
        n = node(LOOP);
        if (!n)
            return nullptr;
        Node *iteration_stop = nullptr;
        if (is_for) {
            if (is("alignas") || (starts_type() && !type_expression())) {
                n->left = declaration(n, nullptr, &iteration_stop);
                if (!n->left) return nullptr;
            } else if (!take(";")) {
                n->left = node(EXPR, expr(0));
                if (!semi())
                    return nullptr;
            }
            if (!n->fourth && !take(";")) {
                n->right = expr(0);
                if (!semi())
                    return nullptr;
            }
            if (!n->fourth && !is(")"))
                n->third = expr(0);
        } else if (starts_type() && !type_expression()) {
            Node *test = nullptr;
            Node *init = declaration(nullptr, &test);
            if (!init || !test) return bad("expected while condition declaration");
            n->right = node(SEQUENCE, init, test);
            if (!n->right) return nullptr;
            n->right->type = test->type;
        } else {
            n->right = expr(0);
        }
        if (!close())
            return nullptr;
        n->right = scalar(n->right, &bool_type, true);
        if (n->right && n->right->type->kind == SCOPED_ENUM)
            return bad("scoped enum is not a condition");
        ++loops;
        Node *outer = loop_base;
        Node *saved_break = break_base;
        Node *iteration = n->fourth;
        break_base = iteration ? iteration_stop : cleanups;
        loop_base = break_base;
        n->fourth = scoped_statement(is_for || locals != saved);
        if (!n->fourth) return nullptr;
        if (iteration) {
            iteration->next = n->fourth;
            n->fourth = leave_scope(node(BLOCK, iteration), iteration_stop);
            if (!n->fourth) return nullptr;
        }
        loop_base = outer;
        break_base = saved_break;
        n = leave_scope(n, stop);
        --loops;
        --scope;
        locals = saved;
    } else if (is("break") || is("continue")) {
        bool stop = is("break");
        if (!loops && !(stop && current_switch))
            return bad("invalid break or continue");
        n = node(stop ? BREAK : CONTINUE, cleanup(stop ? break_base : loop_base));
        next();
        if (!semi())
            return nullptr;
    } else if (take(";")) {
        n = node(BLOCK);
    } else {
        Node *value = expr(0);
        if (value && semi())
            n = node(EXPR, value);
    }
    --depth;
    return state->error.message ? nullptr : n;
}

Type *Parser::alias(Token name) {
    MemberAlias *nested = visible_member_alias(name);
    if (nested) return nested->info.type;
    for (Alias *a = aliases; a; a = a->next)
        if (same(a->name, name))
            return a->type;
    return nullptr;
}

Node *Parser::enum_value(Enumerator *entry) {
    Node *value = node(NUM);
    if (value) {
        value->type = entry->type;
        value->value = entry->value;
    }
    return value;
}

// The class table outlives a template's parser. Keep the original entries
// and expose just the unscoped ones in class member lookup.
Enumerator *Parser::member_enumerator(Type *owner, Token name, int *access) {
    if (!owner) return nullptr;
    for (EnumTag *tag = unit->member_enums; tag; tag = tag->next) {
        if (tag->owner->name != owner->name || tag->type.kind != UNSCOPED_ENUM) continue;
        size_t prefix = tag->name.length + 1;
        for (Enumerator *e = tag->items; e != tag->stop; e = e->next) {
            if (e->name.length != prefix + name.length ||
                memcmp(e->name.text + prefix, name.text, name.length)) continue;
            if (access) *access = tag->access;
            return e;
        }
    }
    return nullptr;
}

Enumerator *Parser::enumerator(Token name) {
    for (Enumerator *e = enumerators; e; e = e->next)
        if (same(e->name, name)) return e;
    for (EnumTag *tag = unit->member_enums; tag; tag = tag->next)
        for (Enumerator *e = tag->items; e != tag->stop; e = e->next)
            if (same(e->name, name)) return e;
    return nullptr;
}

bool Parser::type_alias(Token name, Type *type, bool reference, bool rvalue, bool repeat) {
    if (!type)
        return false;
    if (type->kind == RECORD && record(name) == type)
        return true;
    if (repeat) {
        for (Alias *prior = aliases; prior; prior = prior->next) {
            if (!same(prior->name, name)) continue;
            if (prior->function == fn.symbol && prior->scope == scope &&
                prior->reference == reference && prior->rvalue == rvalue &&
                same_type(prior->type, type)) return true;
            break;
        }
    }
    if (alias(name) || record(name) || lookup(name))
        return fail("duplicate type name");
    Alias *a = (Alias *)unit->persistent.alloc(sizeof(Alias));
    if (!a)
        return fail("out of memory");
    *a = {name, type, aliases, reference, rvalue, fn.symbol, scope};
    if (repeat && !fn.symbol && area.length) {
        for (ScopeName *s = names; s; s = s->next) {
            if (!same(s->qualified, name) || !same(s->area, area)) continue;
            s->binding = a;
            break;
        }
    }
    aliases = a;
    return true;
}

// Leave "enum E variable" to the ordinary declaration parser.
bool Parser::enum_declaration_start() {
    Lexer look = lexer;
    Token name, marker;
    if (!next_token(&look, &name, &state->error)) return false;
    if (matches(name, "class") || matches(name, "struct") || matches(name, "{") || matches(name, ":"))
        return true;
    return name.kind == TK_WORD && next_token(&look, &marker, &state->error) &&
           (matches(marker, ":") || matches(marker, "{"));
}

bool Parser::block_enum_name(bool redeclare) {
    Token spelling = tok;
    for (ScopeName *s = names; s; s = s->next) {
        if (!same(s->qualified, tok) && !(s->function && same(s->spelling, tok))) continue;
        if (s->function == fn.symbol && s->scope == scope) {
            if (!redeclare || !alias(s->qualified)) return fail("duplicate block enum name");
            tok = s->qualified;
            return true;
        }
        spelling = s->spelling;
        break;
    }
    for (Alias *a = aliases; a; a = a->next)
        if (a->function == fn.symbol && a->scope == scope && same(a->name, spelling))
            return fail("conflicting local type name");
    for (Local *l = locals; l && l->scope == scope; l = l->next)
        if (same(l->name, spelling)) return fail("conflicting local enum name");
    ScopeName *entry = (ScopeName *)unit->persistent.alloc(sizeof(ScopeName));
    if (!entry) return fail("out of memory");
    char digits[16];
    integer_key(++local_index, digits);
    Token serial = {TK_WORD, tok.at, digits, 16};
    const char *container = fn.symbol->link_name;
    Token owner = {TK_WORD, tok.at, container, strlen(container)};
    if (!combine(&tok, owner, spelling) || !combine(&tok, tok, serial)) return false;
    entry->function = fn.symbol;
    entry->scope = scope;
    entry->spelling = spelling;
    entry->qualified = tok;
    entry->next = names;
    names = entry;
    return true;
}

bool Parser::enum_specifier(bool scoped, bool local, Type *owner, int access) {
    bool anonymous = !scoped && (is("{") || is(":"));
    Token member = tok, name = tok;
    if (anonymous) {
        char digits[16];
        integer_key(++unit->unnamed_count, digits);
        Token serial = {TK_WORD, tok.at, digits, 16};
        Token prefix = {TK_WORD, tok.at, "$enum", 5};
        if (!combine(&name, prefix, serial)) return false;
        if (area.length && !combine(&name, area, name)) return false;
    } else {
        if (!identifier()) return fail("expected enum name");
        if (owner) {
            if (!combine(&tok, *owner->name, member)) return false;
        } else if (!(local ? block_enum_name(true) : qualify())) return false;
        name = tok;
        next();
    }
    bool explicit_base = take(":");
    bool inferred = !scoped && !explicit_base;
    Type *base = explicit_base ? base_type() : &int_type;
    if (!base || base->kind >= UNSCOPED_ENUM) return fail("expected integer enum base");
    if (base->read_only || base->is_volatile) base = qualified_type(base, false);
    if (!base) return false;
    TypeKind kind = scoped ? SCOPED_ENUM : UNSCOPED_ENUM;
    EnumTag **head = owner ? &unit->member_enums : &enum_tags;
    EnumTag *tag = *head;
    while (tag && !same(tag->name, name)) tag = tag->next;
    if (!tag) {
        tag = (EnumTag *)unit->persistent.alloc(sizeof(EnumTag));
        if (!tag) return fail("out of memory");
        tag->name = name;
        tag->type = {kind, base->size, base->align, base, &tag->name,
                     nullptr, nullptr, false, false, nullptr, nullptr, nullptr, 0, nullptr};
        tag->defined = false;
        tag->next = *head;
        *head = tag;
        tag->owner = owner;
        tag->access = access;
        if (owner && !anonymous) {
            if (!valid_member_type(owner, member) || member_type_template(owner, member))
                return fail("conflicting member enum name");
            MemberAlias *m = (MemberAlias *)unit->persistent.alloc(sizeof(MemberAlias));
            if (!m) return fail("out of memory");
            m->info = {member, &tag->type, nullptr, false, false, nullptr, 0};
            m->enum_tag = true;
            m->owner = owner;
            m->access = access;
            m->next = unit->member_aliases;
            unit->member_aliases = m;
        } else if (!anonymous && !type_alias(name, &tag->type)) return false;
    } else if (inferred || tag->type.enum_promotion) {
        return fail("enum redeclaration changes fixed underlying type");
    } else if (owner && tag->access != access) {
        return fail("member enum redeclared with different access");
    } else if (tag->type.kind != kind) {
        return fail("inconsistent scoped and unscoped declarations");
    } else if (!same_type(tag->type.base, base)) {
        return fail("inconsistent enum underlying type");
    }
    Token enclosing = area;
    // A definition outside its namespace must be in an enclosing
    // namespace. Opaque redeclarations require a simple identifier.
    for (ScopeName *entry = local || owner ? nullptr : names; entry; entry = entry->next) {
        if (!same(entry->qualified, name)) continue;
        if (!same(entry->area, area) && (is(";") || (area.length &&
            (entry->area.length <= area.length || entry->area.text[area.length] != '$' ||
             memcmp(entry->area.text, area.text, area.length)))))
            return fail("invalid qualified enum declaration");
        enclosing = entry->area;
        break;
    }
    if (take(";")) return (!anonymous && !inferred) || fail("expected enum definition");
    if (tag->defined) return fail("redefinition of enum");
    tag->defined = true;
    Type *type = &tag->type;
    Type *prior_class = class_scope;
    if (owner) class_scope = owner;
    Token saved = area;
    area = name;
    if (!expect("{", "expected enum definition")) return false;
    int64_t value = 0;
    bool overflow = false, large = false;
    int64_t minimum = 0;
    uint64_t maximum = 0;
    Type *item_type = base;
    Enumerator *before = enumerators;
    while (!is("}")) {
        if (local || owner) {
            // A member spelling may also denote an outer variable or enum.
            for (ScopeName *s = names; s; s = s->next) {
                if (!same(s->qualified, tok) || same(s->area, name)) continue;
                tok = s->spelling;
                break;
            }
        }
        if (!identifier() || !qualify(true) || enumerator(tok)) return fail("invalid enumerator");
        Token key = tok;
        next();
        if (!attributes()) return false;
        if (take("=")) {
            bool outer = global_expression;
            if (!fn.symbol) global_expression = true;
            Node *init = expr();
            global_expression = outer;
            if (!init || init->type->kind >= FLOAT_TYPE || !evaluate(init, &value))
                return fail("expected integer enum constant");
            large = unsigned_integer(init->type) && value < 0;
            overflow = !inferred && (unsigned_integer(base) ? value < 0 && !large : large);
            if (inferred) item_type = init->type;
        }
        if (overflow || (!inferred && narrowed(base, value) != value)) return fail("enumerator out of range");
        if (inferred) {
            if (!large && value < minimum) minimum = value;
            if ((large || value >= 0) && (uint64_t)value > maximum) maximum = (uint64_t)value;
        }
        Enumerator *e = (Enumerator *)unit->persistent.alloc(sizeof(Enumerator));
        if (!e) return fail("out of memory");
        *e = {key, value, enumerators, item_type, nullptr, false};
        enumerators = e;
        overflow = inferred ? large && value == -1 :
                   base->size == 8 && (unsigned_integer(base) ? value == -1 : value == INT64_MAX);
        if (inferred && value == INT64_MAX) large = true;
        value = (int64_t)((uint64_t)value + 1);
        if (inferred && (large || narrowed(item_type, value) != value))
            item_type = large ? &ulong_type : &long_type;
        if (!take(",")) break;
    }
    if (inferred) {
        // SysV uses an unsigned representation for a wholly nonnegative
        // range. The first integral promotion can still be to signed int.
        if (minimum < 0 && maximum > (uint64_t)INT64_MAX) return fail("enum range exceeds target integers");
        bool fits_int = minimum >= INT32_MIN && maximum <= INT32_MAX;
        if (minimum < 0) base = fits_int ? &int_type : &long_type;
        else base = maximum <= UINT32_MAX ? &uint_type : &ulong_type;
        type->base = base;
        type->size = base->size;
        type->align = base->align;
        type->enum_promotion = fits_int ? &int_type : maximum <= UINT32_MAX && minimum >= 0 ?
                               &uint_type : maximum <= (uint64_t)INT64_MAX ? &long_type : &ulong_type;
    }
    // Only after the closing brace do all items have the enum's type.
    Token closing = tok;
    area = enclosing;
    for (Enumerator *e = enumerators; e != before; e = e->next) {
        e->type = type;
        if (scoped) continue;
        // An unscoped enumerator is also visible in the containing
        // namespace. Both spellings designate the same nominal type.
        size_t prefix = name.length + 1;
        if (e->name.length <= prefix) return fail("invalid enum scope");
        tok = {TK_WORD, e->name.at, e->name.text + prefix, e->name.length - prefix};
        if (owner) {
            if (!valid_member_type(owner, tok) || member_type_template(owner, tok))
                return fail("conflicting member enumerator");
            continue;
        }
        if (!(local ? block_enum_name(false) : qualify()) || enumerator(tok) || lookup(tok) || alias(tok))
            return fail("conflicting unscoped enumerator");
        Enumerator *entry = (Enumerator *)unit->persistent.alloc(sizeof(Enumerator));
        if (!entry) return fail("out of memory");
        *entry = {tok, e->value, enumerators, type, nullptr, false};
        enumerators = entry;
    }
    if (owner) {
        tag->items = enumerators;
        tag->stop = before;
        enumerators = before;
    }
    tok = closing;
    area = saved;
    class_scope = prior_class;
    return expect("}", "expected '}' after enumerators") && semi();
}

// Walk a class path without allowing an alias to introduce a new tag.
// Leave the last identifier for enum_specifier or an elaborated-type use.
MemberAlias *Parser::qualified_enum() {
    Type *owner = record(tok);
    while (owner) {
        next();
        if (!expect("::", "expected qualified enum name") || !identifier()) break;
        MemberAlias *m = member_alias(owner, tok);
        if (!m) break;
        if (m->enum_tag) return m;
        if (!m->nested_class || !accessible(owner, m->access)) break;
        owner = m->info.type;
    }
    fail("expected declared member enum");
    return nullptr;
}

bool Parser::enumeration() {
    bool scoped = take("class") || take("struct");
    if (!attributes()) return false;
    if (record(tok)) {
        MemberAlias *m = qualified_enum();
        if (!m) return false;
        Lexer look = lexer;
        Token marker;
        if (!next_token(&look, &marker, &state->error)) return false;
        if (matches(marker, ";")) return fail("qualified enum requires a definition");
        Token parent = *m->owner->name;
        if (area.length && (parent.length <= area.length || parent.text[area.length] != '$' ||
            memcmp(parent.text, area.text, area.length))) return fail("invalid qualified enum declaration");
        return enum_specifier(scoped, false, m->owner, m->access);
    }
    return enum_specifier(scoped);
}

// A parenthesized expression after a global class object can call its
// constructor. Keep empty lists and parameter declarations as functions.
bool Parser::direct_global(Type *type) {
    if (!is("(") || (!special(type, true) && !constructor_template(type))) return false;
    Lexer saved = lexer;
    Token first = tok;
    next();
    bool direct = !is(")") && !is("...") && (!starts_type() || type_expression());
    lexer = saved;
    tok = first;
    return direct;
}

bool Parser::top_level() {
    if (!attributes()) return false;
    if (take("__builtin_tcpp_standard_exceptions")) return semi() && standard_exceptions();
    if (take("static_assert")) return assertion();
    if (take(";")) return true;
    if (is("namespace")) return namespace_body();
    if (take("template")) return is("<") ? generic_definition() : explicit_instantiation(false);
    if (is("extern")) {
        Lexer look = lexer;
        Token word;
        if (next_token(&look, &word, &state->error) && matches(word, "template")) {
            next();
            next();
            return explicit_instantiation(true);
        }
    }
    if (is("enum")) {
        Lexer saved = lexer;
        Token first = tok;
        next();
        // "enum E object" is an elaborated type specifier. Leave it to
        // base_type so pointers, references and arrays work as usual.
        Type *known = identifier() ? alias(tok) : nullptr;
        if (record(tok)) {
            Lexer look = lexer;
            Token marker;
            do {
                if (!next_token(&look, &marker, &state->error)) return false;
                if (!matches(marker, "::")) break;
                if (!next_token(&look, &marker, &state->error)) return false;
            } while (marker.kind == TK_WORD);
            if (matches(marker, ":") || matches(marker, "{") || matches(marker, ";"))
                return enumeration();
        } else if (!known || !enum_type(known)) return enumeration();
        Lexer look = lexer;
        Token marker;
        if (!next_token(&look, &marker, &state->error)) return false;
        if (matches(marker, ":") || matches(marker, "{")) return enumeration();
        lexer = saved;
        tok = first;
    }
    if (take("typedef")) {
        bool ref = false, rv = false;
        Type *t = declaration_type(&ref, &rv);
        Token name = {};
        t = typedef_declarator(t, &name, &ref, &rv, !fn.symbol);
        // SI on an existing 32-bit integer typedef preserves this target's type.
        if (t && take("__attribute__") && (ref || (t->kind != INT_TYPE && t->kind != UINT_TYPE) ||
            !take("(") || !take("(") || (!take("mode") && !take("__mode__")) || !take("(") ||
            (!take("SI") && !take("__SI__")) || !close() || !close() || !close()))
            return fail("unsupported typedef mode");
        return t && type_alias(name, t, ref, rv, true) && semi();
    }
    if (is("using")) {
        Lexer look = lexer;
        Token name_token, sep;
        if (!next_token(&look, &name_token, &state->error) ||
            !next_token(&look, &sep, &state->error)) return false;
        if (!matches(sep, "=")) return using_list();
        next();
        if (!identifier()) return fail("expected alias name");
        if (!fn.symbol && !qualify()) return false;
        Token name = tok;
        next();
        if (!expect("=", "expected '=' after alias"))
            return false;
        bool ref = false, rv = false;
        Type *type = type_identity(&ref, &rv);
        return type_alias(name, type, ref, rv, true) && semi();
    }
    bool specified = is("alignas");
    int alignment = 0;
    if (!object_alignment(&alignment)) return false;
    bool internal = false, required = false, external = false, shared = false, c_linkage = false;
    while (is("static") || is("constexpr") || is("extern") || is("inline")) {
        if (!internal && !external && take("static")) internal = true;
        else if (!required && take("constexpr")) required = true;
        else if (!external && !internal && take("extern")) {
            external = true;
            c_linkage = take("\"C\"");
        } else if (!shared && take("inline")) shared = true;
        else return fail("duplicate or conflicting declaration specifier");
    }
    bool read_only = false, vol = false, exact = exact_placeholder();
    if (exact || placeholder(&read_only, &vol)) {
        bool two = !exact && take("&&");
        bool one = !exact && !two && take("&");
        if (specified && (one || two)) return fail("unsupported alignment on reference declaration");
        if (!exact && take("[")) {
            if (vol) return fail("volatile structured bindings unsupported");
            if (internal || required || external || shared)
                return fail("invalid C++17 structured binding specifier");
            global_expression = true;
            Node *bindings = decompose(nullptr, one || two, read_only, two, nullptr, alignment);
            global_expression = false;
            return bindings != nullptr;
        }
        if (!identifier() || (!is("operator") && !qualify())) return fail("expected variable name");
        Token var = tok;
        next();
        if (one || two) {
            bool function = matches(var, "operator");
            if (is("(")) {
                Lexer saved = lexer;
                Token open = tok;
                next();
                function = is(")") || is("...") || (starts_type() && !type_expression());
                lexer = saved;
                tok = open;
            }
            if (function) {
                if (matches(var, "operator") && !free_operator_name(&var)) return false;
                if (vol) return fail("volatile auto reference return unsupported");
                Type *base = qualified_type(&void_type, read_only);
                Type *result = base ? pointer(base) : nullptr;
                return result && declarator(result, var, nullptr, false, 0, internal, external, c_linkage,
                    false, required, shared || required, true, true, false, false, false, two);
            }
        }
        if (two) return fail("unsupported global rvalue reference");
        if (one) {
            if (external) return fail("expected global reference initializer");
            Node *source = reference_initializer();
            Type *target = deduce(source, read_only, true, false, vol);
            return target && (target = pointer(target)) &&
                   global_reference(target, var, source, internal, nullptr, 0, shared, required);
        }
        if (matches(var, "operator") && !free_operator_name(&var)) return false;
        if (is("(")) {
            if (specified || read_only || vol) return fail("invalid deduced return type");
            return declarator(&void_type, var, nullptr, false, false, internal, external,
                              c_linkage, false, required, shared || required, true, false, exact);
        }
        if (!is("=")) return fail("expected auto initializer");
        Lexer saved = lexer;
        Token mark = tok;
        next();
        bool ref = false;
        bool list = !exact && is("{");
        global_expression = true;
        Node *value = list ? list_literal(nullptr, true) : expr();
        global_expression = false;
        Type *type = exact ? expression_type(value, &ref) : deduce(value, read_only || required, false, false, vol);
        if (ref) return fail("global references are unsupported");
        if (required) type = qualified_type(type, true);
        if (!type || (!list && type->kind >= VOID_TYPE && type->kind != NULLPTR_TYPE && type->kind != MEMBER_POINTER &&
                      type->kind != POINTER && type->kind != RECORD))
            return fail("expected global object initializer");
        // Do not parse a lambda twice: each expression owns a distinct type.
        if (list) {
            lexer = saved;
            tok = mark;
        }
        return declarator(type, var, nullptr, false, false, internal || (type->read_only && !type->is_volatile && !shared),
                          external, c_linkage, false, required, shared, false, false, false,
                          false, false, false, list ? nullptr : value, nullptr, alignment) && semi();
    }
    bool direct = take("explicit");
    Generic *guide_class = generic(tok);
    if (guide_class) {
        Lexer look = lexer;
        Token open;
        if (next_token(&look, &open, &state->error) && matches(open, "(")) {
            if (specified || internal || required || external || shared) return fail("invalid deduction guide specifier");
            Generic *model = (Generic *)unit->persistent.alloc(sizeof(Generic));
            if (!model) return fail("out of memory");
            model->area = area;
            model->captured = aliases;
            model->captured_values = enumerators;
            return written_guide(guide_class, model, direct);
        }
    }
    if (direct) return fail("expected deduction guide");
    Generic *primary = class_placeholder(&read_only);
    if (primary) {
        if (external || !qualify()) return fail("invalid deduced class declaration");
        ClassInit init = {};
        Token var = {};
        global_expression = true;
        Type *type = deduce_class(primary, &init, &var);
        global_expression = false;
        if (!type) return false;
        type = qualified_type(type, read_only || required);
        return type && declarator(type, var, nullptr, false, false, internal || (type->read_only && !type->is_volatile && !shared),
                                  false, false, false, required, shared, false, false, false, false,
                                  false, false, nullptr, &init, alignment) && semi();
    }
    // The declared type of C::data can itself be a private C::Nested.
    // Grant access only when the declarator names that same class.
    Type *outer_scope = class_scope;
    if (required && record(tok)) {
        Lexer look = lexer;
        Token sep, nested, owner_name, scope;
        if (next_token(&look, &sep, &state->error) && matches(sep, "::") &&
            next_token(&look, &nested, &state->error) && nested.kind == TK_WORD &&
            next_token(&look, &owner_name, &state->error) && same(owner_name, tok) &&
            next_token(&look, &scope, &state->error) && matches(scope, "::"))
            class_scope = record(tok);
    }
    bool base_reference = false, base_rvalue = false;
    Type *base = base_type(&base_reference, &base_rvalue);
    class_scope = outer_scope;
    if (!base)
        return false;
    if (base_reference && is("*")) return fail("invalid pointer to reference");
    if (!required && take("constexpr")) required = true;
    if (take("const") && !base_reference) base = qualified_type(base, true);
    if (!base) return false;
    if (union_type(base) && base->info->anonymous && is(";")) {
        if ((!internal && !unnamed_scope) || external || shared || required)
            return fail("anonymous union requires internal linkage");
        return union_bindings(base, true, alignment);
    }
    if (base->kind == RECORD && take(";"))
        return !specified || fail("alignment requires an object");
    Type *type = stars(base);
    if (!type)
        return false;
    bool two = take("&&"), one = !two && take("&");
    bool reference = two || one || base_reference;
    bool rvalue = !one && (base_reference ? base_rvalue : two);
    if (reference) {
        if (type->kind == VOID_TYPE) return fail("invalid void reference");
        type = pointer(type);
        if (!type) return false;
    }
    // This backend emits out-of-line calls unconditionally.
    bool no_inline = take("__attribute__");
    if (no_inline && (!take("(") || !take("(") || (!take("noinline") && !take("__noinline__")) ||
                      !close() || !close())) return fail("expected noinline function attribute");
    Type *owner = nullptr;
    if (identifier() && !is("operator") && !qualify()) return false;
    Token name = tok;
    if (take("operator")) {
        if (!free_operator_name(&name)) return false;
    } else if (take("(")) {
        type = callback(reference ? type->base : type, &name, true, reference, rvalue, &owner);
        reference = rvalue = false;
        if (!type) return false;
    } else if (type->kind == RECORD && take("::")) {
        owner = type;
        type = &void_type;
        name = tok;
        if (take("operator")) {
            class_scope = owner;
            type = conversion_target(&name, &reference, &rvalue);
            class_scope = nullptr;
            if (!type) return false;
        } else {
            if (take("~")) {
                if (!same(tok, *owner->name))
                    return fail("expected destructor name");
            } else if (!same(tok, *owner->name)) {
                return fail("expected constructor name");
            }
            next();
        }
    } else {
        if (!identifier())
            return fail("expected identifier");
        next();
        if (take("::")) {
            owner = record(name);
            if (!owner || !identifier())
                return fail("expected member function name");
            name = tok;
            next();
            if (!operator_name(&name)) return false;
        }
    }
    if (no_inline && !is("(")) return fail("noinline requires a function");
    // A redundant C++17 constexpr declaration does not allocate a second
    // object. An omitted outer bound inherits the in-class definition.
    if (owner && required && !is("(") && !reference && !internal && !external && !shared && !c_linkage) {
        Symbol *member_sym = lookup(name, owner);
        Type *written = qualified_type(array(type, 0, true), true);
        if (!written || !member_sym || !member_sym->is_static || member_sym->arity >= 0 ||
            !member_sym->defined || !member_sym->is_constexpr || member_sym->object_reference)
            return fail("missing constexpr static member definition");
        Type *defined = member_sym->type;
        if (written->kind == ARRAY && !written->extent && defined->kind == ARRAY) {
            written = written->base;
            defined = defined->base;
        }
        if (!same_type(written, defined)) return fail("mismatched constexpr static member type");
        return semi();
    }
    type = array(type);
    if (!type) return false;
    if (specified && reference) return fail("unsupported alignment on reference");
    if (owner && !is("(")) {
        Symbol *member_sym = lookup(name, owner);
        if (!member_sym || !member_sym->is_static || member_sym->arity >= 0 ||
            internal || external || reference != member_sym->object_reference || rvalue || required || c_linkage)
            return fail("invalid static member definition");
        class_scope = owner;
        if (reference) {
            bool ok = global_reference(type, name, reference_initializer(type), false, owner, member_sym->access, shared);
            class_scope = nullptr;
            return ok && semi();
        }
        bool ok = declarator(type, name, owner, false, member_sym->access, false, false, false,
                             false, false, shared, false, false, false, true, false, false, nullptr, nullptr, alignment);
        class_scope = nullptr;
        return ok && semi();
    }
    if (required && ((!reference && type->kind > NULLPTR_TYPE && type->kind != MEMBER_POINTER &&
                     type->kind != POINTER && !scalar_array(type) && !pointer_table(type) && !literal_record(type) &&
                     !literal_record(record_element(type))) || matches(name, "main")))
        return fail("expected constexpr scalar, array or literal class declaration");
    if (owner || type->kind == FUNCTION_TYPE || (is("(") && !direct_global(type))) {
        if (specified) return fail("alignment on function declaration");
        // For N::C::f, the parameter list and body see C's enclosing
        // namespace. The next top-level token belongs to the outer scope.
        Token outer = area;
        if (owner) {
            for (ScopeName *s = names; s; s = s->next) {
                if (s->is_namespace || !same(s->qualified, *owner->name)) continue;
                area = s->area;
                break;
            }
        }
        Lexer lookahead = lexer;
        bool switched = area.length != outer.length;
        if (switched) lookahead_start = &lookahead;
        bool ok = declarator(type, name, owner, false, false, internal, external,
                             c_linkage, false, required, shared || required, false, reference, false, false, false, rvalue);
        if (switched) {
            lookahead_start = nullptr;
            area = outer;
            if (ok && tok.kind == TK_WORD) {
                lexer = lookahead;
                next();
            }
        }
        return ok;
    }
    if (reference) {
        if (external && !c_linkage && !required && !shared && !rvalue && is(";")) {
            Symbol *prior = lookup(name);
            if (prior) {
                if (!prior->object_reference || !same_type(prior->type, type))
                    return fail("conflicting reference declaration");
            } else {
                if (!declarator(type, name, nullptr, false, 0, false, true, false)) return false;
                prior = lookup(name);
                if (!prior) return fail("missing reference declaration");
                prior->object_reference = true;
            }
            return semi();
        }
        if (rvalue || c_linkage || (required && external && is(";")))
            return fail("expected global lvalue reference initializer");
        return global_reference(type, name, reference_initializer(type), internal, nullptr, 0, shared, required);
    }
    for (;;) {
        if (required) {
            if (type->kind >= VOID_TYPE && type->kind != NULLPTR_TYPE && type->kind != MEMBER_POINTER && !type->signature &&
                !object_pointer(type) && !scalar_array(type) && !pointer_table(type) && !integer_record(type) &&
                !literal_record(record_element(type)))
                return fail("expected constexpr scalar, array, callback or record");
            type = qualified_type(type, true);
            if (!type) return false;
        }
        bool local_linkage = internal || (type->read_only && !type->is_volatile && !shared && !external && !lookup(name));
        if (!declarator(type, name, nullptr, false, false, local_linkage, external, c_linkage,
                        false, required, shared, false, false, false, false, false, false, nullptr, nullptr, alignment))
            return false;
        if (!take(",")) return semi();
        type = stars(base);
        if (!type || !identifier() || !qualify()) return fail("expected global variable name");
        name = tok;
        next();
        type = array(type);
        if (!type || (is("(") && !direct_global(type))) return fail("expected global object");
    }
}

// The Itanium C++ ABI classifies non-trivial copies, moves and
// destructors independently of a user-provided default constructor.
bool Parser::indirect_parameter(Type *type, int level) {
    if (level > 64) return true;
    if (type->kind == ARRAY) return indirect_parameter(type->base, level + 1);
    if (type->kind != RECORD) return false;
    if (has_vptr(type)) return true;
    Symbol *dtor = special(type, false);
    if (dtor && (!dtor->defaulted || dtor->defaulted_late)) return true;
    bool declared = false, available = false;
    for (Symbol *s = special(type, true); s; s = s->overload) {
        if (!transfer_parameter(s)) continue;
        declared = true;
        if (s->deleted) continue;
        if (!s->defaulted || s->defaulted_late) return true;
        available = true;
    }
    if (declared && !available) return true;
    for (Field *f = type->fields; f; f = f->next)
        if (indirect_parameter(f->type, level + 1)) return true;
    return false;
}

bool Parser::parameter_slots(Symbol *sym) {
    // The hidden return pointer takes RDI before this and all source parameters.
    sym->indirect_return = sym->arity >= 0 && sym->type->kind == RECORD &&
                           (indirect_result(sym->type) || indirect_parameter(sym->type, 0));
    sym->registers = sym->indirect_return ? 1 : 0;
    sym->stack_words = 0;
    sym->vector_registers = 0;
    int ignored = -8;
    // Make the register decision for the whole aggregate before
    // consuming any slots. A later scalar may still use the free bank.
    for (Parameter *p = sym->params; p; p = p->next) {
        if (indirect_parameter(p->type, 0)) {
            p->abi_pointer = pointer(p->type);
            if (!p->abi_pointer) return false;
        }
        Type *abi = p->abi_pointer ? p->abi_pointer : p->type;
        int words = (register_bytes(abi) + 7) / 8;
        if (!words && abi->size) {
            // Give each evaluated but unpassed argument a unique identity
            // for constant evaluation, outside the eight XMM register slots.
            p->abi_slot = --ignored;
            continue;
        }
        int mask = vector_mask(abi);
        int vectors = (mask & 1) + ((mask >> 1) & 1);
        if (words <= 2 && sym->registers + words - vectors <= 6 &&
            sym->vector_registers + vectors <= 8) {
            p->abi_slot = (mask & 1) ? -(++sym->vector_registers) : sym->registers++;
            if (words == 2)
                p->abi_tail = (mask & 2) ? -(++sym->vector_registers) : sym->registers++;
        } else {
            if (abi->align > 8) sym->stack_words = align_to(sym->stack_words, 2);
            p->abi_slot = 6 + sym->stack_words;
            sym->stack_words += (abi->size + 7) / 8;
            if (sym->stack_words > 2097152)
                return fail("excessive argument size");
        }
    }
    return true;
}

// An implicit destructor can be the final overrider. The same holds for
// copy assignment when a base declared operator=(const Derived &).
bool Parser::implicit_overrides(Type *type) {
    for (DispatchTable *t = &type->info->primary; t; t = t->next)
    for (VirtualSlot *v = t->slots; v; v = v->next) {
        Symbol *base = v->method;
        if (base->owner == type) continue;
        Parameter *arg = base->params->next;
        if (!base->destructor) {
            if (!matches(base->name, "@aS") || base->is_const || base->is_volatile || base->ref_qualifier ||
                !arg || arg->next || !arg->reference || arg->rvalue || !arg->type->base->read_only ||
                arg->type->base->name != type->name || lookup(base->name, type)) continue;
            if (!base->returns_reference || base->returns_rvalue || base->type->base->name != type->name ||
                base->type->base->read_only) return fail("incompatible implicit assignment override");
        }
        if (base->sealed) return fail("implicit member overrides a final function");
        Symbol *method = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
        Parameter *self = (Parameter *)unit->persistent.alloc(sizeof(Parameter));
        PendingBody *body = (PendingBody *)unit->persistent.alloc(sizeof(PendingBody));
        if (!method || !self || !body) return fail("out of memory");
        self->type = pointer(type);
        if (!self->type) return false;
        self->name = base->params->name;
        if (arg) {
            self->next = (Parameter *)unit->persistent.alloc(sizeof(Parameter));
            if (!self->next) return fail("out of memory");
            *self->next = *arg;
        }
        method->name = base->name;
        method->owner = type;
        method->params = self;
        method->arity = base->arity;
        method->type = base->type;
        method->returns_reference = base->returns_reference;
        method->destructor = base->destructor;
        method->nonthrowing = true;
        method->defined = true;
        method->is_inline = true;
        method->defaulted = true;
        if (!virtual_member(method, false, true, false) || !parameter_slots(method)) return false;
        method->link_name = linkage_name(&unit->persistent, method, true);
        if (!method->link_name) return fail("out of memory");
        method->next = unit->symbols;
        unit->symbols = method;
        *body = {lexer, tok, method, pending, {}};
        pending = body;
    }
    return true;
}

// A covariant override converts its result back to the type promised by
// the inherited declaration. During class parsing ordinary members can
// precede all base subobjects in the reverse layout list.
bool Parser::virtual_result(Symbol *prior, Symbol *method, int *delta) {
    *delta = 0;
    if (prior->returns_reference != method->returns_reference ||
        prior->returns_rvalue != method->returns_rvalue) return false;
    Type *a = prior->type, *b = method->type;
    if (same_type(a, b)) return true;
    if (a->kind != POINTER || b->kind != POINTER || !same_cv(a, b)) return false;
    a = a->base;
    b = b->base;
    if (a->kind != RECORD || b->kind != RECORD || !retains_cv(a, b)) return false;
    if (a->name == b->name) return true;
    if (!b->size) {
        if (b->name != method->owner->name) return false;
        b = method->owner;
        Field *base = b->fields;
        while (base && base->name.length) base = base->next;
        Type view = *b;
        view.fields = base;
        *delta = base_offset(&view, a);
    } else *delta = base_offset(b, a);
    return *delta >= 0 && check_base(b, a);
}

bool Parser::virtual_member(Symbol *method, bool declared_virtual, bool overrides, bool sealed) {
    if (method->constructor && method->is_constexpr && method->owner->info && method->owner->info->virtuals)
        return fail("constexpr constructor cannot have virtual bases");
    if (method->constructor)
        return (!declared_virtual && !overrides && !sealed) || fail("constructor cannot be virtual");
    ClassInfo *info = method->owner->info;
    bool found = false;
    for (DispatchTable *t = info ? &info->primary : nullptr; t; t = t->next) {
        for (VirtualSlot *v = t->slots; v; v = v->next) {
            Symbol *prior = v->method;
            if (!same(method->name, prior->name) || prior->owner == method->owner ||
                method->variadic != prior->variadic) continue;
            Parameter *a = method->is_static ? method->params : method->params->next;
            Parameter *b = prior->params->next;
            while (a && b && a->reference == b->reference && a->rvalue == b->rvalue &&
                   same_unqualified_type(a->type, b->type)) {
                a = a->next;
                b = b->next;
            }
            if (a || b) continue;
            if (method->is_static) return fail("static member conflicts with virtual function");
            if (method->is_const != prior->is_const || method->is_volatile != prior->is_volatile || method->ref_qualifier != prior->ref_qualifier) continue;
            if (prior->sealed) return fail("cannot override a final function");
            Lexer look = lexer;
            Token marker;
            bool deleted = !method->defaulted && is("=") &&
                next_token(&look, &marker, &state->error) && matches(marker, "delete");
            if (prior->deleted != deleted) return fail("inconsistent deleted virtual override");
            if (prior->nonthrowing && !method->nonthrowing) return fail("looser virtual exception specification");
            int delta = 0;
            if (!virtual_result(prior, method, &delta)) return fail("incompatible virtual return type");
            Type *result = method->type->kind == POINTER ? method->type->base : nullptr;
            if (result && result->kind == RECORD && result->name == method->owner->name)
                result = method->owner;
            bool dynamic_result = result && shared_origin(result, v->promised->base);
            if ((delta || dynamic_result) && method->variadic)
                return fail("variadic covariant result adjustment is unsupported");
            // Several slots can refer to the same overrider with different
            // return types. Only an unadjusted primary slot can be reused.
            v->result_delta += delta;
            if (!t->region && !t->offset && !v->result_delta && !dynamic_result) method->virtual_slot = prior->virtual_slot;
            v->method = method;
            v->adjustment = 0;
            v->region = nullptr;
            v->conflict = false;
            found = true;
        }
    }
    if (!found) {
        if (overrides || (sealed && !declared_virtual)) return fail("member does not override a virtual function");
        if (!declared_virtual) return true;
    }
    if (!info || method->is_static || method->is_constexpr || method->infer_return)
        return fail("invalid virtual member function");
    // A secondary-only or return-adjusting override gets its own primary slot.
    if (!method->virtual_slot) {
        VirtualSlot **slot = &info->primary.slots;
        while (*slot) slot = &(*slot)->next;
        *slot = (VirtualSlot *)unit->persistent.alloc(sizeof(VirtualSlot));
        if (!*slot) return fail("out of memory");
        (*slot)->method = method;
        (*slot)->promised = method->type;
        method->virtual_slot = ++info->primary.count;
        if (method->destructor) ++info->primary.count;
    }
    method->sealed = sealed;
    return true;
}

bool Parser::declarator(Type *type, Token name, Type *owner, bool in_class,
                        int access, bool internal, bool external, bool c_linkage, bool local_decl,
                        bool compile_time, bool shared, bool infer, bool returns_reference, bool exact_return, bool is_static, bool direct_only, bool returns_rvalue, Node *deduced_init, ClassInit *parsed, int alignment, bool declared_virtual, bool defining_reference) {
    bool defer_definition = defer_method;
    defer_method = false;
    Type *grantor = in_class && !owner ? class_scope : nullptr;
    bool conversion = owner && name.length > 4 && !memcmp(name.text, "$cv$", 4);
    bool template_ctor = owner && instantiating && instantiating->constructor && same(name, instance_name);
    bool constructor = template_ctor || (owner && same(*owner->name, name));
    bool destructor = owner && matches(name, "~");
    if (compile_time && destructor) return fail("constexpr destructor requires C++20");
    Symbol *head = lookup(name, owner);
    if (head && (head->bound_object || (head->object_reference && !defining_reference)))
        return fail("conflicting binding declaration");
    if (owner && !in_class && head) is_static = head->is_static;
    if (owner && !is_static && !is("("))
        return fail("expected member function parameters");
    Parameter *params = nullptr;
    Parameter **tail = &params;
    int arity = -1;
    bool saw_default = false, variadic = false;
    Token method_pack = {};
    Local *outer_params = locals;
    Symbol *prototype_type = type->kind == FUNCTION_TYPE ? type->signature : nullptr;
    if (prototype_type) {
        if (owner || !is(";") || prototype_type->is_const || prototype_type->is_volatile || prototype_type->ref_qualifier)
            return fail("invalid declaration using a function type");
        type = prototype_type->type;
        arity = prototype_type->arity;
        variadic = prototype_type->variadic;
        returns_reference = prototype_type->returns_reference;
        returns_rvalue = prototype_type->returns_rvalue;
        // Never mutate an alias or inherit names and defaults from decltype(f).
        for (Parameter *src = prototype_type->params; src; src = src->next) {
            Parameter *dest = (Parameter *)unit->persistent.alloc(sizeof(Parameter));
            if (!dest) return fail("out of memory");
            dest->type = src->type;
            dest->reference = src->reference;
            dest->rvalue = src->rvalue;
            *tail = dest;
            tail = &dest->next;
        }
    } else if ((owner || local_decl || !direct_global(type)) && take("(")) {
        if (type->kind == ARRAY || type->kind == FUNCTION_TYPE)
            return fail("invalid function result type");
        arity = 0;
        if (!take(")")) {
            {
                do {
                    Pattern pattern = {};
                    if (!parameter_pattern(&pattern, &method_pack)) return false;
                    if (pattern.expansion) {
                        if (saw_default && pack) return fail("missing trailing default argument");
                        if (!expand_parameters(&pattern, tail, &arity)) return false;
                        if (take(",")) {
                            if (!expect("...", "expected trailing function parameter pack")) return false;
                            variadic = true;
                        } else variadic = take("...");
                        break;
                    }
                    if (take("...")) {
                        variadic = true;
                        break;
                    }
                    if (!attributes()) return false;
                    bool reference = false, rvalue = false;
                    Type *pt = declaration_type(&reference, &rvalue);
                    if (pt == &void_type && !arity && is(")"))
                        break;
                    bool result_ref = reference, result_rv = rvalue;
                    Lexer start = lexer;
                    Token opening = tok;
                    bool grouped = take("(");
                    Type *method_class = grouped ? method_owner() : nullptr;
                    if (pt && grouped && !method_class && (is(")") || is("...") || starts_type())) {
                        lexer = start;
                        tok = opening;
                        pt = callback_signature(pt, false, false, reference, rvalue);
                        grouped = reference = rvalue = false;
                    }
                    bool const_method_pointer = false, volatile_method_pointer = false;
                    if (method_class && !qualifiers(&const_method_pointer, &volatile_method_pointer)) return false;
                    if (grouped) {
                        rvalue = false;
                        reference = !method_class && take("&");
                        if (!method_class && !reference && !take("*")) return fail("expected grouped parameter");
                    } else if (pt && (reference || pt->kind == FUNCTION_TYPE)) pt = pointer(pt);
                    if (!pt || (pt->kind == RECORD && !(grantor && pt->name == grantor->name) &&
                                !pt->size))
                        return fail("expected scalar or complete record parameter");
                    if (++arity > 1024)
                        return fail("too many parameters");
                    Token param_name = tok;
                    bool named = identifier();
                    if (named) {
                        for (Parameter *prev = params; prev; prev = prev->next)
                            if (prev->name.text && same(prev->name, param_name))
                                return fail("duplicate parameter name");
                        next();
                    }
                    if (grouped) {
                        if (!close()) return false;
                        if (method_class) {
                            Type *sig = callback_signature(pt, true, true, result_ref, result_rv);
                            pt = cv_type(member_pointer(method_class, sig), const_method_pointer, volatile_method_pointer);
                        } else if (is("(")) pt = callback_signature(pt, false, false, result_ref, result_rv);
                        else if (!result_ref && is("[")) pt = pointer(array(pt, 1));
                        else return fail("expected array or function parameter");
                        if (!pt) return false;
                    } else if (!reference && named && is("(")) {
                        pt = callback_signature(pt);
                        if (!pt) return false;
                    } else if (pt->kind == VOID_TYPE) {
                        return fail("invalid void parameter");
                    } else if (take("[")) {
                        int32_t ignored;
                        if (reference || (!is("]") && (!constant(expr(), &ignored) || ignored <= 0)))
                            return fail("invalid array parameter bound");
                        if (!expect("]", "expected ']'")) return false;
                        pt = pointer(array(pt, 1));
                        if (!pt || !pt->base->size) return fail("invalid array parameter");
                    } else if (!reference && pt->kind == ARRAY) {
                        pt = pointer(pt->base);
                        if (!pt) return false;
                    }
                    *tail = (Parameter *)unit->persistent.alloc(sizeof(Parameter));
                    if (!*tail)
                        return fail("out of memory");
                    (*tail)->type = pt;
                    (*tail)->reference = reference;
                    (*tail)->rvalue = rvalue;
                    if (named) {
                        (*tail)->name = param_name;
                        if (!signature_parameter(*tail)) return false;
                    }
                    if (take("=")) {
                        Lexer cursor = lexer;
                        Token first = tok;
                        int frame = fn.frame;
                        Node *default_arg = expr();
                        fn.frame = frame;
                        if (!default_arg || conversion_rank(*tail, default_arg) < 0)
                            return fail("invalid default argument");
                        if (reference || pt->kind == RECORD ||
                            !evaluate(convert(pt, default_arg), &(*tail)->default_value)) {
                            (*tail)->default_expression = save_context(cursor, first, lexer.offset);
                            if (!(*tail)->default_expression) return false;
                        } else if (pt->kind == POINTER && (*tail)->default_value)
                            return fail("invalid pointer default");
                        (*tail)->has_default = true;
                        saw_default = true;
                    } else if (saw_default) {
                        return fail("missing trailing default argument");
                    }
                    tail = &(*tail)->next;
                } while (take(","));
            }
            if (!close())
                return false;
        }
    }
    if (local_decl && (!is(";") || saw_default))
        return fail("expected block-scope function prototype without defaults");
    // Match the source-level signature before inserting this. Out-of-class
    // definitions do not repeat static, and the newest overload may differ.
    if (owner && arity >= 0 && head && (in_class || mixed_members(head))) {
        for (Symbol *s = head; s; s = s->overload) {
            if (s->arity < 0 || s->variadic != variadic || (in_class && s->is_static == is_static)) continue;
            Parameter *old = s->is_static ? s->params : s->params->next;
            if (!same_parameters(old, params)) continue;
            if (in_class) return fail("static and non-static members need different parameter lists");
            is_static = s->is_static;
            break;
        }
    }
    bool is_const = false, is_volatile = false;
    if (owner && !is_static && !qualifiers(&is_const, &is_volatile)) return false;
    char ref_qualifier = 0;
    if (arity >= 0 && (is("&") || is("&&"))) {
        if (!owner || is_static || constructor || destructor)
            return fail("invalid ref-qualifier on function");
        ref_qualifier = is("&") ? 'R' : 'O';
        next();
        if (is("&") || is("&&")) return fail("multiple ref-qualifiers");
    }
    bool nonthrowing = prototype_type ? prototype_type->nonthrowing : destructor || deallocation_name(name);
    if (arity >= 0 && (is("noexcept") || is("throw") || is("->"))) {
        Type *prior_object = signature_object, *prior_scope = class_scope;
        if (owner) class_scope = owner;
        signature_object = owner && !is_static ? cv_type(owner, is_const, is_volatile) : nullptr;
        if (owner && !is_static && !signature_object) return false;
        Token saved_pack = pack_argument;
        if (in_class) pack_argument = method_pack;
        if (!exception_spec(&nonthrowing)) return false;
        if (take("->")) {
            if (!infer || exact_return) return fail("trailing result requires auto");
            type = declaration_type(&returns_reference, &returns_rvalue);
            if (returns_reference) type = pointer(type);
            if (!type || type->kind == ARRAY)
                return fail("unsupported trailing result");
            infer = false;
        }
        pack_argument = saved_pack;
        signature_object = prior_object;
        class_scope = prior_scope;
    }
    locals = outer_params;
    bool overrides = false, sealed = false;
    if (owner && in_class && arity >= 0) {
        while (is("override") || is("final")) {
            if (!overrides && take("override")) overrides = true;
            else if (!sealed && take("final")) sealed = true;
            else return fail("duplicate virtual specifier");
        }
    }
    if (arity >= 0 && type->kind == RECORD && type != owner && type != grantor && !type->size)
        return fail("expected complete record result");
    if (conversion && (arity || variadic)) return fail("conversion function cannot take arguments");
    if (allocation_name(name) || deallocation_name(name)) {
        bool allocation = allocation_name(name);
        if (arity < 1 || c_linkage || (internal && !owner) || compile_time || infer ||
            returns_reference || variadic || !params || params->reference || params->has_default ||
            (params->next && params->next->has_default) || (owner && !is_static))
            return fail("invalid allocation or deallocation function");
        Type *address = allocation ? type : params->type;
        if (address->kind != POINTER || address->base->kind != VOID_TYPE || address->base->read_only ||
            address->base->is_volatile || (!owner && allocation && arity == 1 && nonthrowing) ||
            (allocation ? params->type->kind != ULONG_TYPE : type->kind != VOID_TYPE))
            return fail("invalid allocation function signature");
    } else {
        Token op = name;
        if (instantiating && instantiating->operator_template && same(name, instance_name))
            op = instantiating->name;
        if (!operator_parameters(op, owner, params, arity, variadic, saw_default, c_linkage, is_static))
            return false;
    }
    if (owner && !is_static) {
        if ((constructor || destructor) && (is_const || is_volatile))
            return fail("invalid member cv qualifier");
        if (destructor && arity)
            return fail("destructor cannot take parameters");
        Parameter *self = (Parameter *)unit->persistent.alloc(sizeof(Parameter));
        if (!self)
            return fail("out of memory");
        self->type = pointer(owner);
        if (!self->type)
            return false;
        self->name = {TK_WORD, name.at, "this", 4};
        self->next = params;
        params = self;
        ++arity;
    }
    if (!owner && matches(name, "main")) {
        if (shared || internal) return fail("invalid main linkage");
        bool argv = arity == 2 && params->type == &int_type &&
                    params->next->type->kind == POINTER &&
                    params->next->type->base->kind == POINTER &&
                    params->next->type->base->base == &char_type;
        if (type != &int_type || (arity != 0 && !argv))
            return fail("expected int main() or int main(int, char **)");
    }
    if (compile_time) {
        for (Parameter *p = owner && !is_static ? params->next : params; p; p = p->next) {
            Type *t = p->type;
            if (t->kind == POINTER && !t->signature) t = t->base;
            if (t->kind >= VOID_TYPE && t->kind != NULLPTR_TYPE && t->kind != MEMBER_POINTER && !t->signature && !(p->reference && t->kind == ARRAY) &&
                !literal_record(t))
                return fail("unsupported constexpr parameter");
        }
    }
    Symbol *sym = head;
    if (head && arity >= 0 && head->arity >= 0) {
        for (; sym; sym = sym->overload) {
            if (sym->arity != arity || sym->variadic != variadic || (owner && sym->is_static != is_static))
                continue;
            if (!same_parameters(sym->params, params)) continue;
            if ((!sym->ref_qualifier) != (!ref_qualifier))
                return fail("cannot mix qualified and unqualified member overloads");
            if (sym->is_const == is_const && sym->is_volatile == is_volatile && sym->ref_qualifier == ref_qualifier) break;
        }
        if (!sym && (local_decl || head->block_only || c_linkage ||
                     (!owner && (matches(name, "main") || strlen(head->link_name) == name.length))))
            return fail("cannot overload this declaration");
    }
    if (owner && !in_class && !sym)
        return fail("undeclared member function");
    bool redeclared = sym != nullptr;
    if (sym) {
        if (owner && in_class && !(instantiating && instantiating->owner && same(name, instance_name)))
            return fail("duplicate member declaration");
        if (sym->nonthrowing != nonthrowing) return fail("conflicting exception specification");
        if (sym->exact_return != exact_return || sym->returns_reference != returns_reference ||
            sym->returns_rvalue != returns_rvalue ||
            sym->infer_return != infer ||
            sym->is_constexpr != compile_time || sym->variadic != variadic ||
            is_const != sym->is_const || is_volatile != sym->is_volatile || sym->arity != arity || !same_type(sym->type, type))
            return fail("conflicting declaration");
        Parameter *old = sym->params;
        for (Parameter *param = params; param; param = param->next) {
            if (!local_decl && !is(";")) {
                old->name = param->name;
                old->type = param->type;
            }
            if (param->has_default) {
                old->has_default = true;
                old->default_value = param->default_value;
                old->default_expression = param->default_expression;
            }
            old = old->next;
        }
        if (c_linkage && strlen(sym->link_name) != name.length)
            return fail("conflicting language linkage");
    } else {
        sym = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
        if (!sym)
            return fail("out of memory");
        sym->name = name;
        sym->hidden_friend = grantor != nullptr;
        sym->overload = head;
        sym->is_constexpr = compile_time;
        sym->infer_return = infer;
        sym->infer_reference = infer && returns_reference;
        sym->infer_forwarding = sym->infer_reference && returns_rvalue;
        sym->infer_const = sym->infer_reference && type->base->read_only;
        sym->exact_return = exact_return;
        sym->returns_reference = returns_reference;
        sym->returns_rvalue = returns_rvalue;
        sym->nonthrowing = nonthrowing;
        sym->arity = arity;
        sym->variadic = variadic;
        sym->owner = owner;
        sym->is_static = is_static;
        sym->is_const = is_const;
        sym->is_volatile = is_volatile;
        sym->ref_qualifier = ref_qualifier;
        sym->conversion = conversion;
        if (conversion) {
            ConversionFunction *entry = (ConversionFunction *)unit->persistent.alloc(sizeof(ConversionFunction));
            if (!entry) return fail("out of memory");
            *entry = {sym, unit->conversions};
            unit->conversions = entry;
        }
        sym->direct_only = direct_only;
        sym->constructor = constructor;
        sym->template_constructor = template_ctor;
        sym->destructor = destructor;
        sym->access = access;
        sym->internal = internal || (unnamed_scope && !local_decl);
        sym->block_only = local_decl;
        sym->type = type;
        sym->params = params;
        if (variadic) {
            for (Parameter *p = params; p; p = p->next)
                if (p->type->kind == RECORD)
                    return fail("variadic functions require scalar named parameters");
        }
        if (!parameter_slots(sym)) return false;
        if (!owner && !local_decl) {
            for (ScopeName *s = names; s; s = s->next) {
                if (s->is_namespace || !same(name, s->qualified)) continue;
                sym->namespace_name = s->area;
                sym->spelling = s->spelling;
                break;
            }
        }
        bool mangle = !c_linkage && (owner || sym->namespace_name.length ||
                                      (arity >= 0 && (owner || !matches(name, "main"))));
        sym->link_name = linkage_name(&unit->persistent, sym, mangle);
        if (!sym->link_name)
            return fail("out of memory");
        sym->next = unit->symbols;
        unit->symbols = sym;
    }
    if (grantor) {
        FriendAccess *grant = (FriendAccess *)unit->persistent.alloc(sizeof(FriendAccess));
        if (!grant) return fail("out of memory");
        *grant = {grantor, sym->friends};
        sym->friends = grant;
    } else if (!local_decl) sym->hidden_friend = false;
    if (shared) sym->is_inline = true;
    if (!local_decl) sym->block_only = false;
    if (owner && in_class && arity >= 0 && !redeclared &&
        !virtual_member(sym, declared_virtual, overrides, sealed)) return false;
    if (arity >= 0 && take(";")) return true;
    // Discarded calls still require a valid substituted signature. Only
    // placeholder returns require a body to determine the call's type.
    if (declaration_only && !infer && instantiating && same(name, instance_name)) return true;
    if (arity < 0) {
        if (alignment && alignment < type->align) return fail("alignment weaker than natural alignment");
        if (alignment && (sym->object_alignment || sym->defined) && alignment != sym->object_alignment)
            return fail("conflicting object alignment");
        if (alignment) sym->object_alignment = alignment;
        if (external && !deduced_init && (is(";") || is(","))) return true;
        if (alignment != sym->object_alignment) return fail("missing alignment on object definition");
    }
    if (arity < 0 && external && in_class) {
        // The initializer supplies a constant, but taking its address still
        // requires a separate namespace-scope definition for storage.
        if (!take("=") && !is("{")) return fail("expected static member initializer");
        bool braces = take("{");
        Node *value = scalar(expr(), type);
        int64_t number;
        if (!value || !accepts(type, value) || !evaluate(value, &number))
            return fail("expected constant integral member initializer");
        if (braces && (!expect("}", "expected '}'") || narrowed(type, number) != number))
            return fail("invalid braced member initializer");
        sym->constant_value = (int64_t *)unit->persistent.alloc(sizeof(int64_t));
        if (!sym->constant_value) return fail("out of memory");
        *sym->constant_value = narrowed(type, number);
        return true;
    }
    if (sym->defined)
        return fail("duplicate definition");
    sym->defined = true;
    if (arity >= 0 && take("=")) {
        if (take("0")) {
            if (!sym->virtual_slot || !in_class) return fail("pure specifier requires a virtual function");
            sym->pure = true;
            sym->defined = false;
            return semi();
        }
        if (take("delete")) {
            if (redeclared || local_decl || (!owner && matches(name, "main")))
                return fail("deleted definition must be the first declaration of a non-main function");
            sym->deleted = true;
            return expect(";", "expected ';' after deleted definition");
        }
        if (!take("default") || !owner || is_static || variadic || saw_default)
            return fail("expected defaultable special member");
        Parameter *arg = params->next;
        bool self_ref = arity == 2 && arg->reference &&
                        same_unqualified_type(owner, arg->type->base) &&
                        !(arg->rvalue && arg->type->base->read_only);
        bool assignment = matches(name, "@aS") && !is_const && !is_volatile && returns_reference &&
                          !returns_rvalue && same_type(type->base, owner) && self_ref;
        if (!(destructor || (constructor && (arity == 1 || self_ref)) || assignment))
            return fail("invalid defaulted special member signature");
        if (!expect(";", "expected ';' after defaulted definition")) return false;
        sym->defaulted = true;
        sym->defaulted_late = redeclared;
    }
    if (arity < 0) {
        if (abstract_object(type)) return fail("cannot instantiate an abstract class");
        bool lifetime = nontrivial(type, 0);
        Type *element = compile_time ? record_element(type) : nullptr;
        bool constant_class = compile_time && (literal_record(type) || literal_record(element)) &&
                              !initializer_list_type(type);
        if (element && !is("=") && !is("{") && !special(element, true))
            return fail("expected constant array initializer");
        if (lifetime && !constant_class && (owner || shared || compile_time || deduced_init))
            return fail("unsupported global object lifetime");
        if (!type->size)
            return fail("incomplete global type");
        sym->offset = data_offset(unit, type, alignment);
        sym->size = type->size;
        if (!unit->data.resize(sym->offset + sym->size))
            return fail("data section too large");
        Node *object = nullptr;
        if (lifetime || parsed) {
            object = node(VAR);
            if (!object) return false;
            object->type = type;
            object->symbol = sym;
        }
        Symbol *ctor = lifetime ? special(type, true) : nullptr;
        if (constant_class && (element || parsed || lifetime || deduced_init || is("="))) {
            global_expression = true;
            initializing_record = sym;
            bool ok = constant_definition(sym, deduced_init, parsed);
            global_expression = false;
            initializing_record = nullptr;
            return ok;
        }
        if (parsed || ctor || constructor_template(type)) {
            global_expression = true;
            Node *init = parsed ? init_class(object, parsed) : construct(ctor, object, take("="));
            global_expression = false;
            if (!init || !lifetime_function(sym, init, false)) return false;
        } else if (sym->constant_value) {
            if (is("=") || is("{")) return fail("repeated static member initializer");
            for (int i = 0; i < type->size; ++i)
                unit->data.data[sym->offset + i] = (unsigned char)((uint64_t)*sym->constant_value >> (8 * i));
        } else if (deduced_init || is("=") || is("{")) {
            if (compile_time && (type->kind == RECORD || scalar_array(type) || pointer_table(type))) {
                if (type->kind == RECORD) {
                    take("=");
                    if (!is("{")) return fail("expected braced constant record");
                }
                sym->constant_object = (ConstantObject *)unit->persistent.alloc(sizeof(ConstantObject));
                if (!sym->constant_object) return fail("out of memory");
                if (!initializer_list_type(type)) sym->constant_object->array_symbol = sym;
                if (type->kind == ARRAY) {
                    sym->constant_object->array_type = type;
                    sym->constant_object->count = type->extent;
                    sym->constant_object->constructing = true;
                }
                initializing_record = sym;
            }
            global_expression = (!in_class || is_static) && !fn.symbol;
            Node *init = deduced_init ? init_value(type, 0, sym, 0, deduced_init) :
                                       declared_value(type, 0, sym);
            global_expression = false;
            if (!init) return false;
            if (compile_time && type->kind == ARRAY) sym->constant_object->constructing = false;
            initializing_record = nullptr;
            if (lifetime && needs_constructor(type, 0) && !lifetime_function(sym, init, false)) return false;
            if (!compile_time && (floating(type) || type->kind == MEMBER_POINTER)) sym->constant_value = nullptr;
        } else if (has_defaults(type) || needs_constructor(type, 0)) {
            Node *init = fill_defaults(type, nullptr, node(BLOCK), 0, sym);
            if (!init || (lifetime && needs_constructor(type, 0) && !lifetime_function(sym, init, false)))
                return false;
        } else if (type->read_only || reference_fields(type)) {
            return fail("object requires an initializer");
        }
        // Static storage has an address even when its contents cannot be read.
        // Copying an empty closure never reads mutable storage. Preserve
        // its empty constant value when passed to a generic lambda.
        if (!compile_time && (scalar_array(type) || (type->kind == RECORD && !initializer_list_type(type) &&
            (type->fields || !lambda_type(type)))) && !sym->constant_object) {
            ConstantObject *range = (ConstantObject *)unit->persistent.alloc(sizeof(ConstantObject));
            if (!range) return fail("out of memory");
            range->address_only = true;
            range->array_symbol = sym;
            range->array_type = type;
            range->count = type->kind == ARRAY ? type->extent : 1;
            sym->constant_object = range;
        }
        if (lifetime) {
            Node *previous = cleanups;
            if (!schedule(object, 0)) return false;
            if (cleanups != previous && !lifetime_function(sym, cleanup(previous), true)) return false;
            cleanups = previous;
        }
        return true;
    }
    if (!in_class && defer_definition && !sym->body_requested && !sym->virtual_slot) {
        sym->deferred_body = save_context(lexer, tok, 0);
        return sym->deferred_body != nullptr;
    }
    if (!in_class)
        return definition(sym);
    // Save a cursor into the translation unit. Later members must be visible.
    PendingBody *body = (PendingBody *)unit->persistent.alloc(sizeof(PendingBody));
    if (!body)
        return fail("out of memory");
    *body = {lexer, tok, sym, pending, method_pack};
    pending = body;
    sym->is_inline = true;
    if (sym->defaulted) return true;
    bool handlers = !destructor && take("try");
    if (constructor && !skip_member_initializers()) return false;
    if (!expect("{", "expected member body"))
        return false;
    int braces = 1;
    while (braces) {
        if (tok.kind == TK_END || state->error.message)
            return fail("unterminated member function");
        if (is("{"))
            ++braces;
        else if (is("}"))
            --braces;
        next();
    }
    return !handlers || skip_handlers();
}

// Compile only the bodies collected by this class. The outer function
// keeps its own stack slots, control flow, temporaries and cleanup list.
bool Parser::local_methods(PendingBody *before) {
    if (pending == before) return true;
    if (template_depth >= 64) return fail("excessive local class nesting");
    Parser child = {};
    child.unit = unit;
    child.state = state;
    child.names = names;
    child.imports = imports;
    child.area = area;
    child.aliases = aliases;
    child.enumerators = enumerators;
    child.generics = generics;
    child.enclosing_locals = locals;
    child.template_depth = template_depth + 1;
    child.pending = pending;
    PendingBody *last = pending;
    while (last->next != before) last = last->next;
    last->next = nullptr;
    pending = before;
    return child.finish_pending();
}

bool Parser::finish_pending() {
    Lexer save = lexer;
    Token resume = tok;
    while (pending) {
        PendingBody *body = pending;
        pending = pending->next;
        lexer = body->lexer;
        tok = body->first;
        Token saved_pack = pack_argument;
        pack_argument = body->pack_argument;
        if (!definition(body->symbol))
            return false;
        pack_argument = saved_pack;
    }
    lexer = save;
    tok = resume;
    return true;
}

Node *Parser::member_initializer(Node *group) {
    if (union_type(fn.symbol->owner) && group->left) return bad("multiple active union members");
    Token name = tok;
    int index = 1;
    Field *fields = lifetime_fields(fn.symbol->owner);
    Field *field = fields;
    while (field && (!field->name.length || (!same(field->name, name) && !variant_named(field, name)))) {
        field = field->next;
        ++index;
    }
    Field *group_field = field;
    bool injected = field && anonymous_union(field);
    if (injected) field = variant_named(field, name);
    if (field && expanding) return bad("cannot expand a field initializer");
    if (field) next();
    else {
        Type *base = base_type();
        if (!base || base->kind != RECORD) return bad("expected a direct base or field initializer");
        if (base->name == fn.symbol->owner->name) {
            if (group->left || expanding || (!is("(") && !is("{")))
                return bad("a delegating constructor requires a sole initializer");
            Node *self = receiver();
            if (!self) return nullptr;
            Node *action = construct(special(base, true), self, false);
            if (!action || is(",")) return bad("a delegating constructor requires a sole initializer");
            Node *invoke = action;
            if (action->kind == BLOCK && action->left && action->left->kind == ZERO_FILL)
                invoke = action->left->next;
            if (!invoke || invoke->kind != EXPR || invoke->left->kind != CALL ||
                !invoke->left->symbol->constructor || invoke->left->symbol->owner->name != base->name)
                return bad("expected delegating constructor call");
            Symbol *target = invoke->left->symbol;
            for (Symbol *s = target; s; s = s->delegates_to)
                if (s == fn.symbol) return bad("constructor delegation cycle");
            if (fn.symbol->is_constexpr && !target->is_constexpr && !target->defaulted)
                return bad("constexpr constructor delegates to a non-constexpr constructor");
            fn.symbol->delegates_to = target;
            if (fn.symbol->context_slot) {
                if (!base_action(invoke)) return nullptr;
            }
            group->left = action;
            return group;
        }
        index = 1;
        field = fields;
        if (base_offset(fn.symbol->owner, base) == -2 && virtual_base(fn.symbol->owner, base))
            return bad("ambiguous virtual base initializer");
        while (field && !field->name.length && (field->sharing < 0 || field->type->name != base->name)) {
            field = field->next;
            ++index;
        }
        if (!field || field->name.length) return bad("expected direct base initializer");
    }
    Node *init = nullptr;
    if (!field->name.length) {
        Node *part = direct_base(receiver(), field);
        if (!part) return nullptr;
        Symbol *ctor = special(field->type, true);
        Lexer ahead = lexer;
        Token end = {};
        bool empty_parens = is("(") && next_token(&ahead, &end, &state->error) && matches(end, ")");
        if (constructor_template(field->type)) init = construct(ctor, part, false, true);
        else if (ctor) init = base_action(call(ctor, part));
        else if (has_vptr(field->type) || (empty_parens && !empty_class(field->type))) {
            // Initialize in place. A base may be abstract or contain members
            // that retain their own address, even without a user constructor.
            bool list = take("{");
            if ((!list && !take("(")) || !take(list ? "}" : ")"))
                return bad("expected empty base initializer");
            Node *zero = node(ZERO_FILL, part);
            if (!zero) return nullptr;
            zero->next = fill_defaults(field->type, part, node(BLOCK));
            if (!zero->next) return nullptr;
            init = node(BLOCK, zero);
        } else {
            Node *value = temporary_record(field->type);
            if (!value) return nullptr;
            if (empty_class(field->type)) init = node(EXPR, value);
            else {
                Node *assign = node(ASSIGN, part, value);
                if (!assign) return nullptr;
                assign->type = part->type;
                init = node(EXPR, assign);
            }
        }
    } else if (scalar_array(field->type) && take("(")) {
        if (!close()) return nullptr;
        Node *part = injected ? member(receiver(), name, false) : direct_base(receiver(), field);
        if (!part) return nullptr;
        init = node(ZERO_FILL, part);
    } else if ((field->type->kind == ARRAY || field->type->kind == RECORD) && is("{")) {
        init = subobject_initializer(injected ? member(receiver(), name, false) : direct_base(receiver(), field));
    } else if (special(field->type, true) || constructor_template(field->type)) {
        Node *part = injected ? member(receiver(), name, false) : direct_base(receiver(), field);
        if (!part) return nullptr;
        init = construct(special(field->type, true), part, false);
    } else if (field->type->kind == RECORD) {
        Node *part = injected ? member(receiver(), name, false) : direct_base(receiver(), field);
        if (!expect("(", "expected member initializer")) return nullptr;
        if (take(")")) {
            Node *zero = node(ZERO_FILL, part);
            if (!zero) return nullptr;
            zero->next = fill_defaults(field->type, part, node(BLOCK));
            if (!zero->next) return nullptr;
            init = node(BLOCK, zero);
        } else {
            Node *value = expr();
            if (!close()) return nullptr;
            if (!value || !same_unqualified_type(field->type, value->type))
                return bad("incompatible class member initializer");
            if (nontrivial(field->type, 0)) init = copy_part(part, value, false, false, 0);
            else {
                Node *store = node(ASSIGN, part, value);
                if (!store) return nullptr;
                store->type = field->type;
                init = node(EXPR, store);
            }
        }
    } else {
        Node *dest = member(receiver(), name);
        bool ref_member = dest && dest->kind == DEREF && dest->declared_reference;
        if (ref_member) dest = dest->left;
        if (!dest || dest->kind != MEMBER || nontrivial(dest->type, 0) || dest->type->kind == ARRAY)
            return bad("expected scalar or trivial field initializer");
        bool braces = take("{");
        if (!braces && !expect("(", "expected '('")) return nullptr;
        const char *end = braces ? "}" : ")";
        Node *value = nullptr;
        if (!arguments(&value, end, nullptr, nullptr) || (value && value->next))
            return bad("expected at most one scalar member initializer");
        if (!value) {
            if (ref_member) return bad("reference member requires an initializer");
            value = node(NUM);
            if (value && (enum_type(dest->type) || dest->type->kind == NULLPTR_TYPE ||
                          dest->type->kind == POINTER)) value->type = dest->type;
            if (dest->type->kind == MEMBER_POINTER) value = null_member(dest->type);
        }
        if (ref_member) value = member_reference(field, value);
        if (!value || !accepts(dest->type, value)) return bad("invalid field initializer");
        Node *assign = node(ASSIGN, dest, convert(dest->type, value));
        if (!assign) return nullptr;
        assign->type = dest->type;
        init = node(EXPR, assign);
    }
    if (!init) return nullptr;
    if (group_field && field->type->kind == RECORD && (injected || union_type(fn.symbol->owner))) {
        // Preserve selection even when the constructed object has no data
        // or its first scalar occupies the same byte as another variant.
        init = node(BLOCK, init);
        if (!init) return nullptr;
        init->variant = field;
        init->result_slot = group_field->offset;
    }
    Node **link = &group->left;
    while (*link && (*link)->value < index) link = &(*link)->next;
    if (*link && (*link)->value == index) return bad("duplicate subobject initializer");
    init->value = index;
    init->next = *link;
    *link = init;
    return group;
}

Node *Parser::member_initializers() {
    Node *group = node(BLOCK);
    if (!group || !take(":")) return group;
    do {
        Lexer start = lexer, end = lexer;
        Token first = tok;
        bool expand = false;
        if (!base_pattern(true, &end, &expand)) return nullptr;
        if (!expand) {
            if (!member_initializer(group)) return nullptr;
            continue;
        }
        for (PackItem *item = pack; item; item = item->next) {
            expanding = item;
            lexer = start;
            tok = first;
            if (same(first, pack_type)) tok = item->type_name;
            if (!member_initializer(group)) return nullptr;
            if (!is("...") || lexer.offset != end.offset) return bad("invalid initializer expansion");
        }
        expanding = nullptr;
        lexer = end;
        next();
    } while (take(","));
    return group;
}

// Save the completed prefix after each member initializer. Unlike normal
// automatic cleanups these actions run only when construction escapes.
bool Parser::constructor_unwind(Node *initial) {
    Type *owner = fn.symbol->owner;
    if (union_type(owner)) return true;
    Node *self = receiver();
    if (!self) return false;
    Node *outer = cleanups;
    cleanups = nullptr;
    if (fn.symbol->delegates_to) {
        if (!schedule(self, 0)) return false;
        initial->unwind = cleanups;
    } else {
        Node **cursor = &initial->left;
        int index = 0;
        for (Field *f = lifetime_fields(owner); f; f = f->next) {
            ++index;
            if (f->sharing < 0 || (f->sharing > 0 && abstract_object(owner)) ||
                !nontrivial(f->type, 0)) continue;
            Node *stop = cleanups;
            Node *part = direct_base(self, f);
            if (!part || !schedule(part, 0, !f->name.length)) return false;
            if (cleanups == stop) continue;
            if (f->sharing > 0) {
                Node *conditional = complete_action(self, cleanup(stop));
                if (!conditional) return false;
                conditional->next = stop;
                cleanups = conditional;
            }
            while (*cursor && (*cursor)->value < index) cursor = &(*cursor)->next;
            if (!*cursor || (*cursor)->value != index) {
                // Trivial default initialization can still require destruction.
                Node *ready = node(BLOCK);
                if (!ready) return false;
                ready->value = index;
                ready->next = *cursor;
                *cursor = ready;
            }
            (*cursor)->unwind = cleanups;
            cursor = &(*cursor)->next;
        }
    }
    cleanups = outer;
    return true;
}

bool Parser::definition(Symbol *sym) {
    if (abstract_object(sym->type)) return fail("abstract result type");
    for (Parameter *p = sym->params; p; p = p->next)
        if (abstract_object(p->type)) return fail("abstract parameter type");
    if (sym->type->kind == RECORD && !sym->type->size)
        return fail("expected complete record result");
    fn = {};
    labels = nullptr;
    branches = nullptr;
    static_index = 0;
    local_index = 0;
    locals = active_lambda ? active_lambda->statics : nullptr;
    cleanups = nullptr;
    loop_base = nullptr;
    for (Parameter *p = sym->params; p; p = p->next) {
        if (!add_local(p->name, p->abi_pointer ? p->abi_pointer : p->type, true))
            return false;
        locals->indirect = p->abi_pointer != nullptr;
        locals->reference = p->reference || locals->indirect;
        locals->rvalue = p->rvalue;
        p->local_slot = locals->slot;
    }
    fn.symbol = sym;
    if ((sym->constructor || sym->destructor) && sym->owner->info && sym->owner->info->virtuals) {
        Node *context = hidden(&ulong_type);
        if (!context || !table_group(sym->owner, sym->owner, 0)) return false;
        sym->context_slot = context->value;
    }
    if (sym->variadic) {
        fn.frame = align_to(fn.frame, 16) + 176;
        fn.save_area = fn.frame;
    }
    bool handlers = !sym->defaulted && !sym->destructor && take("try");
    Node *initial = nullptr;
    bool transfer = sym->defaulted && sym->arity == 2;
    if (transfer) {
        Parameter *arg = sym->params->next;
        Node *ptr = stored_part(arg->type, arg->local_slot, nullptr, 0);
        Node *source = node(DEREF, ptr);
        Node *self = receiver();
        if (!ptr || !source || !self) return false;
        source->type = arg->type->base;
        source->xvalue = arg->rvalue;
        if (union_type(sym->owner)) {
            Node *store = node(ASSIGN, self, source);
            if (!store) return false;
            store->type = self->type;
            initial = node(EXPR, store);
        } else initial = copy_fields(self, source, !sym->constructor, 0);
        if (!initial) return false;
    } else if (sym->constructor) {
        initial = sym->defaulted ? node(BLOCK) : member_initializers();
        if (!initial) return false;
        // The target already initialized all bases, fields and the vptr.
        if (!sym->delegates_to) {
            Node *self = receiver();
            if (!self || !fill_defaults(sym->owner, self, initial, 0, nullptr, 0, 0, 0, false,
                                        sym->is_constexpr)) return false;
        }
        int index = 0;
        if (union_type(sym->owner) && sym->is_constexpr && sym->owner->fields && !initial->left)
            return fail("constexpr union constructor must select a member");
        for (Field *field = lifetime_fields(sym->owner); field; field = field->next) {
            if (sym->delegates_to || union_type(sym->owner)) break;
            ++index;
            if (field->sharing < 0 || (field->sharing > 0 && abstract_object(sym->owner))) continue;
            bool required = sym->is_constexpr && (field->type->kind < VOID_TYPE || scalar_array(field->type) ||
                            record_element(field->type) || anonymous_union(field));
            if (!required && !field->reference && !reference_fields(field->type)) continue;
            Node *entry = initial->left;
            while (entry && entry->value != index) entry = entry->next;
            if (!entry) return fail(required ? "uninitialized constexpr member" : "uninitialized reference member");
        }
    }
    if (sym->constructor && !transfer && !constructor_unwind(initial)) return false;
    if (!handlers && !sym->defaulted && !expect("{", "expected '{' or ';'"))
        return false;
    if (sym->destructor) {
        if (has_vptr(sym->owner)) {
            initial = install_table(sym->owner, receiver());
            if (!initial) return false;
        }
        for (Field *f = lifetime_fields(sym->owner); f; f = f->next) {
            if (union_type(sym->owner)) break;
            if (f->sharing < 0 || !nontrivial(f->type, 0)) continue;
            Node *stop = cleanups;
            Node *self = receiver();
            Node *field = f->name.length ? member(self, f->name) : direct_base(self, f);
            if (!field || !schedule(field, 0, !f->name.length)) return false;
            if (f->sharing > 0 && cleanups != stop) {
                Node *guard = complete_action(self, cleanup(stop));
                if (!guard) return false;
                guard->next = stop;
                cleanups = guard;
            }
        }
    }
    if (handlers) {
        Node *region = try_block(true);
        if (!region) return false;
        if (initial) {
            initial->next = region->left->left;
            region->left->left = initial;
            initial = nullptr;
        }
        fn.body = node(BLOCK, region);
    } else fn.body = sym->defaulted ? node(BLOCK) : block();
    if (fn.body && transfer && !sym->constructor) {
        Node *self = receiver();
        if (!self) return false;
        fn.body->left = node(RETURN, self->left);
        if (!fn.body->left) return false;
    }
    if (sym->infer_reference && !sym->return_known) return fail("expected return expression for auto reference");
    if (sym->infer_return) sym->return_known = true;
    if (implicit_constexpr && active_lambda &&
        (sym->returns_reference || sym->type->kind <= NULLPTR_TYPE || sym->type->kind == MEMBER_POINTER ||
         sym->type->kind == POINTER || literal_record(sym->type))) sym->is_constexpr = true;
    if (sym->is_constexpr && !sym->returns_reference && sym->type->kind > NULLPTR_TYPE && sym->type->kind != MEMBER_POINTER &&
        sym->type->kind != POINTER && !literal_record(sym->type))
        return fail("expected constexpr scalar or literal record result");
    if (!fn.body || state->error.message || !resolve_branches())
        return false;
    if (initial) {
        initial->next = fn.body->left;
        fn.body->left = initial;
    }
    fn.body = leave_scope(fn.body, nullptr);
    if (!fn.body)
        return false;
    if (!emit_function(&fn)) return false;
    if (sym->is_constexpr || (sym->constructor && sym->defaulted && !sym->defaulted_late &&
                              sym->arity == 1 && literal_record(sym->owner))) {
        sym->constant_body = fn.body;
        unit->persistent.absorb(&temporary);
    }
    return true;
}

// Include compiler-generated functions in text layout and pass statistics.
bool Parser::emit_function(Function *function) {
#ifdef TCPP_WITH_PASSES
    const Pass *pass = state->pass;
    if (pass && pass->on_function)
        pass->on_function(&state->stats, function);
#endif
    if (!x86_64_generate(unit, function)) return fail("cannot emit function");
#ifdef TCPP_WITH_PASSES
    if (pass && pass->on_x86_64_code) {
        Symbol *sym = function->symbol;
        FunctionCode code = {sym->link_name, unit->text.data + sym->offset, sym->size};
        pass->on_x86_64_code(&state->stats, &code);
    }
#endif
    return true;
}

static bool parse_fragment(TCPPState *state, Source source, Unit *unit) {
    Parser p = {};
    p.lexer = {source, 0, {1, 1}};
    p.state = state;
    p.unit = unit;
    p.next();
    while (p.tok.kind != TK_END) {
        if (!p.top_level() || !p.finish_pending())
            return false;
        p.fn = {};
        p.locals = nullptr;
        p.temporary.clear();
    }
    return !state->error.message;
}

bool parse_unit(TCPPState *state, Source source, Unit *unit) {
    if (!parse_fragment(state, source, unit)) return false;
    int order[8] = {6, 7, 4, 5, 2, 3, 0, 1};
    for (int i = 0; i < 8; ++i) {
        int index = order[i];
        Symbol *sym = unit->storage_ops[index];
        if (!sym || sym->defined) continue;
        const char *code = storage_definitions[index];
        if (!parse_fragment(state, {code, strlen(code)}, unit) || !sym->defined) return false;
    }
    return true;
}

// Evaluate integers in target widths. Use unsigned arithmetic for raw bits
// and check division, shifts and signed overflow before evaluating them.
static int64_t narrowed(Type *type, int64_t value) {
    type = representation(type);
    if (type->kind == BOOL_TYPE) return value != 0;
    if (type->kind == CHAR_TYPE || type->kind == SCHAR_TYPE) return (int8_t)value;
    if (type->kind == UCHAR_TYPE) return (uint8_t)value;
    if (type->kind == SHORT_TYPE) return (int16_t)value;
    if (type->kind == USHORT_TYPE) return (uint16_t)value;
    if (type->kind == UINT_TYPE) return (uint32_t)value;
    if (type->kind == INT_TYPE) return (int32_t)value;
    return value;
}

struct ConstantVariable {
    int slot;
    ConstantObject *value;
    ConstantVariable *next;
    bool owns_array;
};

struct ConstantFrame {
    Arena storage;
    ConstantCell *cells;
    ConstantObject *receiver;
    Arena *construction;
    ConstantObject *output;
    Arena *output_storage;
    ConstantObject **array_output;
    Symbol **method_output;
    bool returned_null;
    ConstantVariable *records;
    ConstantObject *temporaries;

    void expire(ConstantObject *stop) {
        while (temporaries != stop) {
            temporaries->expired = true;
            temporaries = temporaries->next_temporary;
        }
    }

    ConstantObject *record(int slot) {
        for (ConstantVariable *p = records; p; p = p->next)
            if (p->slot == slot) return p->value;
        return nullptr;
    }

    bool bind(int slot, ConstantObject *value, bool owns_array = false) {
        if (!value) return false;
        ConstantVariable *p = (ConstantVariable *)storage.alloc(sizeof(ConstantVariable));
        if (!p) return false;
        *p = {slot, value, records, owns_array};
        records = p;
        return true;
    }

    ConstantCell *cell(int slot, bool create) {
        for (ConstantCell *c = cells; c; c = c->next)
            if (c->slot == slot) return c;
        if (!create) return nullptr;
        ConstantCell *c = (ConstantCell *)storage.alloc(sizeof(ConstantCell));
        if (!c) return nullptr;
        *c = {slot, 0, cells, nullptr, false, nullptr, nullptr, nullptr};
        cells = c;
        return c;
    }
};

enum ConstantFlow { EVAL_ERROR, EVAL_NEXT, EVAL_RETURN, EVAL_BREAK, EVAL_CONTINUE };

struct ConstantEvaluation {
    ConstantFrame *frame;
    int budget, depth;
    Arena *views;

    // A view may be returned through several calls but never outlives
    // the evaluation. No caller or callee frame owns the view itself.
    ConstantObject *row(ConstantObject *root, Type *type, int offset) {
        ConstantObject *view = (ConstantObject *)views->alloc(sizeof(ConstantObject));
        if (!view) return nullptr;
        view->array_root = root->root_array();
        view->array_type = type;
        view->row_offset = root->row_offset + offset;
        view->count = type->kind == ARRAY ? type->extent : 1;
        return view;
    }

    // Locate the receiver in the final static object. A pointer to an
    // array element belongs to its innermost row, not to the entire matrix.
    ConstantObject *receiver_position(ConstantObject *object, Type *type, int offset, int64_t *index) {
        ConstantObject *root = object->root_array();
        if (!root->array_symbol || offset < 0) return nullptr;
        int pos = object->row_offset + offset;
        int start = 0;
        Type *part = root->array_symbol->type;
        for (int level = 0; level < 64; ++level) {
            if (pos < start || pos - start >= part->size) return nullptr;
            if (part->kind == ARRAY) {
                if (!part->base->size) return nullptr;
                int i = (pos - start) / part->base->size;
                if (same_unqualified_type(part->base, type) && pos == start + i * part->base->size) {
                    *index = i;
                    return row(root, part, start);
                }
                start += i * part->base->size;
                part = part->base;
                continue;
            }
            if (part->kind != RECORD || union_type(part)) return nullptr;
            if (pos == start && same_unqualified_type(part, type)) {
                *index = 0;
                return row(root, part, start);
            }
            Field *f = part->fields;
            while (f && (pos - start < f->offset || pos - start - f->offset >= f->type->size ||
                         (f->type->kind != RECORD && f->type->kind != ARRAY))) f = f->next;
            if (!f) return nullptr;
            start += f->offset;
            part = f->type;
        }
        return nullptr;
    }

    bool expression(Node *n, int64_t *result);
    bool resolve_address(Node *n, Symbol **address);
    bool resolve_method(Node *n, Symbol **address, int64_t *adjustment);
    bool bind_address(Node *n, ConstantCell *cell, Arena *storage);
    ConstantObject *array_position(Node *n, int64_t *index, Arena *temporaries = nullptr, bool *null_value = nullptr);
    ConstantCell *dereference(Node *n);
    bool invoke(Node *n, int64_t *result, ConstantObject *target = nullptr, Arena *storage = nullptr,
                ConstantObject **array_output = nullptr, bool *null_output = nullptr, Symbol **method_output = nullptr);
    bool initialize(ConstantObject *object, Arena *storage, Node *init, int slot);
    ConstantObject *object(Node *n, Arena *storage, bool extended = false, bool address = false);
    bool bind_list(int slot, Node *source) {
        // Assigning a new temporary to an existing list does not extend it.
        bool owns = source->kind == TEMPORARY && !frame->record(slot);
        ConstantObject *list = object(source, &frame->storage, owns);
        return frame->bind(slot, list, owns);
    }
    bool full_expression(Node *n, int64_t *value) {
        ConstantObject *stop = frame->temporaries;
        bool ok = expression(n, value);
        frame->expire(stop);
        return ok;
    }
    bool update(Node *n, int64_t *result);
    bool bind_closure(Node *setup, ConstantReceiver *enclosing = nullptr);
    bool immediate_closure(Node *sequence, int64_t *result, ConstantReceiver *enclosing = nullptr);
    int execute(Node *n, int64_t *result);
    int step(Node *n, int64_t *result);
};

static bool evaluate(Node *n, int64_t *result) {
    Arena views = {};
    ConstantEvaluation evaluation = {nullptr, 100000, 0, &views};
    return evaluation.expression(n, result);
}

static bool constant_method(Node *n, Symbol **method, int *adjustment) {
    Arena views = {};
    ConstantEvaluation evaluation = {nullptr, 100000, 0, &views};
    int64_t delta;
    if (!evaluation.resolve_method(n, method, &delta)) return false;
    if (adjustment) *adjustment = (int)delta;
    return adjustment || !delta;
}

// Local slots grow downwards, member displacements grow upwards. A
// constructor's hidden this and a hidden return pointer denote offset zero.
static int constant_offset(Node *dest, int slot) {
    int offset = 0;
    while (dest && dest->kind == MEMBER) {
        offset += dest->value;
        dest = dest->left;
    }
    if (!dest) return -1;
    if (dest->kind == RESULT_OBJECT) return offset;
    if (dest->kind == DEREF && dest->left->kind == VAR &&
        !dest->left->symbol && dest->left->value == 8) return offset;
    if (dest->kind != VAR || dest->symbol) return -1;
    return offset + slot - dest->value;
}

static Node *constructor_destination(Node *call) {
    for (Node *a = call->left; a; a = a->next)
        if (a->abi_slot == call->symbol->params->abi_slot && a->kind == ADDR)
            return a->left;
    return nullptr;
}

// Evaluate the emitted initializer in the caller's environment. Fields
// omitted from a braced initializer retain the zero-fill value.
bool ConstantEvaluation::initialize(ConstantObject *object, Arena *storage, Node *init, int slot) {
    if (!init || --budget < 0) return false;
    if (init->kind == ZERO_FILL) return true;
    if (init->kind == IF) {
        int64_t condition;
        return expression(init->left, &condition) &&
               initialize(object, storage, condition ? init->right : init->third, slot);
    }
    if (init->kind == INITIALIZE_INTO) {
        int offset = constant_offset(init->right, slot);
        ConstantObject part = {};
        part.subobject_of(object, offset);
        Arena scratch = {};
        return offset >= 0 && initialize(&part, &scratch, init->left, init->result_slot) &&
               object->append(storage, offset, &part);
    }
    if (init->kind == EXPR && init->left->kind == CALL &&
        (init->left->symbol->constructor || init->left->type->kind == RECORD)) {
        Node *call = init->left;
        int offset = call->symbol->constructor ? constant_offset(constructor_destination(call), slot) :
                                                slot - call->result_slot;
        ConstantObject part = {};
        part.subobject_of(object, offset);
        Arena scratch = {};
        int64_t ignored;
        return offset >= 0 && invoke(call, &ignored, &part, &scratch) &&
               object->append(storage, offset, &part);
    }
    if (init->kind == BLOCK) {
        if (init->closure_slot && init->closure_slot != slot && init->next &&
            init->next->kind == EXPR && init->next->left->kind == CALL && frame)
            return bind_closure(init);
        if (init->variant && !object->store(storage, init->result_slot, 0, init->variant)) return false;
        for (Node *p = init->left; p && p != init->right; p = p->next)
            if (!initialize(object, storage, p, slot)) return false;
        return true;
    }
    if (init->kind != EXPR || init->left->kind != ASSIGN) return false;
    Node *assignment = init->left;
    Node *dest = assignment->left;
    int offset = constant_offset(dest, slot);
    if (offset < 0) return false;
    if (dest->type->kind == RECORD) {
        Arena scratch = {};
        return object->append(storage, offset, this->object(assignment->right, &scratch));
    }
    int64_t value;
    Node *input = assignment->right;
    if (method_pointer(dest->type) && !dest->variant) {
        Symbol *method = nullptr;
        if (!resolve_method(input, &method, &value)) return false;
        // A constructor can overwrite the initial callback. Only its last
        // value may produce a relocation, even when that value is null.
        ConstantCell *cell = object->fields;
        while (cell && (cell->slot != offset || cell->key)) cell = cell->next;
        if (!cell) {
            if (!object->store(storage, offset, value)) return false;
            cell = object->fields;
        }
        cell->callback = method;
        cell->value = value;
        return true;
    }
    if (dest->type->kind >= VOID_TYPE && dest->type->kind != POINTER) return false;
    if (object_pointer(dest->type) && !dest->variant) {
        Arena scratch = {};
        bool null_value = false;
        ConstantObject *range = nullptr;
        if (input->this_pointer && input->type->base->kind == RECORD) {
            int pos = input->kind == ADDR ? constant_offset(input->left, slot) : 0;
            range = receiver_position(object, input->type->base, pos, &value);
        } else range = array_position(input, &value, &scratch, &null_value);
        if (!range && !null_value) return false;
        // Reassignment in a constructor supersedes the earlier relocation.
        if (frame && frame->construction == storage) {
            ConstantCell **link = &object->fields;
            while (*link && ((*link)->slot != offset || (*link)->key)) link = &(*link)->next;
            if (*link) *link = (*link)->next;
        }
        return object->store_position(storage, offset, range, value);
    }
    if (!frame && dest->kind == MEMBER && input->kind == SEQUENCE &&
        input->left->closure_slot && !input->third && constant_offset(dest->left, slot) == 0) {
        ConstantReceiver enclosing = {dest->left, object, storage, offset, -1};
        if (!immediate_closure(input, &value, &enclosing)) return false;
    } else if (!expression(input, &value)) return false;
    if (dest->type->kind == POINTER && value) return false;
    return object->store(storage, offset, narrowed(dest->type, value), dest->variant ? dest->variant : dest->bits);
}

static ConstantObject *constant_record(Arena *storage, Node *init, int slot, Symbol *destination) {
    Arena views = {};
    ConstantEvaluation evaluation = {nullptr, 100000, 0, &views};
    ConstantObject *o = (ConstantObject *)storage->alloc(sizeof(ConstantObject));
    if (!o) return nullptr;
    o->array_symbol = destination;
    return evaluation.initialize(o, storage, init, slot) ? o : nullptr;
}

ConstantObject *ConstantEvaluation::object(Node *n, Arena *storage, bool extended, bool address) {
    if (!n || --budget < 0) return nullptr;
    if (!frame && n->captured_name && n->constant_object) return n->constant_object;
    if (n->kind == VAR) {
        if (n->symbol && n->type->kind == RECORD && n->symbol->constant_object &&
            n->symbol->constant_object->address_only) return address ? n->symbol->constant_object : nullptr;
        if (!frame || n->symbol) return n->constant_object;
        ConstantObject *local = frame->record(n->value);
        return local ? local : n->constant_object;
    }
    if (n->kind == CHOOSE) {
        int64_t cond;
        return expression(n->left, &cond) ? object(cond ? n->right : n->third, storage) : nullptr;
    }
    if (frame && n->kind == SEQUENCE && n->left->closure_slot && !n->result_slot &&
        !n->third && n->right->kind == CALL && n->type->kind == RECORD)
        return bind_closure(n->left) ? object(n->right, storage) : nullptr;
    if (n->kind == CALL && n->type->kind == RECORD) {
        ConstantObject *out = (ConstantObject *)storage->alloc(sizeof(ConstantObject));
        int64_t ignored;
        return out && invoke(n, &ignored, out, storage) ? out : nullptr;
    }
    if (n->kind == TEMPORARY && n->right && initializer_list_type(n->type)) {
        // The caller owns a temporary used as an argument. A directly
        // initialized local or range instead lives to its scope exit.
        Type *element = n->type->fields->type->base;
        if (element->kind >= VOID_TYPE) return nullptr;
        ConstantObject *list = (ConstantObject *)storage->alloc(sizeof(ConstantObject));
        if (!list || !list->store(storage, 8, n->right->value)) return nullptr;
        list->count = n->right->value;
        list->elements = (ConstantObject *)storage->alloc(sizeof(ConstantObject));
        if (!list->elements) return nullptr;
        list->elements->count = list->count;
        list->elements->array_owner = storage;
        if (!extended && frame && storage == &frame->storage) {
            list->elements->next_temporary = frame->temporaries;
            frame->temporaries = list->elements;
        }
        Node *item = n->left->left;
        for (int i = 0; i < list->count; ++i) {
            if (!item || item->kind != EXPR || item->left->kind != ASSIGN) return nullptr;
            int64_t value;
            if (!expression(item->left->right, &value) ||
                !list->elements->store(storage, i * element->size, narrowed(element, value))) return nullptr;
            item = item->next;
        }
        return list;
    }
    if (n->kind == DEREF && n->left->kind == ADDR && n->type->kind == RECORD)
        return object(n->left->left, storage, false, address);
    if (n->kind == DEREF && n->left->kind == MEMBER && frame && frame->receiver &&
        frame->receiver->enclosing && n->left->value == frame->receiver->enclosing->capture_offset &&
        object(n->left->left, storage) == frame->receiver)
        return frame->receiver->enclosing->value;
    if (n->kind == DEREF && frame && n->left->kind == VAR && !n->left->symbol) {
        if (frame->receiver && n->left->value == 8) return frame->receiver;
        ConstantObject *bound = frame->record(n->left->value);
        if (bound) return bound;
    }
    if (n->type->kind == RECORD && (n->kind == MEMBER || n->kind == DEREF)) {
        ConstantObject *parent = nullptr;
        int start = 0;
        if (n->kind == MEMBER) {
            parent = object(n->left, storage, false, address);
            start = (int)n->value;
        } else {
            int64_t index;
            ConstantObject *range = array_position(n->left, &index, storage);
            if (!range || !range->array_type || index < 0 || index >= range->count) return nullptr;
            Type *element = range->array_type;
            if (element->kind == ARRAY) element = element->base;
            if (!same_unqualified_type(element, n->type)) return nullptr;
            parent = range->root_array();
            if (parent->address_only && !address) return nullptr;
            start = range->row_offset + (int)index * n->type->size;
        }
        if (!parent || n->mutable_member || (n->variant && !parent->selected(n->value, n->variant))) return nullptr;
        ConstantObject *part = (ConstantObject *)storage->alloc(sizeof(ConstantObject));
        if (!part || parent->root_array()->expired) return nullptr;
        // Copies use relative field offsets, but addresses retain the
        // original complete object and an absolute byte displacement.
        if ((parent->array_symbol || parent->array_type) && !parent->constructing &&
            !n->variant && !union_type(n->type)) {
            part->array_root = parent->root_array();
            part->array_type = n->type;
            part->row_offset = parent->row_offset + start;
        }
        for (ConstantCell *f = parent->fields; f; f = f->next) {
            int offset = f->slot - start;
            if (offset >= 0 && offset < n->type->size && !part->copy_cell(storage, offset, f))
                return nullptr;
        }
        return part;
    }
    bool materialized = n->kind == SEQUENCE && n->result_slot && !n->third;
    if ((!materialized && n->kind != TEMPORARY) || !integer_record(n->type)) return nullptr;
    ConstantObject *o = (ConstantObject *)storage->alloc(sizeof(ConstantObject));
    return o && initialize(o, storage, n->left, materialized ? n->result_slot : n->value) ? o : nullptr;
}

// A pointer into an immutable array retains the initialized object and a
// bounded element index. Its one-past position can be compared but not read.
ConstantObject *ConstantEvaluation::array_position(Node *n, int64_t *index, Arena *temporaries, bool *null_value) {
    if (!n || --budget < 0) return nullptr;
    *index = 0;
    if (!temporaries && frame) temporaries = &frame->storage;
    if (null_value) {
        *null_value = false;
        Node *literal = n->kind == CONVERT && object_pointer(n->type) ? n->left : n;
        int64_t null_bits;
        if (literal->type->kind == NULLPTR_TYPE && expression(literal, &null_bits)) {
            *null_value = true;
            return nullptr;
        }
        if (literal->kind == NUM && !literal->value &&
            (literal->type->kind < FLOAT_TYPE || object_pointer(literal->type))) {
            *null_value = true;
            return nullptr;
        }
    }
    if (n->kind == DEREF && scalar_pointer(n->type)) {
        int64_t pos;
        ConstantObject *table = array_position(n->left, &pos, temporaries);
        if (!table || !table->array_type || !pointer_table(table->array_type) ||
            pos < 0 || pos >= table->count) return nullptr;
        int offset = (int)pos * n->type->size;
        for (ConstantCell *cell = table->fields; cell; cell = cell->next) {
            if (cell->slot != offset) continue;
            *index = cell->value;
            if (!cell->array && null_value) *null_value = true;
            return cell->array;
        }
        if (!table->constructing && null_value) *null_value = true;
        return nullptr;
    }
    if (n->kind == VAR && object_pointer(n->type) && n->constant_address) {
        Symbol *array = n->constant_address->target;
        if (!array && null_value) *null_value = true;
        if (!array || !array->constant_object) return nullptr;
        *index = n->constant_address->index;
        if (!n->constant_address->range_type) return array->constant_object;
        return row(array->constant_object, n->constant_address->range_type, n->constant_address->row_offset);
    }
    if (n->kind == MEMBER && object_pointer(n->type) && temporaries &&
        !n->mutable_member && !n->variant && !initializer_list_type(n->left->type) &&
        !union_type(n->left->type)) {
        ConstantObject *owner = object(n->left, temporaries);
        if (!owner || owner->root_array()->expired) return nullptr;
        if (!owner->live_closure) {
            for (ConstantCell *c = owner->fields; c; c = c->next) {
                if (c->slot != n->value || c->key) continue;
                *index = c->value;
                if (!c->array && !c->value && null_value) *null_value = true;
                return c->array;
            }
            if (!owner->constructing && null_value) *null_value = true;
            return nullptr;
        }
    }
    if (n->kind == MEMBER && (scalar_array(n->type) || record_element(n->type)) && temporaries &&
        !n->mutable_member && !n->variant && !union_type(n->left->type)) {
        Node *base = n->left;
        bool temporary = base->kind == TEMPORARY || base->kind == CALL ||
                         (base->kind == SEQUENCE && base->result_slot);
        // An array subobject lives through the full expression that
        // materialized its owner. Never attach a scratch arena to a frame.
        Arena *storage = temporary && frame ? &frame->storage : temporaries;
        ConstantObject *owner = object(base, storage, false, true);
        if (!owner || owner->constructing || owner->root_array()->expired) return nullptr;
        if (!owner->array_symbol && !owner->array_type) {
            if (!temporary) return nullptr;
            owner->array_type = base->type;
            owner->array_owner = storage;
            owner->count = 1;
            if (frame) {
                owner->next_temporary = frame->temporaries;
                frame->temporaries = owner;
            }
        }
        return row(owner, n->type, (int)n->value);
    }
    if (n->kind == VAR && (scalar_array(n->type) || pointer_table(n->type) || record_element(n->type))) {
        ConstantObject *array = frame && !n->symbol ? frame->record(n->value) : nullptr;
        return array ? array : n->constant_object;
    }
    if (n->kind == CALL && n->type->kind == POINTER && !n->type->signature) {
        ConstantObject *array = nullptr;
        return invoke(n, index, nullptr, temporaries, &array, null_value) ? array : nullptr;
    }
    if (n->kind == CHOOSE && pointer_like(n->type)) {
        int64_t test;
        return expression(n->left, &test) ? array_position(test ? n->right : n->third, index, temporaries, null_value) : nullptr;
    }
    if (n->kind == DEREF && (scalar_array(n->type) || record_element(n->type))) {
        ConstantObject *array = array_position(n->left, index, temporaries);
        if (!array || !array->array_type) return nullptr;
        // A reference to an array already denotes the whole bound array.
        if (same_unqualified_type(array->array_type, n->type)) return array;
        if (*index >= array->count || !same_unqualified_type(array->array_type->base, n->type))
            return nullptr;
        int offset = array->row_offset + (int)*index * n->type->size;
        *index = 0;
        return row(array->root_array(), n->type, offset);
    }
    if (n->kind == ADDR && n->left->kind == DEREF) return array_position(n->left->left, index, temporaries, null_value);
    if (n->kind == ADDR && n->left->type->kind == RECORD && temporaries &&
        !union_type(n->left->type) && n->type->kind == POINTER && same_unqualified_type(n->left->type, n->type->base)) {
        ConstantObject *source = object(n->left, temporaries, false, true);
        if (!source || source->constructing || source->root_array()->expired) return nullptr;
        ConstantObject *root = source->root_array();
        if (!root->array_symbol && !(frame && root->array_owner)) return nullptr;
        return row(source, n->left->type, 0);
    }
    if (n->kind == ADDR && n->left->type->kind < VOID_TYPE) {
        Node *source = n->left;
        if (source->kind == VAR && source->symbol && source->symbol->is_constexpr &&
            source->symbol->type->kind < VOID_TYPE) return source->symbol->constant_object;
        if (source->kind == MEMBER && !source->bits && !source->variant && !source->mutable_member &&
            !union_type(source->left->type) && temporaries) {
            ConstantObject *owner = object(source->left, temporaries, false, true);
            if (owner && (owner->array_symbol || owner->array_type) && !owner->constructing && !owner->expired)
                return row(owner, source->type, (int)source->value);
        }
        return nullptr;
    }
    if (n->kind == ADDR && scalar_array(n->left->type)) return array_position(n->left, index, temporaries);
    if ((n->kind == PREINC || n->kind == POSTINC) && n->type->kind == POINTER) {
        int64_t ignored;
        ConstantObject *array = array_position(n->left, index, temporaries);
        if (!array || !update(n, &ignored)) return nullptr;
        if (n->kind == PREINC) *index += n->value;
        return array;
    }
    if ((n->kind == ADD || n->kind == SUB) && n->type->kind == POINTER) {
        bool right = pointer_like(n->right->type);
        Node *step = right ? n->left : n->right;
        bool empty = false;
        ConstantObject *array = array_position(right ? n->right : n->left, index, temporaries, &empty);
        int64_t amount;
        if (!array) {
            if (empty && null_value && expression(step, &amount) && !amount) *null_value = true;
            return nullptr;
        }
        if (!expression(step, &amount) || amount < -array->count || amount > array->count ||
            (amount < 0 && unsigned_integer(step->type))) return nullptr;
        *index += n->kind == SUB ? -amount : amount;
        return *index >= 0 && *index <= array->count ? array : nullptr;
    }
    if (!frame || n->type->kind != POINTER) return nullptr;
    // Evaluate the actual constexpr begin/end bodies. Only the list's
    // pointer field is special: its value is a symbolic backing array.
    if (n->kind == MEMBER && !n->value && initializer_list_type(n->left->type)) {
        ConstantObject *list = object(n->left, &frame->storage);
        if (!list || (!list->elements && list->count) || (list->elements && list->elements->expired)) return nullptr;
        return list->elements ? list->elements : list;
    }
    ConstantCell *cell = nullptr;
    if (n->kind == VAR && !n->symbol) cell = frame->cell(n->value, false);
    if (n->kind == MEMBER && frame->receiver && frame->receiver->live_closure &&
        object(n->left, &frame->storage) == frame->receiver) {
        cell = frame->receiver->fields;
        while (cell && cell->slot != n->value) cell = cell->next;
    }
    if (cell && !cell->array && !cell->target && null_value && object_pointer(n->type)) *null_value = true;
    if (!cell || !cell->array || cell->array->root_array()->expired) return nullptr;
    *index = cell->value;
    return cell->array;
}

// Pointer parameters refer only to live evaluator cells. Never manufacture
// target addresses from host pointers or from the bit pattern of an integer.
ConstantCell *ConstantEvaluation::dereference(Node *n) {
    if (!frame || n->kind != DEREF) return nullptr;
    if (n->left->kind == MEMBER && frame->receiver && frame->receiver->live_closure &&
        object(n->left->left, &frame->storage) == frame->receiver) {
        for (ConstantCell *field = frame->receiver->fields; field; field = field->next)
            if (field->slot == n->left->value) return field->target;
        return nullptr;
    }
    if (n->left->kind != VAR || n->left->symbol) return nullptr;
    ConstantCell *address = frame->cell(n->left->value, false);
    return address ? address->target : nullptr;
}

// Function symbols are independent of evaluator frame storage. Forward
// them across constexpr calls without creating integer or host addresses.
bool ConstantEvaluation::resolve_address(Node *n, Symbol **address) {
    n = function_operand(n);
    if (static_address(n, address)) return true;
    if (!frame || n->kind != VAR || n->symbol || !n->type->signature) return false;
    ConstantCell *source = frame->cell(n->value, false);
    if (!source) return false;
    *address = source->callback;
    return true;
}

// Carry symbolic methods and signed receiver displacements separately.
// Neither a host address nor a virtual slot number is a constant integer.
bool ConstantEvaluation::resolve_method(Node *n, Symbol **address, int64_t *adjustment) {
    if (!n || --budget < 0 || !method_pointer(n->type)) return false;
    if (n->kind == METHOD_VALUE) {
        int64_t ignored;
        if (n->left && !expression(n->left, &ignored)) return false;
        *address = n->symbol;
        *adjustment = 0;
        return true;
    }
    if (n->kind == MEMBER && !n->mutable_member && !n->variant) {
        Arena scratch = {};
        ConstantObject *owner = object(n->left, &scratch);
        if (!owner || owner->root_array()->expired || owner->address_only) return false;
        for (ConstantCell *c = owner->fields; c; c = c->next) {
            if (c->slot != n->value || c->key) continue;
            *address = c->callback;
            *adjustment = c->value;
            return true;
        }
        if (owner->constructing) return false;
        *address = nullptr;
        *adjustment = 0;
        return true;
    }
    if (n->kind == VAR) {
        if (frame && !n->symbol) {
            ConstantCell *source = frame->cell(n->value, false);
            if (source) {
                *address = source->callback;
                *adjustment = source->value;
                return true;
            }
        }
        if (!n->constant_address) return false;
        *address = n->constant_address->target;
        *adjustment = n->constant_address->index;
        return true;
    }
    if (n->kind == CONVERT) {
        if (!resolve_method(n->left, address, adjustment)) return false;
        if (*address) *adjustment += n->value;
        return true;
    }
    if (n->kind == CHOOSE) {
        int64_t condition;
        return expression(n->left, &condition) &&
               resolve_method(condition ? n->right : n->third, address, adjustment);
    }
    if (n->kind == CALL)
        return invoke(n, adjustment, nullptr, nullptr, nullptr, nullptr, address);
    return false;
}

bool ConstantEvaluation::bind_address(Node *n, ConstantCell *cell, Arena *storage) {
    if (--budget < 0) return false;
    if (n->kind == NUM && !n->value) return true;
    if (n->type->kind == NULLPTR_TYPE) {
        int64_t bits;
        return expression(n, &bits);
    }
    if (pointer_like(n->type)) {
        bool empty = false;
        cell->array = array_position(n, &cell->value, storage, &empty);
        if (cell->array || empty) return true;
    }
    if (frame && n->kind == VAR && !n->symbol && n->type->kind == POINTER) {
        ConstantCell *source = frame->cell(n->value, false);
        if (!source || source->array) return false;
        cell->target = source->target;
        return true;
    }
    if (n->kind == ADDR && n->left->kind == DEREF) {
        cell->target = dereference(n->left);
        return cell->target != nullptr;
    }
    if (n->kind == ADDR && n->left->kind == VAR && frame && !n->left->symbol) {
        cell->target = frame->cell(n->left->value, false);
        if (cell->target && n->left->type->read_only) cell->target->immutable = true;
        return cell->target != nullptr;
    }
    ConstantCell *target = (ConstantCell *)storage->alloc(sizeof(ConstantCell));
    if (!target) return false;
    cell->target = target;
    if (n->kind == ADDR && n->left->kind == VAR && n->left->constant_value) {
        target->value = *n->left->constant_value;
        target->immutable = true;
        return true;
    }
    if (n->kind != TEMPORARY || n->left->kind != EXPR || n->left->left->kind != ASSIGN)
        return false;
    Node *init = n->left->left;
    if (!expression(init->right, &target->value)) return false;
    target->value = narrowed(init->left->type, target->value);
    return true;
}

bool ConstantEvaluation::invoke(Node *n, int64_t *result, ConstantObject *target, Arena *storage,
                                ConstantObject **array_output, bool *null_output, Symbol **method_output) {
    Symbol *sym = n->symbol;
    ConstantFrame callee = {};
    Node *bound = n->right && n->right->kind == METHOD_TARGET ? n->right : nullptr;
    // An indirect call carries the pointer's signature for ABI and
    // noexcept, but only the proven target supplies a constexpr body.
    if (bound) {
        ConstantObject *receiver = object(bound->left, &callee.storage);
        int64_t delta;
        if (!receiver || !resolve_method(bound->right, &sym, &delta) || !sym ||
            sym->virtual_slot || !sym->owner || base_offset(bound->left->type, sym->owner) != delta)
            return false;
        if (delta) {
            ConstantObject *part = (ConstantObject *)callee.storage.alloc(sizeof(ConstantObject));
            if (!part) return false;
            for (ConstantCell *f = receiver->fields; f; f = f->next) {
                int64_t offset = f->slot - delta;
                if (offset >= 0 && offset < sym->owner->size && !part->copy_cell(&callee.storage, (int)offset, f))
                    return false;
            }
            receiver = part;
        }
        callee.receiver = receiver;
    } else if (n->right && !resolve_address(n->right, &sym)) return false;
    if (!sym || !sym->constant_body || depth >= 64) return false;
    // An uninitialized member cannot acquire a zero merely because the
    // constructor was defaulted. Require an actual value initialization.
    if (sym->constructor && sym->defaulted && !sym->is_constexpr && sym->owner->fields) {
        // Once member initializers make the default constructor nontrivial,
        // it must itself initialize each scalar for C++17 constant use.
        bool zero_only = n->value_initialized && !has_defaults(sym->owner, false);
        for (Field *f = sym->owner->fields; f; f = f->next) {
            if (f->has_default) continue;
            if ((f->type->kind < VOID_TYPE || f->type->kind == POINTER || scalar_array(f->type)) &&
                !zero_only) return false;
        }
    }
    // A reference to a record element uses the same bounded position
    // as a scalar reference. object() checks the element type on read.
    if (sym->returns_reference && (!array_output || sym->returns_rvalue || !object_pointer(sym->type)))
        return false;
    if ((sym->constructor || sym->type->kind == RECORD) != (target != nullptr)) return false;
    if ((sym->type->kind == POINTER) != (array_output != nullptr)) return false;
    if (method_pointer(sym->type) != (method_output != nullptr)) return false;
    callee.method_output = method_output;
    callee.array_output = array_output;
    // A temporary argument outlives the call. Materialize it in caller
    // storage if a returned iterator may refer to its backing array.
    Arena *arguments = array_output && storage ? storage : &callee.storage;
    if (sym->type->kind == RECORD) {
        callee.output = target;
        callee.output_storage = storage;
    }
    // Calls store arguments in reverse evaluation order, tagged by ABI slot.
    for (Node *arg = n->left; arg; arg = arg->next) {
        Parameter *p = sym->params;
        while (p && p->abi_slot != arg->abi_slot) p = p->next;
        if (!p) {
            // Unnamed arguments still have effects. No va_list cursor is
            // available in a C++17 core constant expression.
            if (!sym->variadic) return false;
            int64_t ignored;
            if (arg->type->kind == RECORD) {
                if (!object(arg, arguments)) return false;
            } else if (arg->type->signature) {
                Symbol *callback = nullptr;
                if (!resolve_address(arg, &callback)) return false;
            } else if (pointer_like(arg->type)) {
                ConstantCell address = {};
                if (!bind_address(arg, &address, arguments)) return false;
            } else if (!expression(arg, &ignored)) return false;
            continue;
        }
        if (sym->owner && !sym->is_static && p == sym->params) {
            if (bound) continue; // METHOD_TARGET already evaluated the receiver
            if (arg->kind != ADDR) return false;
            callee.receiver = sym->constructor ? target : object(arg->left, arguments);
            if (sym->constructor) callee.construction = storage;
            // Naming a live object need not read its value. A field read
            // below still requires a known constant object.
            if (!callee.receiver && arg->left->kind != VAR) return false;
            continue;
        }
        // Unknown arrays can still bind for size queries, but cannot be read.
        if (p->reference && p->type->base->kind == ARRAY && arg->kind == ADDR &&
            arg->left->kind == VAR && !arg->left->constant_object) continue;
        if (p->type->kind == RECORD || (p->reference && p->type->base->kind == RECORD)) {
            ConstantObject *value = nullptr;
            if (p->abi_pointer && arg->kind == SEQUENCE && arg->right->kind == ADDR) {
                value = (ConstantObject *)callee.storage.alloc(sizeof(ConstantObject));
                if (!value || !initialize(value, &callee.storage, arg->left, arg->right->left->value)) return false;
            } else {
                if (p->reference && arg->kind != ADDR) return false;
                value = object(p->reference ? arg->left : arg, arguments);
            }
            if (value && value->live_closure && !p->reference) {
                // A mutable call on a by-value parameter updates its copy.
                ConstantObject *copy = (ConstantObject *)callee.storage.alloc(sizeof(ConstantObject));
                if (!copy || !copy->append(&callee.storage, 0, value)) return false;
                copy->live_closure = true;
                value = copy;
            } else if (value && !p->reference && !initializer_list_type(p->type)) {
                // A by-value parameter does not refer to the argument's
                // storage, even if the argument is a static constant object.
                ConstantObject *copy = (ConstantObject *)callee.storage.alloc(sizeof(ConstantObject));
                if (!copy || !copy->append(&callee.storage, 0, value)) return false;
                copy->array_type = p->type;
                copy->array_owner = &callee.storage;
                value = copy;
            }
            if (!callee.bind(p->local_slot, value)) return false;
            continue;
        }
        ConstantCell *cell = callee.cell(p->local_slot, true);
        if (!cell) return false;
        if (method_pointer(p->type)) {
            if (!resolve_method(arg, &cell->callback, &cell->value)) return false;
            continue;
        }
        if (p->type->kind == POINTER) {
            if (p->type->signature) {
                if (!resolve_address(arg, &cell->callback)) return false;
            } else if (!bind_address(arg, cell, arguments)) return false;
            continue;
        }
        if (!expression(arg, &cell->value)) return false;
        cell->value = narrowed(p->type, cell->value);
    }
    if (sym->constructor && n->value_initialized && !union_type(sym->owner)) {
        for (Field *f = sym->owner->fields; f; f = f->next) {
            if (f->type->kind >= VOID_TYPE) continue;
            if (!target->store(storage, f->offset, 0, f->bit_width ? f : nullptr)) return false;
        }
    }
    ConstantFrame *parent = frame;
    frame = &callee;
    bool constructing = sym->constructor && target->constructing;
    if (sym->constructor) target->constructing = true;
    ++depth;
    int flow = execute(sym->constant_body, result);
    --depth;
    if (sym->constructor) target->constructing = constructing;
    frame = parent;
    if (flow == EVAL_NEXT && sym->type->kind == VOID_TYPE) {
        *result = 0;
        return true;
    }
    if (flow != EVAL_RETURN) return false;
    // Scope exit has already invalidated local arrays. Check before
    // releasing this frame, never exposing a callee's storage to its caller.
    if (array_output && callee.returned_null) {
        if (!null_output || sym->returns_reference) return false;
        *null_output = true;
        return true;
    }
    if (array_output) return *array_output && (!sym->returns_reference || (*result >= 0 && *result < (*array_output)->count)) &&
                             !(*array_output)->root_array()->expired &&
                             (*array_output)->root_array()->array_owner != &callee.storage;
    if (callee.output || method_output) return true;
    *result = narrowed(sym->type, *result);
    return true;
}

// A closure local to this evaluation owns its copied values. References
// may only borrow cells in a live caller, never enter a serialized object.
bool ConstantEvaluation::bind_closure(Node *setup, ConstantReceiver *enclosing) {
    int slot = setup->closure_slot;
    ConstantObject *o = (ConstantObject *)frame->storage.alloc(sizeof(ConstantObject));
    if (!o || !setup->left || setup->left->kind != ZERO_FILL) return false;
    o->live_closure = true;
    Field *field = setup->left->left->type->fields;
    for (Node *action = setup->left->next; action; action = action->next) {
        if (!field) return false;
        if (field->reference) {
            if (action->kind != EXPR || action->left->kind != ASSIGN) return false;
            Node *address = action->left->right;
            if (enclosing && matches(field->name, "$object") && address->kind == ADDR &&
                address->left == enclosing->source) {
                enclosing->capture_offset = field->offset;
                o->enclosing = enclosing;
            } else if (!o->store(&frame->storage, field->offset, 0) ||
                       !bind_address(address, o->fields, &frame->storage)) return false;
        } else if (!initialize(o, &frame->storage, action, slot)) return false;
        field = field->next;
    }
    return !field && frame->bind(slot, o);
}

bool ConstantEvaluation::immediate_closure(Node *sequence, int64_t *result, ConstantReceiver *enclosing) {
    ConstantFrame local = {};
    frame = &local;
    bool ok = bind_closure(sequence->left, enclosing) && expression(sequence->right, result);
    frame = nullptr;
    return ok;
}

int ConstantEvaluation::execute(Node *n, int64_t *result) {
    if (!n) return EVAL_NEXT;
    if (--budget < 0) return EVAL_ERROR;
    // Ordinary temporaries end at the full expression. A local list
    // initialized directly from braces owns its array until scope exit.
    ConstantObject *stop = frame->temporaries;
    ConstantVariable *outer = frame->records;
    int flow = step(n, result);
    if (n->kind == EXPR || n->kind == INITIALIZE_INTO) frame->expire(stop);
    if (!n->lexical_scope) return flow;
    while (frame->records != outer) {
        ConstantVariable *local = frame->records;
        if (local->owns_array) {
            ConstantObject *value = local->value;
            if (value->elements) value = value->elements;
            value->expired = true;
        }
        frame->records = local->next;
    }
    return flow;
}

int ConstantEvaluation::step(Node *n, int64_t *result) {
    int64_t value = 0;
    switch (n->kind) {
    case BLOCK:
        if (frame->construction && n->left && n->left->kind == ZERO_FILL &&
            n->left->left->base_subobject && !has_vptr(n->left->left->type))
            return initialize(frame->receiver, frame->construction, n, 0) ? EVAL_NEXT : EVAL_ERROR;
        if (n->constant_object && n->left && n->left->kind == ZERO_FILL &&
            n->constant_object->array_type == n->left->left->type) {
            // Preserve distinct identities across calls and loop iterations.
            ConstantObject *copy = (ConstantObject *)frame->storage.alloc(sizeof(ConstantObject));
            if (!copy) return EVAL_ERROR;
            *copy = *n->constant_object;
            copy->array_owner = &frame->storage;
            return frame->bind(n->left->left->value, copy, true) ? EVAL_NEXT : EVAL_ERROR;
        }
        if (n->closure_slot) return bind_closure(n) ? EVAL_NEXT : EVAL_ERROR;
        if (n->local_aggregate) {
            Node *dest = n->left->left;
            ConstantObject *o = (ConstantObject *)frame->storage.alloc(sizeof(ConstantObject));
            if (!o || !initialize(o, &frame->storage, n, dest->value)) return EVAL_ERROR;
            o->array_type = dest->type;
            o->count = dest->type->kind == ARRAY ? dest->type->extent : 1;
            o->array_owner = &frame->storage;
            o->writable = !dest->type->read_only;
            return frame->bind(dest->value, o, true) ? EVAL_NEXT : EVAL_ERROR;
        }
        if (n->variant && (!frame->construction ||
            !frame->receiver->store(frame->construction, n->result_slot, 0, n->variant))) return EVAL_ERROR;
        for (Node *s = n->left; s && s != n->right; s = s->next) {
            int flow = execute(s, result);
            if (flow != EVAL_NEXT) return flow;
        }
        return EVAL_NEXT;
    case INITIALIZE_INTO:
    case EXPR: {
        Node *dest = nullptr;
        if (n->kind == INITIALIZE_INTO) dest = n->right;
        else if (n->left->kind == CALL && n->left->symbol->constructor)
            dest = constructor_destination(n->left);
        else if (n->left->kind == ASSIGN) {
            Node *lhs = n->left->left;
            // A base without a user constructor can contribute scalar
            // default member initializers directly to this constructor.
            if (lhs->type->kind == RECORD || (lhs->kind == MEMBER && (lhs->left->base_subobject ||
                ((object_pointer(lhs->type) || method_pointer(lhs->type)) &&
                 frame->construction && constant_offset(lhs, 0) >= 0))))
                dest = lhs;
        }
        if (dest && dest->kind == DEREF && frame->construction && n->kind == EXPR &&
            n->left->kind == CALL && n->left->symbol->constructor && constant_offset(dest, 0) == 0)
            return invoke(n->left, &value, frame->receiver, frame->construction) ? EVAL_NEXT : EVAL_ERROR;
        if (dest && dest->kind == MEMBER && frame->construction)
            return initialize(frame->receiver, frame->construction, n, 0) ? EVAL_NEXT : EVAL_ERROR;
        if (dest && dest->kind == VAR && !dest->symbol) {
            if (initializer_list_type(dest->type) && n->kind == EXPR && n->left->kind == ASSIGN)
                return bind_list(dest->value, n->left->right) ? EVAL_NEXT : EVAL_ERROR;
            ConstantObject *o = (ConstantObject *)frame->storage.alloc(sizeof(ConstantObject));
            if (!o || !initialize(o, &frame->storage, n, dest->value)) return EVAL_ERROR;
            o->array_type = dest->type;
            o->array_owner = &frame->storage;
            o->count = 1;
            return frame->bind(dest->value, o, true) ? EVAL_NEXT : EVAL_ERROR;
        }
        if (n->kind == INITIALIZE_INTO) return EVAL_ERROR;
        // Discarding a class prvalue still executes its call and captures.
        if (n->left->type->kind == RECORD)
            return object(n->left, &frame->storage) ? EVAL_NEXT : EVAL_ERROR;
        return expression(n->left, &value) ? EVAL_NEXT : EVAL_ERROR;
    }
    case ZERO_FILL: {
        // The following constructor call records zero-initialized fields
        // before executing default member initializers on this receiver.
        if (frame->construction && n->left->kind == DEREF && constant_offset(n->left, 0) == 0 &&
            n->next && n->next->kind == EXPR && n->next->left->kind == CALL &&
            n->next->left->value_initialized) return EVAL_NEXT;
        if (frame->construction && n->left->kind == MEMBER && !union_type(n->left->left->type) &&
            (scalar_array(n->left->type) || record_element(n->left->type))) return EVAL_NEXT;
        if (n->left->kind == VAR && !n->left->symbol && initializer_list_type(n->left->type)) {
            ConstantObject *empty = (ConstantObject *)frame->storage.alloc(sizeof(ConstantObject));
            return frame->bind(n->left->value, empty) ? EVAL_NEXT : EVAL_ERROR;
        }
        if (n->left->kind != VAR || n->left->symbol || n->left->type->kind >= VOID_TYPE)
            return EVAL_ERROR;
        ConstantCell *c = frame->cell(n->left->value, true);
        if (!c) return EVAL_ERROR;
        c->value = 0;
        return EVAL_NEXT;
    }
    case IF:
        if (!full_expression(n->left, &value)) return EVAL_ERROR;
        return execute(value ? n->right : n->third, result);
    case LOOP:
        if (execute(n->left, result) != EVAL_NEXT) return EVAL_ERROR;
        while (--budget >= 0) {
            if (n->right && !n->value) {
                if (!full_expression(n->right, &value)) return EVAL_ERROR;
                if (!value) return EVAL_NEXT;
            }
            int flow = execute(n->fourth, result);
            if (flow == EVAL_RETURN || flow == EVAL_ERROR) return flow;
            if (flow == EVAL_BREAK) return EVAL_NEXT;
            if (n->right && n->value) {
                if (!full_expression(n->right, &value)) return EVAL_ERROR;
                if (!value) return EVAL_NEXT;
            }
            if (n->third && !full_expression(n->third, &value)) return EVAL_ERROR;
        }
        return EVAL_ERROR;
    case RETURN:
        if (frame->method_output)
            return !n->right && resolve_method(n->left, frame->method_output, result) ? EVAL_RETURN : EVAL_ERROR;
        if (frame->array_output) {
            if (n->right) return EVAL_ERROR;
            *frame->array_output = array_position(n->left, result, nullptr, &frame->returned_null);
            return *frame->array_output || frame->returned_null ? EVAL_RETURN : EVAL_ERROR;
        }
        if (frame->output) {
            if (n->right) return EVAL_ERROR;
            if (n->third)
                return initialize(frame->output, frame->output_storage, n->third, n->result_slot) ?
                       EVAL_RETURN : EVAL_ERROR;
            return frame->output->append(frame->output_storage, 0, object(n->left, &frame->storage)) ?
                   EVAL_RETURN : EVAL_ERROR;
        }
        return !n->right && expression(n->left, result) ? EVAL_RETURN : EVAL_ERROR;
    case BREAK: return EVAL_BREAK;
    case CONTINUE: return EVAL_CONTINUE;
    default: return EVAL_ERROR;
    }
}

bool ConstantEvaluation::update(Node *n, int64_t *result) {
    Node *dest = n->left;
    if (!frame || dest->symbol) return false;
    if (n->kind == ASSIGN && dest->kind == VAR && method_pointer(dest->type)) {
        Symbol *target = nullptr;
        int64_t delta;
        if (!resolve_method(n->right, &target, &delta)) return false;
        ConstantCell *c = frame->cell(dest->value, true);
        if (!c || c->immutable) return false;
        c->callback = target;
        c->value = delta;
        *result = target != nullptr;
        return true;
    }
    if (n->kind == ASSIGN && dest->kind == VAR && dest->type->signature) {
        Symbol *target = nullptr;
        if (!resolve_address(n->right, &target)) return false;
        ConstantCell *c = frame->cell(dest->value, true);
        if (!c) return false;
        c->callback = target;
        *result = target != nullptr;
        return true;
    }
    if (dest->kind == VAR && dest->type->kind == POINTER && !dest->type->signature) {
        if (n->kind == ASSIGN && n->right->kind == ADDR && dest->type->base->kind == RECORD) {
            // The hidden range reference must denote the same object
            // for begin() and end(), including ordinary class ranges.
            *result = 1;
            if (initializer_list_type(dest->type->base)) return bind_list(dest->value, n->right->left);
            return frame->bind(dest->value, object(n->right->left, &frame->storage));
        }
        ConstantCell *c = frame->cell(dest->value, n->kind == ASSIGN);
        if (!c || c->immutable) return false;
        int64_t index = 0;
        if (n->kind == ASSIGN) {
            bool empty = false;
            ConstantObject *array = array_position(n->right, &index, nullptr, &empty);
            if (!array && !empty) return false;
            c->target = nullptr;
            c->array = array;
        } else if (c->array && !c->array->root_array()->expired && (n->kind == PREINC || n->kind == POSTINC)) {
            index = c->value + n->value;
            if (index < 0 || index > c->array->count) return false;
        } else return false;
        c->value = index;
        *result = 1;
        return true;
    }
    if (dest->type->kind >= VOID_TYPE) return false;
    ConstantObject *owner = nullptr;
    Arena *storage = frame->construction;
    if (dest->kind == MEMBER && frame->receiver && (storage || frame->receiver->live_closure)) {
        owner = object(dest->left, &frame->storage);
        if (owner != frame->receiver) {
            ConstantReceiver *outer = frame->receiver->enclosing;
            if (!outer || owner != outer->value || dest->value >= outer->boundary) return false;
            storage = outer->storage;
        }
    }
    bool field = owner != nullptr;
    if (!field && dest->kind != VAR && dest->kind != DEREF) return false;
    int64_t rhs = n->value;
    if (n->right && !expression(n->right, &rhs)) return false;
    ConstantCell *c = nullptr;
    if (field) {
        c = owner->fields;
        Field *key = dest->variant ? dest->variant : dest->bits;
        while (c && (c->slot != dest->value || c->key != key)) {
            if (dest->variant && c->slot == dest->value) return false;
            c = c->next;
        }
        if (!c && n->kind == ASSIGN && storage) {
            if (!owner->store(storage, dest->value, 0, key)) return false;
            c = owner->fields;
        }
    } else if (dest->kind == DEREF) {
        c = dereference(dest);
        if (!c) {
            // A row or a closure can refer into an outer call. Write through
            // to its live owner, never to a temporary copy of the subobject.
            int64_t index;
            ConstantObject *range = array_position(dest->left, &index);
            if (!range || !range->array_type || range->array_type->kind != ARRAY ||
                index < 0 || index >= range->count || dest->type->read_only ||
                range->array_type->base->read_only ||
                !same_unqualified_type(range->array_type->base, dest->type)) return false;
            ConstantObject *root = range->root_array();
            if (!root->writable || !root->array_owner || root->expired) return false;
            int offset = range->row_offset + (int)index * dest->type->size;
            if (offset < 0 || offset > root->array_type->size - dest->type->size) return false;
            c = root->fields;
            while (c && c->slot != offset) c = c->next;
            if (!c) {
                if (!root->store(root->array_owner, offset, 0)) return false;
                c = root->fields;
            }
            field = true;
        }
    } else c = frame->cell(dest->value, n->kind == ASSIGN);
    if (!c || (c->immutable && !field)) return false;
    int64_t old = c->value;
    if (n->kind != ASSIGN) {
        // Use the same target-width arithmetic and overflow checks as literals.
        Node op = {}, left = {}, right = {};
        op.kind = n->kind == COMPOUND ? (Kind)n->value : ADD;
        op.left = &left;
        op.right = &right;
        op.type = dest->type->size < 4 ? &int_type : dest->type;
        left.kind = right.kind = NUM;
        left.type = right.type = op.type;
        left.value = old;
        right.value = rhs;
        if (n->calculation_type && floating(n->calculation_type)) {
            op.type = n->calculation_type;
            left.type = right.type = op.type;
            if (!real_cast(dest->type, op.type, old, &left.value)) return false;
        } else if (n->calculation_type) {
            op.type = n->calculation_type;
            left.type = right.type = op.type;
            left.value = narrowed(op.type, old);
            right.value = narrowed(op.type, rhs);
        } else if (floating(dest->type) && !n->right) {
            if (!real_cast(&int_type, dest->type, rhs, &right.value)) return false;
        }
        if (!expression(&op, &rhs)) return false;
        if (floating(op.type) && !real_cast(op.type, dest->type, rhs, &rhs)) return false;
    }
    c->value = bit_value(dest->bits, narrowed(dest->type, rhs));
    *result = n->kind == POSTINC ? old : c->value;
    return true;
}

bool ConstantEvaluation::expression(Node *n, int64_t *result) {
    if (!n || --budget < 0) return false;
    if (n->kind == REINTERPRET || n->kind == METHOD_TARGET) return false;
    if (n->type && n->type->is_volatile && (n->kind == VAR || n->kind == DEREF || n->kind == MEMBER))
        return false;
    if (method_pointer(n->type)) return n->kind == ASSIGN && update(n, result);
    if ((n->kind == EQ || n->kind == NE) && method_pointer(n->left->type)) {
        Symbol *a = nullptr, *b = nullptr;
        int64_t x, y;
        if (!resolve_method(n->left, &a, &x) || !resolve_method(n->right, &b, &y)) return false;
        if (a && b && (a->virtual_slot || b->virtual_slot)) return false;
        bool equal = a == b && x == y;
        *result = n->kind == EQ ? equal : !equal;
        return true;
    }
    // [conv.lval] A named nullptr_t object yields the unique null value
    // without reading its storage. Do not bypass a call or comma expression.
    if (n->kind == VAR && n->type->kind == NULLPTR_TYPE) {
        *result = 0;
        return true;
    }
    if (n->kind == CONVERT && n->type->kind == BOOL_TYPE && object_pointer(n->left->type)) {
        Arena scratch = {};
        bool empty = false;
        int64_t index;
        ConstantObject *range = array_position(n->left, &index, &scratch, &empty);
        if (!range && !empty) return false;
        *result = !empty;
        return true;
    }
    if (n->kind == CONVERT && n->type->kind == BOOL_TYPE && n->left->type->signature) {
        Symbol *target = nullptr;
        if (!resolve_address(n->left, &target)) return false;
        *result = target != nullptr;
        return true;
    }
    if ((n->kind == EQ || n->kind == NE) &&
        (pointer_like(n->left->type) || pointer_like(n->right->type))) {
        Symbol *left = nullptr, *right = nullptr;
        if (resolve_address(n->left, &left) && resolve_address(n->right, &right)) {
            *result = n->kind == EQ ? left == right : left != right;
            return true;
        }
    }
    if (((n->kind >= LT && n->kind <= NE) || n->kind == SUB) &&
        ((pointer_like(n->left->type) && pointer_like(n->right->type)) ||
         ((n->kind == EQ || n->kind == NE) &&
          (pointer_like(n->left->type) || pointer_like(n->right->type))))) {
        int64_t a, b;
        bool left_null = false, right_null = false;
        Arena temporaries = {};
        ConstantObject *array = array_position(n->left, &a, &temporaries, &left_null);
        if (!array && !left_null) return false;
        ConstantObject *other = array_position(n->right, &b, &temporaries, &right_null);
        if (!other && !right_null) return false;
        if (left_null || right_null) {
            if (n->kind != EQ && n->kind != NE) return false;
            *result = n->kind == EQ ? left_null == right_null : left_null != right_null;
            return true;
        }
        if (array->root_array() != other->root_array() ||
            array->row_offset != other->row_offset || array->count != other->count) return false;
        if (n->kind == SUB) *result = a - b;
        else if (n->kind == LT) *result = a < b;
        else if (n->kind == LE) *result = a <= b;
        else if (n->kind == GT) *result = a > b;
        else if (n->kind == GE) *result = a >= b;
        else if (n->kind == EQ) *result = a == b;
        else *result = a != b;
        return true;
    }
    // member_access lowers .* to a byte displacement. Resolve only a
    // declared field of a constant receiver. Never read an arbitrary address.
    if (n->kind == DEREF && n->left->kind == ADD && n->left->left->kind == ADDR &&
        n->left->right->type->kind == MEMBER_POINTER) {
        int64_t offset;
        Node *receiver = n->left->left->left;
        if (union_type(receiver->type)) return false;
        if (!expression(n->left->right, &offset) || offset < 0) return false;
        for (Field *f = receiver->type->fields; f; f = f->next) {
            if (!f->name.length || f->offset != offset) continue;
            if (f->mutable_field || f->reference || !same_type(f->type, n->left->right->type->base))
                return false;
            Node field = {};
            field.kind = MEMBER;
            field.type = n->type;
            field.left = receiver;
            field.value = offset;
            return expression(&field, result);
        }
        return false;
    }
    if (n->kind == DEREF && n->type->kind < VOID_TYPE) {
        if (n->constant_value) {
            *result = *n->constant_value;
            return true;
        }
        int64_t index;
        Arena temporaries = {};
        ConstantObject *array = array_position(n->left, &index, &temporaries);
        if (array) {
            if (index >= array->count) return false;
            ConstantObject *root = array->root_array();
            if (root->address_only) return false;
            if (root->literal_storage) {
                size_t position = root->array_symbol->offset + (size_t)index * n->type->size;
                if (position + n->type->size > root->literal_storage->size) return false;
                *result = read_unit(n->type, root->literal_storage->data + position);
                return true;
            }
            for (ConstantCell *f = root->fields; f; f = f->next) {
                if (f->slot == array->row_offset + index * n->type->size) {
                    *result = f->value;
                    return true;
                }
            }
            // Only after the initializer finishes do omitted elements
            // denote zero. Forward reads during initialization are invalid.
            if (root->constructing) return false;
            *result = 0;
            return true;
        }
        ConstantCell *target = dereference(n);
        if (!target) return false;
        *result = target->value;
        return true;
    }
    if (n->kind == CALL) return invoke(n, result);
    if (n->kind == MEMBER && n->type->kind < VOID_TYPE) {
        if (n->mutable_member) return false;
        Arena storage = {};
        ConstantObject *o = object(n->left, &storage);
        if (!o) return false;
        ConstantReceiver *outer = frame && frame->receiver ? frame->receiver->enclosing : nullptr;
        if (outer && outer->value == o && n->value >= outer->boundary) return false;
        for (ConstantCell *f = o->fields; f; f = f->next) {
            if (f->slot != n->value || f->key != (n->variant ? n->variant : n->bits)) continue;
            *result = f->value;
            return true;
        }
        if (o->constructing || n->variant) return false;
        *result = 0;
        return true;
    }
    if (n->kind == SEQUENCE) {
        int64_t ignored;
        if (n->left->closure_slot && n->third) return false;
        if (!frame && n->left->closure_slot) return immediate_closure(n, result);
        if (n->left->kind == EXPR) {
            Node *before = n->left->left;
            if (before->type->kind == RECORD) {
                // A factory call producing the empty receiver still has
                // to execute before the invocation of its result.
                Arena scratch = {};
                if (!object(before, &scratch)) return false;
            } else if (!expression(before, &ignored)) return false;
        } else if (!frame || execute(n->left, &ignored) != EVAL_NEXT) return false;
        return expression(n->right, result);
    }
    if (n->kind == ASSIGN || n->kind == COMPOUND || n->kind == PREINC || n->kind == POSTINC)
        return update(n, result);
    if (n->kind == VAR && frame && !n->symbol) {
        if (n->type->kind == POINTER) return false;
        ConstantCell *cell = frame->cell(n->value, false);
        if (!cell) return false;
        *result = cell->value;
        return true;
    }
    if (n->kind == VAR && n->constant_value) {
        *result = *n->constant_value;
        return true;
    }
    if (n->kind == NUM) {
        *result = narrowed(n->type, n->value);
        return true;
    }
    int64_t a, b;
    if (!expression(n->left, &a)) return false;
    bool wide = wide_integer(n->type);
    bool u = unsigned_integer(n->type);
    int64_t low = wide ? INT64_MIN : INT32_MIN;
    int64_t high = wide ? INT64_MAX : INT32_MAX;
    switch (n->kind) {
    case CONVERT:
        if (n->type->kind == MEMBER_POINTER && n->left->type->kind == NULLPTR_TYPE) {
            *result = -1;
            return true;
        }
        if (n->type->kind == VOID_TYPE || pointer_like(n->type)) return false;
        if (floating(n->type) || floating(n->left->type))
            return real_cast(n->left->type, n->type, a, result);
        *result = narrowed(n->type, a);
        return true;
    case NEG:
        if (floating(n->type)) {
            *result = (int64_t)((uint64_t)a ^ (1ULL << (8 * n->type->size - 1)));
            return true;
        }
        if (!u && a == low) return false;
        *result = narrowed(n->type, (int64_t)((uint64_t)0 - (uint64_t)a));
        return true;
    case INV: *result = narrowed(n->type, ~a); return true;
    case NOT: *result = !a; return true;
    case CHOOSE: return expression(a ? n->right : n->third, result);
    case LAND: if (!a) { *result = 0; return true; } break;
    case LOR: if (a) { *result = 1; return true; } break;
    default: break;
    }
    if (!expression(n->right, &b)) return false;
    if (floating(n->left->type)) return real_binary(n->kind, n->left->type, a, b, result);
    uint64_t x = (uint64_t)a, y = (uint64_t)b;
    bool compare_unsigned = unsigned_integer(n->left->type) || unsigned_integer(n->right->type);
    if (compare_unsigned && !wide_integer(n->left->type) && !wide_integer(n->right->type)) {
        x = (uint32_t)x;
        y = (uint32_t)y;
    }
    uint64_t raw = 0;
    switch (n->kind) {
    case ADD:
        if (!u && ((b > 0 && a > high - b) || (b < 0 && a < low - b))) return false;
        raw = x + y;
        break;
    case SUB:
        if (!u && ((b < 0 && a > high + b) || (b > 0 && a < low + b))) return false;
        raw = x - y;
        break;
    case MUL: {
        uint64_t ax = a < 0 ? (uint64_t)0 - x : x;
        uint64_t ay = b < 0 ? (uint64_t)0 - y : y;
        uint64_t limit = (uint64_t)high + ((a < 0) != (b < 0));
        if (!u && ay && ax > limit / ay) return false;
        raw = x * y;
        break;
    }
    case DIVIDE: case MOD:
        if (!b || (!u && a == low && b == -1)) return false;
        if (u) raw = n->kind == MOD ? x % y : x / y;
        else raw = (uint64_t)(n->kind == MOD ? a % b : a / b);
        break;
    case SHL: case SHR:
        if (b < 0 || b >= (wide ? 64 : 32)) return false;
        if (n->kind == SHL) {
            if (!u && (a < 0 || x > ((wide ? UINT64_MAX : UINT32_MAX) >> b))) return false;
            raw = x << b;
        } else {
            raw = u ? x >> b : (uint64_t)(a >> b);
        }
        break;
    case BAND: raw = x & y; break;
    case BOR: raw = x | y; break;
    case BXOR: raw = x ^ y; break;
    case LT: raw = compare_unsigned ? x < y : a < b; break;
    case LE: raw = compare_unsigned ? x <= y : a <= b; break;
    case GT: raw = compare_unsigned ? x > y : a > b; break;
    case GE: raw = compare_unsigned ? x >= y : a >= b; break;
    case EQ: raw = x == y; break;
    case NE: raw = x != y; break;
    case LAND: case LOR: raw = b != 0; break;
    default: return false;
    }
    *result = narrowed(n->type, (int64_t)raw);
    return true;
}

static bool constant(Node *n, int32_t *result) {
    int64_t value;
    if (!evaluate(n, &value) || floating(n->type) || value < INT32_MIN || value > INT32_MAX)
        return false;
    *result = (int32_t)value;
    return true;
}

bool condition_value(Source source, bool *value) {
    if (!source.size)
        return false;
    TCPPState state = {};
    Unit unit = {};
    Parser p = {};
    p.lexer = {source, 0, {1, 1}};
    p.state = &state;
    p.unit = &unit;
    p.preprocessor = true;
    p.next();
    Node *n = p.expr();
    int64_t result;
    if (p.tok.kind != TK_END || state.error.message || !evaluate(n, &result))
        return false;
    *value = result != 0;
    return true;
}

static int escape_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static Type *literal_prefix(Token t) {
    if (t.text[0] == 'L') return &wchar_type;
    if (t.text[0] == 'U') return &char32_type;
    if (t.text[0] == 'u') return t.text[1] == '8' ? &char_type : &char16_type;
    return nullptr;
}

// Emit the target's little-endian code units on every host. Numeric
// escapes specify one unit directly, unlike a universal character name.
static void write_unit(unsigned char *data, size_t *length, int width, unsigned code) {
    for (int j = 0; j < width; ++j) data[(*length)++] = (unsigned char)(code >> (8 * j));
}

static bool decode(Token token, ObjectImage *bytes, Type *element) {
    int width = element->size;
    if (token.length < 2 || token.length > 67108864 / (size_t)width ||
        !bytes->resize(token.length * width)) return false;
    Type *prefix = literal_prefix(token);
    size_t start = !prefix ? 0 : prefix->kind == CHAR_TYPE ? 2 : 1;
    size_t end = token.length - 1;
    bool raw = token.text[start] == 'R';
    if (raw) {
        size_t open = start + 2;
        while (open < token.length && token.text[open] != '(') ++open;
        if (open >= token.length || token.length < 2 * open + 1 - start) return false;
        end = token.length - (open - start);
        start = open + 1;
    } else ++start;
    size_t length = 0;
    for (size_t i = start; i < end; ++i) {
        unsigned code = (unsigned char)token.text[i];
        bool unit = false;
        if (raw && code == '\r') {
            if (i + 1 < end && token.text[i + 1] == '\n') ++i;
            code = '\n';
        } else if (!raw && code == 92) {
            if (++i >= end) return false;
            switch (token.text[i]) {
            case 'a': code = 7; break;
            case 'b': code = 8; break;
            case 'f': code = 12; break;
            case 'v': code = 11; break;
            case '?': code = '?'; break;
            case 'n': code = '\n'; break;
            case 't': code = '\t'; break;
            case 'r': code = '\r'; break;
            case '"': code = '"'; break;
            case '\'': code = 39; break;
            case '\\': code = 92; break;
            case 'x':
                unit = true;
                code = 0;
                if (i + 1 >= end || escape_digit(token.text[i + 1]) < 0) return false;
                while (i + 1 < end && escape_digit(token.text[i + 1]) >= 0) {
                    if (code > 0x0fffffff) return false;
                    code = 16 * code + escape_digit(token.text[++i]);
                }
                break;
            case 'u': case 'U': {
                int digits = token.text[i] == 'u' ? 4 : 8;
                code = 0;
                for (int j = 0; j < digits; ++j) {
                    if (++i >= end || escape_digit(token.text[i]) < 0) return false;
                    code = 16 * code + escape_digit(token.text[i]);
                }
                break;
            }
            default:
                if (token.text[i] < '0' || token.text[i] > '7') return false;
                unit = true;
                code = token.text[i] - '0';
                for (int j = 1; j < 3 && i + 1 < end &&
                     token.text[i + 1] >= '0' && token.text[i + 1] <= '7'; ++j)
                    code = code * 8 + token.text[++i] - '0';
            }
        } else if (code >= 128 && width != 1) {
            if (code < 0xc2 || code > 0xf4) return false;
            int more = code < 0xe0 ? 1 : code < 0xf0 ? 2 : 3;
            code &= 0x7f >> (more + 1);
            for (int j = 0; j < more; ++j) {
                if (++i >= end || (token.text[i] & 0xc0) != 0x80) return false;
                code = (code << 6) | (token.text[i] & 63);
            }
            if ((more == 2 && code < 0x800) || (more == 3 && code < 0x10000)) return false;
        } else unit = true;
        if (unit) {
            if ((width == 1 && code > 255) || (width == 2 && code > 65535)) return false;
        } else {
            if (code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) return false;
            if (width == 2 && code >= 0x10000) {
                code -= 0x10000;
                write_unit(bytes->data, &length, width, 0xd800 | (code >> 10));
                code = 0xdc00 | (code & 1023);
            } else if (width == 1 && code >= 128) {
                int more = code < 0x800 ? 1 : code < 0x10000 ? 2 : 3;
                unsigned lead = more == 1 ? 0xc0 : more == 2 ? 0xe0 : 0xf0;
                bytes->data[length++] = (unsigned char)(lead | (code >> (6 * more)));
                while (--more) bytes->data[length++] = (unsigned char)(0x80 | ((code >> (6 * more)) & 63));
                code = 0x80 | (code & 63);
            }
        }
        write_unit(bytes->data, &length, width, code);
    }
    write_unit(bytes->data, &length, width, 0);
    bytes->size = length;
    return true;
}

Node *Parser::number_literal(Node *arg) {
    size_t end = 0;
    while (end < tok.length && tok.text[end] != '_') ++end;
    if (end == tok.length) {
        if (!literal(&arg->value, &arg->type)) return nullptr;
        arg->zero_literal = !arg->value && arg->type->kind < UNSCOPED_ENUM;
        return arg;
    }
    if (preprocessor) return bad("user-defined literal in preprocessor condition");
    Token suffix = {TK_WORD, tok.at, tok.text + end, tok.length - end};
    Token name;
    if (!literal_name(&name, suffix)) return nullptr;
    Symbol *integer = nullptr, *raw = nullptr;
    Generic *model = nullptr;
    for (Symbol *s = operator_lookup(name, &model); s; s = s->overload) {
        if (s->arity != 1) continue;
        if (s->params->type->kind == ULLONG_TYPE) integer = s;
        if (s->params->type->kind == POINTER) raw = s;
    }
    tok.length = end;
    Token spelling = tok;
    if (!literal(&arg->value, &arg->type, true, (raw || model) && !integer)) return nullptr;
    if (integer && arg->type->kind == ULLONG_TYPE)
        return finish_call(integer, nullptr, arg, false, false, true);
    if (model) {
        if (raw) return bad("ambiguous raw and template literal operators");
        if (end > 256) return bad("literal template argument pack too large");
        return template_call(model, nullptr, nullptr, -1, nullptr, &spelling);
    }
    if (!raw) return bad("no matching numeric literal operator");
    ObjectImage bytes = {};
    if (!bytes.resize(end + 1)) return bad("numeric literal too large");
    memcpy(bytes.data, spelling.text, end);
    bytes.data[end] = 0;
    arg = store_string(spelling, &bytes, &char_type);
    return arg ? finish_call(raw, nullptr, arg, false, false, true) : nullptr;
}

// Character and string operators require an exact encoding match. Never
// promote a character to make an integer literal operator viable.
Node *Parser::literal_call(Token suffix, Node *arg) {
    if (!arg || !suffix.length) return arg;
    if (preprocessor) return bad("user-defined literal in preprocessor condition");
    Token name;
    if (!literal_name(&name, suffix)) return nullptr;
    bool string = arg->type->kind == ARRAY;
    for (Symbol *s = operator_lookup(name); s; s = s->overload) {
        if (s->arity != (string ? 2 : 1)) continue;
        Type *first = s->params->type;
        if (string) {
            if (first->kind != POINTER || first->base->kind != arg->type->base->kind) continue;
            Node *count = node(NUM);
            if (!count) return nullptr;
            count->value = arg->type->extent - 1;
            count->type = &ulong_type;
            arg->next = count;
        } else if (first->kind != arg->type->kind) continue;
        return finish_call(s, nullptr, arg, false, false, true);
    }
    return bad("no matching literal operator for character encoding");
}

bool Parser::strings(ObjectImage *out, Type **element, Token *suffix) {
    // In a concatenation an ordinary fragment inherits the encoding of
    // the prefixed fragment, even when that fragment appears last.
    Lexer scan = lexer;
    Token part = tok;
    Type *type = nullptr;
    while (part.kind == TK_QUOTED) {
        Token ending = split_quoted(&part);
        if (part.text[part.length - 1] != '"') break;
        if (ending.length) {
            if (!suffix) return fail("unexpected string literal suffix");
            if (suffix->length && !same(*suffix, ending)) return fail("inconsistent literal suffixes");
            *suffix = ending;
        }
        Type *prefix = literal_prefix(part);
        if (prefix && type && prefix != type) return fail("incompatible string literal encodings");
        if (prefix) type = prefix;
        if (!next_token(&scan, &part, &state->error)) return false;
    }
    if (!type) type = &char_type;
    if (element) *element = type;
    while (tok.kind == TK_QUOTED) {
        part = tok;
        split_quoted(&part);
        if (part.text[part.length - 1] != '"') break;
        ObjectImage bytes = {};
        if (!decode(part, &bytes, type)) return fail("invalid character or escape sequence");
        size_t start = out->size ? out->size - type->size : 0;
        if (!out->resize(start + bytes.size)) return fail("string literal too large");
        memcpy(out->data + start, bytes.data, bytes.size);
        next();
    }
    return out->size != 0;
}

Node *Parser::quoted() {
    ObjectImage bytes = {};
    Token first = tok;
    Token suffix = split_quoted(&first);
    Type *element = literal_prefix(first);
    if (first.text[first.length - 1] == 39) {
        if (!element) element = &char_type;
        if (!decode(first, &bytes, element)) return bad("invalid character or escape sequence");
        if (bytes.size != (size_t)element->size * 2) return bad("expected a single character");
        Node *n = node(NUM);
        if (n) {
            n->value = read_unit(element, bytes.data);
            n->type = element;
        }
        next();
        return literal_call(suffix, n);
    }
    if (!strings(&bytes, &element, &suffix)) return nullptr;
    return literal_call(suffix, store_string(first, &bytes, element));
}

Node *Parser::store_string(Token first, ObjectImage *data, Type *element) {
    Symbol *s = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
    Type *type = (Type *)unit->persistent.alloc(sizeof(Type));
    size_t offset = (unit->rodata.size + element->align - 1) & ~(size_t)(element->align - 1);
    Type *base = qualified_type(element, true);
    if (!s || !type || !base || !unit->rodata.resize(offset + data->size))
        return bad("cannot store string literal");
    memcpy(unit->rodata.data + offset, data->data, data->size);
    *type = {ARRAY, (int)data->size, element->align, base, {}, nullptr, nullptr, true, false, nullptr, nullptr, nullptr,
             (int)data->size / element->size, nullptr};
    s->name = first;
    s->link_name = ".Lstring";
    s->arity = -1;
    s->literal = true;
    s->constant_object = (ConstantObject *)unit->persistent.alloc(sizeof(ConstantObject));
    if (!s->constant_object) return bad("out of memory");
    s->constant_object->literal_storage = &unit->rodata;
    s->constant_object->array_symbol = s;
    s->constant_object->array_type = type;
    s->constant_object->count = type->extent;
    s->defined = true;
    s->type = type;
    s->size = data->size;
    s->offset = offset;
    s->next = unit->symbols;
    unit->symbols = s;
    Node *n = node(VAR);
    if (n) {
        n->symbol = s;
        n->constant_object = s->constant_object;
        n->type = type;
    }
    return n;
}

// TinyCPP allocations carry a private count prefix. The second destructor
// slot calls the complete destructor and releases that allocation once.
Symbol *Parser::deleting_entry(Symbol *dtor) {
    Symbol *entry = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
    if (!entry) {
        fail("out of memory");
        return nullptr;
    }
    Token prefix = {TK_WORD, tok.at, "$delete", 7};
    if (!combine(&entry->name, prefix, *dtor->owner->name)) return nullptr;
    entry->link_name = entry->name.text;
    entry->internal = true;
    entry->defined = true;
    entry->arity = 1;
    entry->params = dtor->params;
    entry->registers = 1;
    entry->type = &void_type;
    Node *self = stored_part(entry->params->type, 8, nullptr, 0);
    Node *invoke = node(CALL, self);
    if (!self || !invoke) return nullptr;
    invoke->symbol = dtor;
    invoke->type = &void_type;
    invoke->value = 1;
    Node *first = node(EXPR, invoke);
    Node *release = deallocate(dtor->owner, false, false, self, dtor->owner->size);
    if (!first || !release) return nullptr;
    invoke->unwind = release->unwind = nullptr; // independent wrapper frame
    Node *drop = node(EXPR, release);
    first = node(ROLLBACK_SCOPE, first, drop);
    if (!first || !drop) return nullptr;
    first->next = drop;
    Function wrapper = {entry, node(BLOCK, first), 8, 0, 0};
    if (!first->next || !wrapper.body || !emit_function(&wrapper)) {
        fail("cannot emit deleting destructor");
        return nullptr;
    }
    entry->next = unit->symbols;
    unit->symbols = entry;
    return entry;
}

// Array cv belongs to the array's elements. Remove it through all
// extents, stopping at a pointer to preserve its pointee qualification.
Type *Parser::unqualified_identity(Type *type) {
    if (type->kind != ARRAY) return qualified_type(type, false);
    Type *element = unqualified_identity(type->base);
    if (!element) return nullptr;
    if (element == type->base && !type->read_only && !type->is_volatile) return type;
    return bounded_array(element, type->extent, true);
}

static int subobject_count(Type *type) {
    int total = 1;
    for (Field *f = type->fields; f && !f->name.length; f = f->next) {
        int n = subobject_count(f->type);
        if (!n || total > 65536 - n) return 0;
        total += n;
    }
    return total;
}

static void data_word(Unit *unit, size_t pos, uint64_t value) {
    for (int i = 0; i < 8; ++i)
        unit->data.data[pos + i] = (unsigned char)(value >> (8 * i));
}

// Retain each path for access checks. The high word selects the shared
// region, the low word is an offset within it. Paths may alias at runtime.
bool Parser::describe_bases(Symbol *desc, Type *type, int start, int *index, int64_t offset, int parent, Type *layout) {
    int row = *index;
    *index += 3;
    int pos = start + 8 * row;
    Symbol *identity = row ? type_descriptor(type) : desc;
    if (!identity || !data_address(desc, pos, identity, 0)) return false;
    data_word(unit, desc->offset + pos + 8, offset);
    data_word(unit, desc->offset + pos + 16, (uint64_t)parent);
    for (Field *f = type->fields; f && !f->name.length; f = f->next) {
        int64_t location = offset + f->offset;
        if (f->sharing < 0) location = (int64_t)virtual_base(layout, f->type)->sharing << 32;
        if (!describe_bases(desc, f->type, start, index, location,
                            f->access ? -(row + 1) : row + 1, layout)) return false;
    }
    return true;
}

Node *Parser::descriptor_address(Type *type) {
    Symbol *descriptor = type_descriptor(type);
    if (!descriptor) return nullptr;
    Node *key = node(ADDR, stored_part(&ulong_type, 0, descriptor, 0));
    if (!key || !key->left || !(key->type = pointer(&ulong_type))) return nullptr;
    return key;
}

// Weak definitions give a class the same identity in separate objects,
// regardless of which translation unit constructed the dynamic object.
Symbol *Parser::type_descriptor(Type *type) {
    ClassInfo *info = type->info;
    if (info && info->descriptor) return info->descriptor;
    Token key = {TK_WORD, tok.at, "$rtti2", 6};
    Type *plain = unqualified_identity(type);
    if (!plain || !type_key(plain, &key)) return nullptr;
    Symbol *known = lookup(key);
    if (known) return known;
    Symbol *desc = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
    if (!desc) {
        fail("out of memory");
        return nullptr;
    }
    desc->name = key;
    desc->link_name = desc->name.text;
    desc->defined = true;
    desc->internal = info && info->local;
    desc->is_inline = !desc->internal;
    desc->arity = -1;
    desc->type = &ulong_type;
    desc->offset = data_offset(unit, desc->type, 8);
    // std::type_info stores subobject, identity and spelling pointers.
    // The implementation-defined name follows the object in the same data.
    desc->size = 24 + key.length + 1;
    int start = align_to(desc->size, 8);
    if (has_vptr(type)) {
        int count = subobject_count(type);
        if (!count) {
            fail("too many RTTI subobjects");
            return nullptr;
        }
        desc->size = start + 24 * count + 8;
    }
    if (!unit->data.resize(desc->offset + desc->size)) {
        fail("class descriptor too large");
        return nullptr;
    }
    desc->next = unit->symbols;
    unit->symbols = desc;
    if (info) info->descriptor = desc;
    memcpy(unit->data.data + desc->offset + 24, key.text, key.length);
    if (!data_address(desc, 8, desc, 0) || !data_address(desc, 16, desc, 24)) return nullptr;
    if (has_vptr(type)) {
        int index = 0;
        if (!data_address(desc, 0, desc, start) ||
            !describe_bases(desc, type, start, &index, 0, 0, type)) return nullptr;
    }
    return desc;
}

static bool public_exception_path(Type *type, Type *base) {
    if (type->name == base->name) return true;
    for (Field *f = type->fields; f && !f->name.length; f = f->next)
        if (!f->access && public_exception_path(f->type, base)) return true;
    return false;
}

// Build the finite set of public, unambiguous matches in the throwing
// translation unit, where the complete source layout is available.
Node *Parser::exception_types(Type *type) {
    bool ptr = type->kind == POINTER && !type->signature;
    Type *source = ptr ? type->base : type;
    int count = 0;
    if (source->kind == RECORD)
        for (Type *base = unit->records; base; base = base->next)
            if (base_offset(source, base) >= 0 && public_exception_path(source, base)) ++count;
    Symbol *table = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
    if (!table) return bad("out of memory");
    table->name = {TK_WORD, tok.at, "$matches", 8};
    table->link_name = table->name.text;
    table->internal = table->defined = true;
    table->arity = -1;
    table->type = &ulong_type;
    table->offset = data_offset(unit, &ulong_type, 8);
    table->size = 16 * (count + 2) * (ptr ? 2 : 1) + 8;
    if (!unit->data.resize(table->offset + table->size)) return bad("exception type table too large");
    table->next = unit->symbols;
    unit->symbols = table;
    int pos = 0;
    Type *base = source;
    // Exact matching also works for scalar and member pointer types.
    for (int stage = 0; stage < 3; ++stage) {
        if (stage == 1) base = source->kind == RECORD ? unit->records : nullptr;
        if (stage == 2) base = ptr && source->kind != VOID_TYPE ? &void_type : nullptr;
        for (; base; base = stage == 1 ? base->next : nullptr) {
            int delta = 0;
            if (stage == 1) {
                if (source->name == base->name) continue;
                delta = base_offset(source, base);
                if (delta < 0 || !public_exception_path(source, base)) continue;
            }
            for (int cv = 0; cv < (ptr && !source->read_only ? 2 : 1); ++cv) {
                Type *match = base;
                if (ptr) match = pointer(qualified_type(base, cv || source->read_only));
                if (!match || pos + 16 > (int)table->size) return bad("invalid exception type table");
                Symbol *key = type_descriptor(match);
                if (!key || !data_address(table, pos, key, 0)) return nullptr;
                int offset = type->kind == NULLPTR_TYPE ? -1 : ptr && (stage || cv) ? -2 - delta : delta;
                data_word(unit, table->offset + pos + 8, (uint64_t)offset);
                pos += 16;
            }
        }
    }
    // C++17 allows discarding noexcept on a function or member function
    // pointer. This changes its identity but preserves both ABI words.
    if (((type->kind == POINTER && type->signature) || method_pointer(type)) && type->base->signature->nonthrowing) {
        Type view = *type, function = *type->base;
        Symbol sig = *function.signature;
        sig.nonthrowing = false;
        function.signature = &sig;
        view.base = &function;
        if (view.kind == POINTER) view.signature = &sig;
        Symbol *key = type_descriptor(&view);
        if (!key || !data_address(table, pos, key, 0)) return nullptr;
        data_word(unit, table->offset + pos + 8, (uint64_t)-1);
    }
    Node *address = node(ADDR, stored_part(&ulong_type, 0, table, 0));
    if (!address || !address->left || !(address->type = pointer(&ulong_type))) return nullptr;
    return address;
}

// Each inherited address point uses its own physical slot order. A
// derived override may have a different slot number in the primary table.
Symbol *Parser::adjusted_entry(Symbol *target, int delta, int result_delta, int result_slot) {
    if (!delta && !result_delta && !result_slot) return target;
    Symbol *entry = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
    if (!entry) {
        fail("out of memory");
        return nullptr;
    }
    Token prefix = {TK_WORD, tok.at, "$adjust", 7};
    if (!combine(&entry->name, prefix, target->name)) return nullptr;
    entry->link_name = entry->name.text;
    entry->defined = entry->internal = true;
    entry->arity = target->arity;
    entry->type = target->type;
    Node *jump = node(VIRTUAL_THUNK, node(NUM));
    if (!jump || !jump->left) return nullptr;
    jump->left->value = result_delta;
    jump->left->base_slot = result_slot;
    jump->symbol = target;
    jump->value = delta;
    Function wrapper = {entry, node(BLOCK, jump), 0, 0, 0};
    if (!wrapper.body || !emit_function(&wrapper)) return nullptr;
    entry->next = unit->symbols;
    unit->symbols = entry;
    return entry;
}

// The complete object supplies the physical addresses. During construction
// a base uses its own overriders and RTTI with that same physical layout.
static int region_offset(Type *layout, int origin, Type *region) {
    return region ? virtual_base(layout, region)->offset - origin : 0;
}

Symbol *Parser::table_group(Type *type, Type *layout, int origin) {
    ClassInfo *info = type->info;
    bool complete = type->name == layout->name;
    if (complete && info->table) return info->table;
    Symbol *table = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
    if (!table) {
        fail("out of memory");
        return nullptr;
    }
    Token prefix = {TK_WORD, tok.at, "$vtable", 7};
    if (!combine(&table->name, prefix, *type->name)) return nullptr;
    table->link_name = table->name.text;
    table->defined = true;
    table->internal = true;
    table->arity = -1;
    table->type = &ulong_type;
    table->offset = data_offset(unit, table->type, 8);
    if (info->virtuals) {
        table->size = 8 * (1 + info->contexts);
        for (DispatchTable *t = &info->primary; t; t = t->next) table->size += 8;
    }
    for (DispatchTable *t = &info->primary; t; t = t->next) {
        int prefix_bytes = 16 + 8 * t->view->info->virtual_count;
        t->address_point = table->size + prefix_bytes;
        table->size += prefix_bytes + 8 * t->count;
    }
    if (!unit->data.resize(table->offset + table->size)) {
        fail("virtual table too large");
        return nullptr;
    }
    table->next = unit->symbols;
    unit->symbols = table;
    if (complete) info->table = table;
    if (info->virtuals) {
        data_word(unit, table->offset, complete);
        for (Field *f = info->virtuals; f && !f->name.length; f = f->next) {
            if (!f->context_index || (!complete && f->sharing > 0)) continue;
            Symbol *child = table_group(f->type, layout, origin + f->offset);
            if (!child || !data_address(table, 8 * f->context_index, child, 0)) return nullptr;
        }
    }
    Symbol *descriptor = type_descriptor(type);
    if (!descriptor) return nullptr;
    int address_index = info->contexts + 1;
    for (DispatchTable *t = &info->primary; t; t = t->next) {
        int pos = t->address_point;
        int here = region_offset(layout, origin, t->region) + t->offset;
        if (info->virtuals && !data_address(table, 8 * address_index++, table, pos)) return nullptr;
        for (Field *f = t->view->info->virtuals; f && f->sharing > 0; f = f->next) {
            int delta = region_offset(layout, origin, f->type) - here;
            data_word(unit, table->offset + pos - 16 - 8 * f->sharing, (uint64_t)delta);
        }
        data_word(unit, table->offset + pos - 16, (uint64_t)(-here));
        if (!data_address(table, pos - 8, descriptor, 0)) return nullptr;
        for (VirtualSlot *v = t->slots; v; v = v->next) {
            Symbol *target = v->method;
            int offset = pos;
            pos += target->destructor ? 16 : 8;
            if (target->pure || target->deleted) continue;
            int delta = region_offset(layout, origin, v->region) + v->adjustment - here;
            int result = v->result_delta, slot = 0;
            if (target->type->kind == POINTER && target->type->base->kind == RECORD) {
                Type *from = target->type->base, *to = v->promised->base;
                Field *shared = shared_origin(from, to);
                if (shared) {
                    slot = shared->sharing;
                    result = base_offset(from, to) - shared->offset;
                }
            }
            Symbol *entry = adjusted_entry(target, delta, result, slot);
            if (!entry || !data_address(table, offset, entry, 0)) return nullptr;
            if (target->destructor) {
                entry = deleting_entry(target);
                if (!entry) return nullptr;
                entry = adjusted_entry(entry, delta);
                if (!entry || !data_address(table, offset + 8, entry, 0)) return nullptr;
            }
        }
    }
    return table;
}

Node *Parser::construction_context(Node *object) {
    if (object->construction) return object->construction;
    Symbol *table = table_group(object->type, object->type, 0);
    if (!table) return nullptr;
    Node *address = node(ADDR, stored_part(&ulong_type, 0, table, 0));
    if (!address || !address->left || !(address->type = pointer(&ulong_type))) return nullptr;
    return address;
}

Node *Parser::context_word(Node *context, int index) {
    if (!context) return nullptr;
    Node *data = node(DEREF, context);
    Node *word = node(MEMBER, data);
    if (!data || !word) return nullptr;
    data->type = &ulong_type;
    word->type = &ulong_type;
    word->value = index * 8;
    return word;
}

Node *Parser::complete_action(Node *object, Node *action) {
    if (!object || !action) return nullptr;
    if (!object->construction) return action;
    Node *test = context_word(object->construction, 0);
    return test ? node(IF, test, action) : nullptr;
}

Node *Parser::install_table(Type *type, Node *object) {
    if (!object) return nullptr;
    ClassInfo *info = type->info;
    Node *context = info->virtuals ? construction_context(object) : nullptr;
    if (info->virtuals && !context) return nullptr;
    if (!context && !table_group(type, type, 0)) return nullptr;
    Node *group = node(BLOCK);
    if (!group) return nullptr;
    Node **tail = &group->left;
    int index = info->contexts + 1;
    for (DispatchTable *t = &info->primary; t; t = t->next) {
        Node *address = nullptr;
        if (context) address = context_word(context, index++);
        else {
            Node *entry = stored_part(&ulong_type, 0, info->table, t->address_point);
            if (!entry) return nullptr;
            address = node(ADDR, entry);
            if (!address || !(address->type = pointer(&ulong_type))) return nullptr;
        }
        Node *header = node(MEMBER, object);
        if (!address || !header) return nullptr;
        header->type = address->type;
        header->value = t->offset;
        if (t->region) header->base_slot = virtual_base(type, t->region)->sharing;
        Node *store = node(ASSIGN, header, address);
        if (!store) return nullptr;
        store->type = address->type;
        *tail = node(EXPR, store);
        if (!*tail) return nullptr;
        tail = &(*tail)->next;
    }
    return group;
}

bool Parser::data_address(Symbol *global, int offset, Symbol *target, int addend) {
    DataRelocation *r = (DataRelocation *)unit->persistent.alloc(sizeof(DataRelocation));
    if (!r) return fail("out of memory");
    *r = {global->offset + offset, target, addend, unit->data_relocs};
    unit->data_relocs = r;
    return true;
}

// A failed constant evaluation can also mean invalid constant arithmetic.
// Only defer an expression that actually depends on runtime state.
static bool needs_execution(Node *n) {
    if (!n) return false;
    if (n->kind == RAISE || n->kind == CALL || n->kind == SEQUENCE || n->kind == DEREF ||
        n->kind == PREINC || n->kind == POSTINC || n->kind == ASSIGN || n->kind == COMPOUND ||
        (n->kind == VAR && n->symbol && !n->constant_value)) return true;
    return needs_execution(n->left) || needs_execution(n->right) ||
           needs_execution(n->third) || needs_execution(n->fourth);
}

bool Parser::lifetime_function(Symbol *global, Node *action, bool finish) {
    if (!action) return false;
    Symbol *entry = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
    if (!entry) return fail("out of memory");
    Token prefix = {TK_WORD, global->name.at, finish ? "$fini" : "$init", 5};
    Token object_name = global->name;
    if (global->owner && !combine(&object_name, *global->owner->name, global->name)) return false;
    if (!combine(&entry->name, prefix, object_name)) return false;
    entry->link_name = linkage_name(&unit->persistent, entry, false);
    if (!entry->link_name) return fail("cannot name global lifetime function");
    entry->internal = entry->defined = true;
    entry->type = &void_type;
    if (finish) entry->fini_order = ++unit->finalizer_count;
    else entry->init_order = ++unit->initializer_count;
    entry->next = unit->symbols;
    unit->symbols = entry;
    Function fn_init = {};
    fn_init.symbol = entry;
    fn_init.frame = fn.frame;
    fn_init.body = node(BLOCK, action);
    if (!fn_init.body || !emit_function(&fn_init))
        return fail("cannot emit global lifetime function");
    return true;
}

Node *Parser::dynamic_initializer(Symbol *global, Node *value) {
    Node *dest = node(VAR);
    if (!dest) return nullptr;
    dest->type = global->type;
    dest->symbol = global;
    Node *store = node(ASSIGN, dest, convert(global->type, value));
    if (!store || !store->right) return nullptr;
    store->type = global->type;
    if (!lifetime_function(global, node(EXPR, store), false)) return nullptr;
    return node(BLOCK);
}

// Itanium x86-64 member function pointer: function address or odd virtual
// slot selector followed by the signed adjustment to the receiver.
bool Parser::method_data(Symbol *global, int offset, Symbol *target, int64_t adjustment) {
    if (offset < 0 || (size_t)offset + 16 > global->size) return fail("invalid member pointer offset");
    unsigned char *bytes = unit->data.data + global->offset + offset;
    for (int i = 0; i < 8; ++i) bytes[8 + i] = (unsigned char)((uint64_t)adjustment >> (i * 8));
    if (!target) return true;
    if (!target->virtual_slot) return data_address(global, offset, target, 0);
    int selector = 1 + 8 * (target->virtual_slot - 1);
    for (int i = 0; i < 4; ++i) bytes[i] = (unsigned char)(selector >> (i * 8));
    return true;
}

Node *Parser::init_value(Type *type, int slot, Symbol *global, int offset, Node *n, Field *variant) {
    n = scalar(n, type);
    if (type->kind == RECORD) n = class_input(type, n, false);
    if (!n || !accepts(type, n))
        return bad("invalid initializer type");
    if (method_pointer(type)) {
        n = convert(type, n);
        if (!n) return nullptr;
        Symbol *target = nullptr;
        int adjustment;
        if (constant_method(n, &target, &adjustment)) {
            if (type->read_only && (global ? global->is_constexpr && global->type == type :
                locals && locals->slot == slot && locals->type == type)) {
                Arena *arena = global ? &unit->persistent : &temporary;
                ConstantAddress *address = (ConstantAddress *)arena->alloc(sizeof(ConstantAddress));
                if (!address) return bad("out of memory");
                address->target = target;
                address->index = adjustment;
                if (global) global->constant_address = address;
                else locals->constant_address = address;
            }
            if (global) {
                if (global->constant_object) {
                    if (!global->constant_object->store(&unit->persistent, offset, adjustment)) return bad("out of memory");
                    global->constant_object->fields->callback = target;
                }
                if (!method_data(global, offset, target, adjustment)) return nullptr;
                return node(BLOCK);
            }
        } else if (global && global->is_constexpr) return bad("expected constant member function pointer");
    }
    if (type->kind == RECORD && nontrivial(type, 0)) {
        if (global) return bad("unsupported static memberwise copy");
        if (n->type->kind == RECORD) n = base_object(n, type);
        if (!n) return nullptr;
        return copy_part(stored_part(type, slot, nullptr, offset), n, false, false, 0);
    }
    if (type->kind == RECORD && copies_reference(type, n))
        return bad("copy deleted for rvalue reference member");
    if (floating(type) || floating(n->type)) {
        n = convert(type, n);
        if (!n) return nullptr;
    }
    if (type->read_only && (type->kind < VOID_TYPE || type->kind == NULLPTR_TYPE || type->kind == MEMBER_POINTER) &&
        (global ? global->type == type : locals && locals->slot == slot && locals->type == type)) {
        int64_t value;
        if (evaluate(n, &value)) {
            Arena *arena = global ? &unit->persistent : &temporary;
            int64_t *saved = (int64_t *)arena->alloc(sizeof(int64_t));
            if (!saved) return bad("out of memory");
            *saved = narrowed(type, value);
            if (global) global->constant_value = saved;
            else locals->constant_value = saved;
        }
    }
    bool stored_pointer = global && global->is_constexpr && global->constant_object &&
                    (pointer_table(global->type) || (global->type->kind == RECORD && !variant &&
                     !union_type(global->type) && !initializer_list_type(global->type)));
    if (object_pointer(type) && (scalar_pointer(type) || !pointer_like(n->type) ||
        same_unqualified_type(n->type->base, type->base)) &&
        (global ? stored_pointer || (global->type == type && (global->is_constexpr || n->kind == ADDR)) :
         type->read_only && locals && locals->slot == slot && locals->type == type && !locals->reference)) {
        // Only named static storage can provide a link-time address. Keep
        // element positions until the ELF relocation needs a byte addend.
        Arena views = {};
        ConstantEvaluation evaluation = {nullptr, 100000, 0, &views};
        Arena scratch = {};
        int64_t index;
        bool null_value = false;
        ConstantObject *array = evaluation.array_position(n, &index, &scratch, &null_value);
        if (stored_pointer) {
            ConstantObject *table = global->constant_object;
            if (!array && !null_value) return bad("expected constant pointer element");
            if (!table->store_position(&unit->persistent, offset, array, index))
                return bad("pointer element requires static storage");
            if (null_value) return node(BLOCK);
            ConstantObject *root = array->root_array();
            if (!data_address(global, offset, root->array_symbol,
                              array->row_offset + (int)index * type->base->size)) return nullptr;
            return node(BLOCK);
        }
        if (null_value) {
            Arena *arena = global ? &unit->persistent : &temporary;
            ConstantAddress *address = (ConstantAddress *)arena->alloc(sizeof(ConstantAddress));
            if (!address) return bad("out of memory");
            *address = {};
            if (global) {
                if (global->is_constexpr) global->constant_address = address;
                return node(BLOCK);
            }
            locals->constant_address = address;
        }
        if (array && array->root_array()->array_symbol) {
            Symbol *source = array->root_array()->array_symbol;
            Arena *arena = global ? &unit->persistent : &temporary;
            ConstantAddress *address = (ConstantAddress *)arena->alloc(sizeof(ConstantAddress));
            if (!address) return bad("out of memory");
            *address = {source, (int)index, array->row_offset, array->array_root ? array->array_type : nullptr};
            if (global) {
                if (global->is_constexpr) global->constant_address = address;
                if (!data_address(global, offset, source, address->row_offset + address->index * type->base->size))
                    return nullptr;
                return node(BLOCK);
            }
            locals->constant_address = address;
        }
    }
    if (type->kind == POINTER && type->signature) {
        Symbol *target = nullptr;
        if (static_address(n, &target)) {
            if (type->read_only && (global ? global->is_constexpr && global->type == type :
                locals && locals->slot == slot && locals->type == type)) {
                Arena *arena = global ? &unit->persistent : &temporary;
                ConstantAddress *address = (ConstantAddress *)arena->alloc(sizeof(ConstantAddress));
                if (!address) return bad("out of memory");
                address->target = target;
                if (global) global->constant_address = address;
                else locals->constant_address = address;
            }
            if (global && !global->constant_object) {
                if (target && !data_address(global, offset, target, 0)) return nullptr;
                return node(BLOCK);
            }
        } else if (global && global->is_constexpr) return bad("expected constant function address");
    }
    if (global) {
        if (type->kind == POINTER && (n->kind == ADDR || n->type->kind == ARRAY)) {
            Node *source = n->kind == ADDR ? n->left : n;
            int addend = 0;
            if (type->base->kind == RECORD && source->type->kind == RECORD) {
                addend = base_offset(source->type, type->base);
                if (addend < 0) return bad("invalid static base conversion");
                if (!check_base(source->type, type->base)) return nullptr;
            }
            Symbol *target = static_subobject(source, &addend);
            if (!target && source->kind == DEREF && global_expression && !global->is_constexpr &&
                !global->is_inline && !global->constant_object && !offset && same_type(type, global->type))
                return dynamic_initializer(global, n);
            if (!target || global->constant_object) return bad("expected static address");
            if (!data_address(global, offset, target, addend)) return nullptr;
            return node(BLOCK);
        }
        int64_t value;
        if (!evaluate(n, &value) || (type->kind == POINTER && value)) {
            if (global_expression && !global->is_constexpr && !global->is_inline &&
                (!global->owner || global->is_static) && !offset && same_type(type, global->type) && needs_execution(n))
                return dynamic_initializer(global, n);
            return bad("global initializer must be a constant integer or null");
        }
        if (type->kind == BOOL_TYPE)
            value = value != 0;
        if (global->is_constexpr && global->type == type && type->kind < VOID_TYPE && !global->constant_object) {
            // A standalone scalar has a one-element range for pointer arithmetic.
            global->constant_object = (ConstantObject *)unit->persistent.alloc(sizeof(ConstantObject));
            if (!global->constant_object) return bad("out of memory");
            global->constant_object->array_symbol = global;
            global->constant_object->count = 1;
        }
        if (global->constant_object &&
            !global->constant_object->store(&unit->persistent, offset, narrowed(type, value), variant))
            return bad("out of memory");
        for (int i = 0; i < type->size && i < 8; ++i)
            unit->data.data[global->offset + offset + i] =
                (unsigned char)((uint64_t)(int64_t)value >> (i * 8));
        return node(BLOCK);
    }
    Node *dest = node(VAR);
    if (!dest)
        return nullptr;
    dest->type = type;
    dest->value = slot - offset;
    dest->variant = variant;
    Node *assign = node(ASSIGN, dest, convert(type, n));
    if (!assign)
        return nullptr;
    assign->type = type;
    return node(EXPR, assign);
}

Node *Parser::initializer(Type *type, int slot, Symbol *global, int offset, int level, ClassInit *parsed) {
    if (level > 64)
        return bad("initializer nesting limit exceeded");
    bool aggregate = type->kind == RECORD || type->kind == ARRAY;
    if (is("{") && initializer_list_type(type)) {
        if (global) return store_list(list_literal(type, true), global, offset);
        // Empty lists have no backing storage, so the two zero words
        // also form a constant object in an automatic declaration.
        Lexer look = lexer;
        Token first;
        if (!next_token(&look, &first, &state->error)) return nullptr;
        if (matches(first, "}")) {
            next();
            next();
            Node *dest = node(VAR);
            if (!dest) return nullptr;
            dest->type = type;
            dest->value = slot - offset;
            return node(ZERO_FILL, dest);
        }
        Node *list = list_literal(type);
        return list ? init_value(type, slot, global, offset, list) : nullptr;
    }
    if ((enum_type(type) || type->kind == NULLPTR_TYPE) && take("{")) {
        // Only copy-list or subaggregate initialization reaches here.
        // An empty list value-initializes the enum, including constexpr.
        Node *value = nullptr;
        if (is("}")) {
            value = node(NUM);
            if (value) value->type = type;
        } else {
            value = expr();
            take(",");
        }
        if (!value || !expect("}", "expected one enum initializer")) return nullptr;
        return init_value(type, slot, global, offset, value);
    }
    if (type->kind == MEMBER_POINTER && take("{")) {
        Node *value = is("}") ? null_member(type) : expr(1, type);
        take(",");
        if (!value || !expect("}", "expected member pointer initializer")) return nullptr;
        return init_value(type, slot, global, offset, value);
    }
    bool string = type->kind == ARRAY && character_type(type->base) &&
                  tok.kind == TK_QUOTED && tok.text[tok.length - 1] == '"';
    bool flat = !parsed && level && !is("{") && flat_fields(type) && scalar_start();
    if (!parsed && !flat && (!aggregate || type->kind == RECORD) && !is("{")) {
        Node *value = expr(1, type);
        if (level && value && wide_character(type) && !list_integer(type, value))
            return bad("narrowing character initializer");
        if (level && value && (floating(type) || floating(value->type)) && !list_integer(type, value))
            return bad("narrowing floating-point initializer");
        return init_value(type, slot, global, offset, value);
    }
    ClassInit expanded = {};
    if (!parsed && type->kind == ARRAY && type->base->kind != ARRAY && array_expansions(nullptr)) {
        next();
        if (!arguments(&expanded.args, "}", nullptr, nullptr, nullptr, type->base)) return nullptr;
        parsed = &expanded;
    }
    bool elided = flat || (!parsed && level && type->kind == ARRAY && !string && !is("{"));
    if (!parsed && !string && !elided && !expect("{", "expected initializer list"))
        return nullptr;
    Node *group = node(BLOCK);
    if (!group)
        return nullptr;
    Node **tail = &group->left;
    // Static storage was already zeroed by section allocation.
    if (!global && !level) {
        Node *dest = node(VAR);
        if (!dest)
            return nullptr;
        dest->type = type;
        dest->value = slot;
        *tail = node(ZERO_FILL, dest);
        if (!*tail)
            return nullptr;
        tail = &(*tail)->next;
    }
    if (string) {
        ObjectImage bytes = {};
        Type *element = nullptr;
        if (!strings(&bytes, &element) || element->kind != type->base->kind || bytes.size > (size_t)type->size)
            return bad("invalid or oversized character array initializer");
        for (size_t i = 0; i < bytes.size; i += element->size) {
            Node *value = node(NUM);
            if (!value)
                return nullptr;
            value->type = element;
            value->value = read_unit(element, bytes.data + i);
            *tail = init_value(type->base, slot, global, offset + (int)i, value);
            if (!*tail)
                return nullptr;
            tail = &(*tail)->next;
        }
        return group;
    }

    Field *field = type->fields;
    int index = 0;
    while (parsed ? parsed->args != nullptr : elided ? !is("}") : !take("}")) {
        if (index && union_type(type)) return bad("too many union initializers");
        // A single same-class expression initializes the whole object.
        // Parse it once and reuse it for the first field otherwise.
        Node *input = nullptr;
        if (parsed) {
            input = parsed->args;
            parsed->args = input->next;
            input->next = nullptr;
        } else if (!index && type->kind == RECORD && !is("{") && (!field || field->type->kind != ARRAY)) {
            input = expr(1, field && address_signature(field->type) ? field->type : nullptr);
            if (!input) return nullptr;
            if (input->type->kind == RECORD && base_offset(input->type, type) >= 0) {
                if (flat) return init_value(type, slot, global, offset, input);
                take(",");
                if (!expect("}", "expected a single class initializer")) return nullptr;
                return init_value(type, slot, global, offset, input);
            }
        }
        if (has_vptr(type)) return bad("polymorphic class is not an aggregate");
        Type *element = type;
        Field *bits = field && field->bit_width ? field : nullptr;
        Field *variant = union_type(type) ? field : nullptr;
        if (variant && variant->type->kind == ARRAY && global && global->constant_object)
            return bad("constexpr union array initialization is unsupported");
        bool bind_reference = field && field->reference;
        bool rvalue = bind_reference && field->rvalue;
        bool base = field && !field->name.length;
        int pos = offset;
        if (type->kind == RECORD) {
            if (!field)
                return bad("too many record initializers");
            if (!index) {
                for (Field *f = field; f; f = f->next)
                    if (f->access) return bad("non-public subobject in aggregate initializer");
            }
            element = field->type;
            pos += field->offset;
            field = field->next;
        } else if (type->kind == ARRAY) {
            element = type->base;
            if (index >= type->size / element->size)
                return bad("too many array initializers");
            pos += index * element->size;
        } else if (index) {
            return bad("too many scalar initializers");
        }
        Symbol *ctor = special(element, true);
        if (bits) {
            if (!input) {
                bool braces = take("{");
                input = braces && is("}") ? node(NUM) : expr();
                if (braces) {
                    take(",");
                    if (!expect("}", "invalid bit-field initializer")) return nullptr;
                }
            }
            if (!input || !accepts(element, input) || (element->kind != SCOPED_ENUM && !list_integer(element, input)))
                return bad("invalid or narrowing bit-field initializer");
            Node *value = convert(element, input);
            if (!value) return nullptr;
            if (global) {
                int64_t raw;
                if (!evaluate(value, &raw)) return bad("expected constant bit-field initializer");
                raw = bit_value(bits, raw);
                if (global->constant_object && !global->constant_object->store(&unit->persistent, pos, raw, bits))
                    return bad("out of memory");
                write_bits(unit->data.data + global->offset + pos, bits, raw);
                *tail = node(BLOCK);
            } else {
                Node *dest = stored_part(element, slot, nullptr, pos);
                if (!dest) return nullptr;
                dest->bits = bits;
                dest->variant = variant;
                Node *store = node(ASSIGN, dest, value);
                if (!store) return nullptr;
                store->type = element;
                *tail = node(EXPR, store);
            }
        } else if (ctor || constructor_template(element)) {
            Node *part = stored_part(element, slot, global, pos);
            if (!part) return nullptr;
            *tail = construct(ctor, part, true, base, input);
        } else if (bind_reference) {
            if (global) return bad("static reference member storage is unsupported");
            Node *referent = input;
            if (!referent && is("{") && element->base->kind == RECORD) {
                referent = temporary_record(element->base, true);
            } else if (!referent) {
                bool braces = take("{");
                referent = braces && is("}") ? node(NUM) : expr();
                if (braces) {
                    take(",");
                    if (!expect("}", "expected '}'")) return nullptr;
                }
            }
            if (!referent) return nullptr;
            Node *address = reference_address(element, referent, rvalue);
            if (!address) return nullptr;
            // A temporary bound by aggregate list-initialization lives
            // with the aggregate, even through guaranteed copy elision.
            Node *owner = temporary_owner(referent);
            if (owner && owner->third) {
                if (!schedule(owner->right, 0)) return nullptr;
                owner->third = nullptr;
            }
            *tail = init_value(element, slot, nullptr, pos, address);
        } else if (variant && element->kind < VOID_TYPE) {
            if (!input) {
                bool braces = take("{");
                input = braces && is("}") ? node(NUM) : expr();
                if (braces) {
                    take(",");
                    if (!expect("}", "invalid union initializer")) return nullptr;
                }
            }
            if (!input || (element->kind != SCOPED_ENUM && !list_integer(element, input)))
                return bad("narrowing union initializer");
            *tail = init_value(element, slot, global, pos, input, variant);
        } else if (input) {
            if (wide_character(element) && !list_integer(element, input))
                return bad("narrowing character initializer");
            if (parsed == &expanded && element->kind < SCOPED_ENUM && !list_integer(element, input))
                return bad("narrowing array pack initializer");
            if ((floating(element) || floating(input->type)) && !list_integer(element, input))
                return bad("narrowing floating-point initializer");
            *tail = init_value(element, slot, global, pos, input);
        } else {
            *tail = initializer(element, slot, global, pos, level + 1);
        }
        if (!*tail)
            return nullptr;
        if (variant && element->kind == RECORD && !anonymous_union(variant)) {
            if (global) {
                if (global->constant_object && !global->constant_object->store(&unit->persistent, pos, 0, variant))
                    return bad("out of memory");
            } else {
                *tail = node(BLOCK, *tail);
                if (!*tail) return nullptr;
                (*tail)->variant = variant;
                (*tail)->result_slot = pos;
            }
        }
        tail = &(*tail)->next;
        ++index;
        if (parsed) continue;
        // The enclosing list owns its comma or closing brace.
        if (elided && (is("}") || (flat ? !field : index == type->size / type->base->size))) break;
        if (!take(",")) {
            if (!expect("}", "expected '}' after initializer"))
                return nullptr;
            break;
        }
    }
    if (aggregate && (field || type->kind == ARRAY))
        return fill_defaults(type, nullptr, group, slot, global, offset, index, level, true);
    return group;
}
