#include "tcpp.h"
#include <string.h>

static bool same(Token a, Token b) {
    return a.length == b.length && !memcmp(a.text, b.text, a.length);
}

static bool matches(Token a, const char *text) {
    return a.length == strlen(text) && !memcmp(a.text, text, a.length);
}

struct Local {
    Token name;
    int slot, scope;
    Local *next;
};

struct Operator {
    const char *text;
    Kind kind;
    int precedence;
};

static const Operator operators[] = {
    {"=", ASSIGN, 1}, {"+=", ADD, 1}, {"-=", SUB, 1}, {"*=", MUL, 1},
    {"/=", DIVIDE, 1}, {"%=", MOD, 1}, {"?", CHOOSE, 2},
    {"||", LOR, 3}, {"&&", LAND, 4}, {"|", BOR, 5}, {"^", BXOR, 6},
    {"&", BAND, 7}, {"==", EQ, 8}, {"!=", NE, 8},
    {"<", LT, 9}, {"<=", LE, 9}, {">", GT, 9}, {">=", GE, 9},
    {"<<", SHL, 10}, {">>", SHR, 10}, {"+", ADD, 11}, {"-", SUB, 11},
    {"*", MUL, 12}, {"/", DIVIDE, 12}, {"%", MOD, 12}
};

struct Parser {
    Lexer lexer;
    Token tok;
    TCPPState *state;
    Unit *unit;
    Arena temporary;
    Function fn;
    Local *locals;
    int scope, loops, depth;

    bool fail(const char *msg) {
        if (!state->error.message)
            state->error = {tok.at, msg};
        return false;
    }

    Node *bad(const char *msg) {
        fail(msg);
        return nullptr;
    }

    void next() {
        if (!state->error.message && !next_token(&lexer, &tok, &state->error))
            tok.kind = TK_END;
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
        static const char *const reserved[] = {
            "int", "return", "if", "else", "while", "for", "break", "continue",
            "extern", "void", "true", "false", "class", "struct", "switch", "do",
            "goto", "case", "default", "char", "long", "short", "unsigned", "const",
            "bool", "static", "double", "float", "enum", "sizeof", "nullptr"
        };
        for (size_t i = 0; i < sizeof(reserved) / sizeof(*reserved); ++i)
            if (is(reserved[i]))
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
        n->left = left;
        n->right = right;
        n->height = left ? left->height : 0;
        if (right && right->height > n->height)
            n->height = right->height;
        if (++n->height > 256)
            return bad("expression or statement too deep");
        return n;
    }

    Symbol *lookup(Token name) {
        for (Symbol *s = unit->symbols; s; s = s->next)
            if (same(name, s->name))
                return s;
        return nullptr;
    }

    bool add_local(Token name) {
        for (Local *l = locals; l && l->scope == scope; l = l->next)
            if (same(l->name, name))
                return fail("duplicate local declaration");
        if (fn.slots >= 1000000)
            return fail("too many local variables");
        Local *l = (Local *)temporary.alloc(sizeof(Local));
        if (!l)
            return fail("out of memory");
        *l = {name, ++fn.slots, scope, locals};
        locals = l;
        return true;
    }

    bool number(int32_t *result) {
        if (tok.kind != TK_DECIMAL)
            return fail("expected decimal integer");
        if (tok.length > 1 && tok.text[0] == '0')
            return fail("only decimal literals without leading zeroes are supported");
        int32_t value = 0;
        for (size_t i = 0; i < tok.length; ++i) {
            int digit = tok.text[i] - '0';
            if (value > (INT32_MAX - digit) / 10)
                return fail("integer literal exceeds INT32_MAX");
            value = value * 10 + digit;
        }
        *result = value;
        next();
        return true;
    }

    Node *expr(int minimum = 1);
    Node *unary();
    Node *statement();
    Node *block();
    Node *scoped_statement();
    Node *declaration();
    bool top_level();
};

Node *Parser::unary() {
    if (take("+"))
        return expr(13);
    if (is("-") || is("!") || is("~") || is("++") || is("--")) {
        Kind kind = is("-") ? NEG : is("!") ? NOT : is("~") ? INV : PREINC;
        int delta = is("--") ? -1 : 1;
        next();
        Node *operand = expr(13);
        if (!operand)
            return nullptr;
        if (kind == PREINC && operand->kind != VAR)
            return bad("increment requires a variable");
        Node *n = node(kind, operand);
        if (n)
            n->value = delta;
        return n;
    }
    Node *n = nullptr;
    if (take("(")) {
        n = expr();
        if (!n || !close())
            return nullptr;
    } else if (tok.kind == TK_DECIMAL || is("true") || is("false")) {
        n = node(NUM);
        if (!n)
            return nullptr;
        if (tok.kind == TK_DECIMAL) {
            if (!number(&n->value))
                return nullptr;
        } else {
            n->value = is("true");
            next();
        }
    } else if (identifier()) {
        Token name = tok;
        Local *local = locals;
        while (local && !same(local->name, name))
            local = local->next;
        Symbol *sym = local ? nullptr : lookup(name);
        if (!local && !sym)
            return bad("undeclared identifier");
        next();
        if (sym && sym->arity >= 0) {
            if (!expect("(", "expected '(' after function name"))
                return nullptr;
            Node *args = nullptr;
            int count = 0;
            if (!take(")")) {
                do {
                    Node *arg = expr();
                    if (!arg)
                        return nullptr;
                    arg->next = args; // evaluate arguments right to left
                    args = arg;
                    ++count;
                } while (take(","));
                if (!close())
                    return nullptr;
            }
            if (count != sym->arity)
                return bad("argument count mismatch");
            n = node(CALL, args);
        } else {
            n = node(VAR);
        }
        if (!n)
            return nullptr;
        n->symbol = sym;
        if (local)
            n->value = local->slot;
    } else {
        return bad("expected expression");
    }
    if (is("++") || is("--")) {
        if (n->kind != VAR)
            return bad("increment requires a variable");
        int delta = is("--") ? -1 : 1;
        next();
        n = node(POSTINC, n);
        if (n)
            n->value = delta;
    }
    return n;
}

Node *Parser::expr(int minimum) {
    if (++depth > 192)
        return bad("expression nesting limit exceeded");
    Node *lhs = unary();
    while (lhs && tok.kind == TK_PUNCT) {
        const Operator *op = nullptr;
        for (size_t i = 0; i < sizeof(operators) / sizeof(*operators); ++i)
            if (is(operators[i].text)) {
                op = &operators[i];
                break;
            }
        if (!op || op->precedence < minimum)
            break;
        bool assignment = op->precedence == 1;
        if (assignment && lhs->kind != VAR)
            return bad("assignment requires a variable");
        next();
        if (op->kind == CHOOSE) {
            Node *yes = expr();
            if (!yes || !expect(":", "expected ':'"))
                return nullptr;
            Node *no = expr();
            if (!no)
                return nullptr;
            lhs = node(CHOOSE, lhs, yes);
            if (lhs)
                lhs->third = no;
        } else {
            Node *rhs = expr(op->precedence + !assignment);
            if (!rhs)
                return nullptr;
            if (assignment && op->kind != ASSIGN)
                rhs = node(op->kind, lhs, rhs);
            lhs = node(assignment ? ASSIGN : op->kind, lhs, rhs);
        }
    }
    --depth;
    return lhs;
}

Node *Parser::declaration() {
    Node *group = node(BLOCK);
    if (!group)
        return nullptr;
    Node **tail = &group->left;
    do {
        if (!identifier() || !add_local(tok))
            return bad("expected local variable name");
        next();
        if (take("=")) {
            Node *var = node(VAR);
            if (!var)
                return nullptr;
            var->value = locals->slot;
            Node *value = expr();
            if (!value)
                return nullptr;
            *tail = node(EXPR, node(ASSIGN, var, value));
            if (!*tail)
                return nullptr;
            tail = &(*tail)->next;
        }
    } while (take(","));
    return semi() ? group : nullptr;
}

Node *Parser::block() {
    Node *list = node(BLOCK);
    if (!list)
        return nullptr;
    Node **tail = &list->left;
    while (!take("}")) {
        if (tok.kind == TK_END)
            return bad("expected '}'");
        *tail = statement();
        if (!*tail)
            return nullptr;
        tail = &(*tail)->next;
    }
    return list;
}

Node *Parser::scoped_statement() {
    Local *saved = locals;
    ++scope;
    Node *n = statement();
    --scope;
    locals = saved;
    return n;
}

Node *Parser::statement() {
    if (++depth > 192)
        return bad("statement nesting limit exceeded");
    Node *n = nullptr;
    if (take("{")) {
        Local *saved = locals;
        ++scope;
        n = block();
        --scope;
        locals = saved;
    } else if (take("int")) {
        n = declaration();
    } else if (take("return")) {
        Node *value = expr();
        if (value && semi())
            n = node(RETURN, value);
    } else if (take("if")) {
        if (!expect("(", "expected '('"))
            return nullptr;
        Node *cond = expr();
        if (!cond || !close())
            return nullptr;
        Node *yes = scoped_statement();
        if (!yes)
            return nullptr;
        n = node(IF, cond, yes);
        if (n && take("else"))
            n->third = scoped_statement();
    } else if (is("for") || is("while")) {
        bool is_for = is("for");
        next();
        if (!expect("(", "expected '('"))
            return nullptr;
        Local *saved = locals;
        ++scope;
        n = node(LOOP);
        if (!n)
            return nullptr;
        if (is_for) {
            if (take("int"))
                n->left = declaration();
            else if (!take(";")) {
                n->left = node(EXPR, expr());
                if (!semi())
                    return nullptr;
            }
            if (!take(";")) {
                n->right = expr();
                if (!semi())
                    return nullptr;
            }
            if (!is(")"))
                n->third = expr();
        } else {
            n->right = expr();
        }
        if (!close())
            return nullptr;
        ++loops;
        n->fourth = scoped_statement();
        --loops;
        --scope;
        locals = saved;
    } else if (is("break") || is("continue")) {
        if (!loops)
            return bad("loop control outside loop");
        n = node(is("break") ? BREAK : CONTINUE);
        next();
        if (!semi())
            return nullptr;
    } else if (take(";")) {
        n = node(BLOCK);
    } else {
        Node *value = expr();
        if (value && semi())
            n = node(EXPR, value);
    }
    --depth;
    return state->error.message ? nullptr : n;
}

// Only int parameters are supported at this stage of Itanium name encoding.
static char *linkage_name(Arena *a, Token name, int arity, bool c_linkage) {
    bool mangle = arity >= 0 && !c_linkage && !matches(name, "main");
    char *text = (char *)a->alloc(name.length + 24 + (mangle ? arity : 0));
    if (!text)
        return nullptr;
    char *p = text;
    if (mangle) {
        *p++ = '_';
        *p++ = 'Z';
        size_t power = 1;
        while (power <= name.length / 10)
            power *= 10;
        while (power) {
            *p++ = (char)('0' + name.length / power % 10);
            power /= 10;
        }
    }
    memcpy(p, name.text, name.length);
    p += name.length;
    if (mangle) {
        if (!arity)
            *p++ = 'v';
        for (int i = 0; i < arity; ++i)
            *p++ = 'i';
    }
    *p = 0;
    return text;
}

bool Parser::top_level() {
    bool external = take("extern");
    bool c_linkage = external && take("\"C\"");
    if (!expect("int", "expected 'int'") || !identifier())
        return fail("expected identifier");
    Token name = tok;
    next();
    int arity = -1;
    bool unnamed = false;
    fn = {};
    locals = nullptr;
    if (take("(")) {
        arity = 0;
        if (!take(")")) {
            if (!take("void")) {
                do {
                    if (!expect("int", "expected 'int' parameter"))
                        return false;
                    if (++arity > 1024)
                        return fail("too many parameters");
                    if (identifier()) {
                        if (!add_local(tok))
                            return false;
                        next();
                    } else {
                        unnamed = true;
                    }
                } while (take(","));
            }
            if (!close())
                return false;
        }
    }
    if (matches(name, "main") && arity != 0)
        return fail("expected int main()");
    Symbol *sym = lookup(name);
    if (sym) {
        if (sym->arity != arity)
            return fail("conflicting declaration");
        if (c_linkage && strlen(sym->link_name) != name.length)
            return fail("conflicting language linkage");
    } else {
        sym = (Symbol *)unit->persistent.alloc(sizeof(Symbol));
        if (!sym)
            return fail("out of memory");
        sym->name = name;
        sym->arity = arity;
        sym->link_name = linkage_name(&unit->persistent, name, arity, c_linkage);
        if (!sym->link_name)
            return fail("out of memory");
        sym->next = unit->symbols;
        unit->symbols = sym;
    }
    if ((arity >= 0 || external) && take(";"))
        return true;
    if (sym->defined)
        return fail("duplicate definition");
    sym->defined = true;
    if (arity < 0) {
        int32_t value = 0;
        if (take("=")) {
            bool negative = take("-");
            if (!number(&value))
                return false;
            if (negative)
                value = -value;
        }
        if (!semi())
            return false;
        sym->offset = unit->data.size;
        sym->size = 4;
        if (!unit->data.resize(sym->offset + 4))
            return fail("data section too large");
        for (int i = 0; i < 4; ++i)
            unit->data.data[sym->offset + i] = (unsigned char)((uint32_t)value >> (8 * i));
        return true;
    }
    if (unnamed)
        return fail("parameter name required in definition");
    if (!expect("{", "expected '{' or ';'"))
        return false;
    fn.symbol = sym;
    fn.body = block();
    if (!fn.body || state->error.message)
        return false;
#ifdef TCPP_WITH_PASSES
    const Pass *pass = state->pass;
    if (pass && pass->on_function)
        pass->on_function(&state->stats, &fn);
#endif
    if (!x86_64_generate(unit, &fn))
        return fail("cannot emit function");
#ifdef TCPP_WITH_PASSES
    if (pass && pass->on_x86_64_code) {
        FunctionCode code = {sym->link_name, unit->text.data + sym->offset, sym->size};
        pass->on_x86_64_code(&state->stats, &code);
    }
#endif
    return true;
}

bool parse_unit(TCPPState *state, Source source, Unit *unit) {
    Parser p = {};
    p.lexer = {source, 0, {1, 1}};
    p.state = state;
    p.unit = unit;
    p.next();
    if (p.tok.kind == TK_END)
        return p.fail("expected declaration");
    while (p.tok.kind != TK_END) {
        if (!p.top_level())
            return false;
        p.temporary.clear();
    }
    return !state->error.message;
}

// Preprocessor conditions use the same precedence and short-circuit rules as
// source expressions. This subset limits integer constants to signed 32 bits.
static bool constant(Node *n, int32_t *result) {
    if (!n)
        return false;
    if (n->kind == NUM) {
        *result = n->value;
        return true;
    }
    int32_t a, b;
    if (!constant(n->left, &a))
        return false;
    switch (n->kind) {
    case NEG: *result = (int32_t)(0u - (uint32_t)a); return true;
    case INV: *result = ~a; return true;
    case NOT: *result = !a; return true;
    case CHOOSE: return constant(a ? n->right : n->third, result);
    case LAND: if (!a) { *result = 0; return true; } break;
    case LOR: if (a) { *result = 1; return true; } break;
    default: break;
    }
    if (!constant(n->right, &b))
        return false;
    switch (n->kind) {
    case ADD: *result = (int32_t)((uint32_t)a + (uint32_t)b); break;
    case SUB: *result = (int32_t)((uint32_t)a - (uint32_t)b); break;
    case MUL: *result = (int32_t)((uint32_t)a * (uint32_t)b); break;
    case DIVIDE: case MOD:
        if (!b || (a == INT32_MIN && b == -1))
            return false;
        *result = n->kind == MOD ? a % b : a / b;
        break;
    case SHL: case SHR:
        if (b < 0 || b >= 32)
            return false;
        *result = n->kind == SHL ? (int32_t)((uint32_t)a << b) : a >> b;
        break;
    case BAND: *result = a & b; break;
    case BOR: *result = a | b; break;
    case BXOR: *result = a ^ b; break;
    case LT: *result = a < b; break;
    case LE: *result = a <= b; break;
    case GT: *result = a > b; break;
    case GE: *result = a >= b; break;
    case EQ: *result = a == b; break;
    case NE: *result = a != b; break;
    case LAND: case LOR: *result = !!b; break;
    default: return false;
    }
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
    p.next();
    Node *n = p.expr();
    int32_t result;
    if (p.tok.kind != TK_END || state.error.message || !constant(n, &result))
        return false;
    *value = result != 0;
    return true;
}
