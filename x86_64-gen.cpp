#include "tcpp.h"

// A forward branch stores the previous unresolved displacement in its own
// four-byte field. Section-relative offsets survive buffer growth.
struct Label {
    size_t head;
};

struct Loop {
    Label stop, step;
    Loop *outer;
};

struct Generator {
    Unit *unit;
    ObjectImage *text;
    Loop *loop;
    int depth;
    bool failed;

    void emit(unsigned byte) {
        if (failed || !text->resize(text->size + 1)) {
            failed = true;
            return;
        }
        text->data[text->size - 1] = (unsigned char)byte;
    }

    void pair(unsigned a, unsigned b) { emit(a); emit(b); }

    void word(uint32_t value) {
        for (int i = 0; i < 4; ++i)
            emit(value >> (8 * i));
    }

    void jump(Label *label, int condition = 0) {
        if (condition)
            pair(0x0f, condition);
        else
            emit(0xe9);
        size_t pos = text->size;
        word((uint32_t)label->head);
        label->head = pos;
    }

    void bind(Label *label) {
        while (label->head && !failed) {
            size_t pos = label->head;
            unsigned char *p = text->data + pos;
            uint32_t displacement = (uint32_t)(text->size - pos - 4);
            label->head = 0;
            for (int i = 0; i < 4; ++i) {
                label->head |= (size_t)p[i] << (8 * i);
                p[i] = (unsigned char)(displacement >> (8 * i));
            }
        }
    }

    void relocate(Symbol *symbol, unsigned type) {
        Relocation *r = (Relocation *)unit->persistent.alloc(sizeof(Relocation));
        if (!r) {
            failed = true;
            return;
        }
        *r = {text->size, symbol, type, unit->relocs};
        unit->relocs = r;
        word(0);
    }

    void variable(Node *n, bool store) {
        emit(store ? 0x89 : 0x8b);
        if (n->symbol) {
            emit(0x05); // [rip + disp32]
            relocate(n->symbol, 2); // R_X86_64_PC32
        } else {
            emit(0x85); // [rbp - slot * 4]
            word(-4 * n->value);
        }
    }

    void boolean(unsigned cc) {
        pair(0x0f, cc);
        emit(0xc0);
        pair(0x0f, 0xb6);
        emit(0xc0); // movzx eax, al
    }

    void call(Node *n);
    void expr(Node *n);
    void statement(Node *n);
};

void Generator::call(Node *n) {
    int argc = n->symbol->arity;
    int stack = argc > 6 ? argc - 6 : 0;
    // Pad before pushing arguments so the first stack argument stays at rsp.
    int pad = (depth + stack) & 1;
    if (pad) {
        emit(0x50);
        ++depth;
    }
    for (Node *arg = n->left; arg; arg = arg->next) {
        expr(arg);
        emit(0x50);
        ++depth;
    }
    static const unsigned char regs[] = {7, 6, 2, 1, 0, 1};
    for (int i = 0; i < argc && i < 6; ++i) {
        if (i >= 4)
            emit(0x41);
        emit(0x58 + regs[i]);
        --depth;
    }
    emit(0xe8);
    relocate(n->symbol, 4); // R_X86_64_PLT32
    if (stack + pad) {
        pair(0x48, 0x81);
        emit(0xc4);
        word(8 * (stack + pad));
        depth -= stack + pad;
    }
}

void Generator::expr(Node *n) {
    if (failed)
        return;
    switch (n->kind) {
    case NUM:
        emit(0xb8);
        word(n->value);
        return;
    case VAR:
        variable(n, false);
        return;
    case CALL:
        call(n);
        return;
    case ASSIGN:
        expr(n->right);
        variable(n->left, true);
        return;
    case PREINC: case POSTINC:
        variable(n->left, false);
        if (n->kind == POSTINC)
            pair(0x89, 0xc1);
        pair(0x83, 0xc0);
        emit(n->value);
        variable(n->left, true);
        if (n->kind == POSTINC)
            pair(0x89, 0xc8);
        return;
    case NEG: case INV: case NOT:
        expr(n->left);
        if (n->kind == NOT) {
            pair(0x85, 0xc0);
            boolean(0x94);
        } else {
            pair(0xf7, n->kind == NEG ? 0xd8 : 0xd0);
        }
        return;
    case LAND: case LOR: {
        Label end = {};
        expr(n->left);
        pair(0x85, 0xc0);
        jump(&end, n->kind == LAND ? 0x84 : 0x85);
        expr(n->right);
        bind(&end);
        pair(0x85, 0xc0);
        boolean(0x95);
        return;
    }
    case CHOOSE: {
        Label no = {}, end = {};
        expr(n->left);
        pair(0x85, 0xc0);
        jump(&no, 0x84);
        expr(n->right);
        jump(&end);
        bind(&no);
        expr(n->third);
        bind(&end);
        return;
    }
    default: break;
    }
    expr(n->left);
    emit(0x50); // save lhs
    ++depth;
    expr(n->right);
    --depth;
    pair(0x89, 0xc1); // mov ecx, eax
    emit(0x58);       // pop rax
    switch (n->kind) {
    case ADD: pair(0x01, 0xc8); break;
    case SUB: pair(0x29, 0xc8); break;
    case MUL: pair(0x0f, 0xaf); emit(0xc1); break;
    case DIVIDE: case MOD:
        emit(0x99); // cdq
        pair(0xf7, 0xf9); // idiv ecx
        if (n->kind == MOD)
            pair(0x89, 0xd0);
        break;
    case BAND: pair(0x21, 0xc8); break;
    case BXOR: pair(0x31, 0xc8); break;
    case BOR: pair(0x09, 0xc8); break;
    case SHL: pair(0xd3, 0xe0); break;
    case SHR: pair(0xd3, 0xf8); break;
    case LT: case LE: case GT: case GE: case EQ: case NE: {
        static const unsigned cc[] = {0x9c, 0x9e, 0x9f, 0x9d, 0x94, 0x95};
        pair(0x39, 0xc8);
        boolean(cc[n->kind - LT]);
        break;
    }
    default: failed = true;
    }
}

void Generator::statement(Node *n) {
    if (!n || failed)
        return;
    switch (n->kind) {
    case BLOCK:
        for (Node *s = n->left; s; s = s->next)
            statement(s);
        break;
    case RETURN:
        expr(n->left);
        pair(0xc9, 0xc3); // leave, ret
        break;
    case EXPR:
        expr(n->left);
        break;
    case IF: {
        Label no = {}, end = {};
        expr(n->left);
        pair(0x85, 0xc0);
        jump(&no, 0x84);
        statement(n->right);
        if (n->third)
            jump(&end);
        bind(&no);
        statement(n->third);
        bind(&end);
        break;
    }
    case LOOP: {
        Loop inner = {{}, {}, loop};
        loop = &inner;
        statement(n->left);
        size_t start = text->size;
        if (n->right) {
            expr(n->right);
            pair(0x85, 0xc0);
            jump(&inner.stop, 0x84);
        }
        statement(n->fourth);
        bind(&inner.step);
        if (n->third)
            expr(n->third);
        emit(0xe9);
        word((uint32_t)(start - text->size - 4));
        bind(&inner.stop);
        loop = inner.outer;
        break;
    }
    case BREAK: jump(&loop->stop); break;
    case CONTINUE: jump(&loop->step); break;
    default: failed = true;
    }
}

bool x86_64_generate(Unit *unit, const Function *fn) {
    Generator g = {unit, &unit->text, nullptr, 0, false};
    Symbol *symbol = fn->symbol;
    symbol->offset = unit->text.size;
    Node *first = fn->body->left;
    if (first && !first->next && first->kind == RETURN && first->left->kind == NUM) {
        g.expr(first->left);
        g.emit(0xc3);
    } else {
        g.emit(0x55);
        g.pair(0x48, 0x89);
        g.emit(0xe5); // mov rbp, rsp
        if (fn->slots) {
            g.pair(0x48, 0x81);
            g.emit(0xec);
            g.word((fn->slots * 4 + 15) & ~15);
        }
        static const unsigned char regs[] = {7, 6, 2, 1, 0, 1};
        for (int i = 0; i < symbol->arity; ++i) {
            unsigned reg = 0;
            if (i >= 6) {
                g.pair(0x8b, 0x85);
                g.word(16 + 8 * (i - 6));
            } else {
                if (i >= 4)
                    g.emit(0x44);
                reg = regs[i];
            }
            g.pair(0x89, 0x85 + reg * 8);
            g.word(-4 * (i + 1));
        }
        g.statement(fn->body);
        g.pair(0x31, 0xc0); // implicit return 0 for main
        g.pair(0xc9, 0xc3);
    }
    symbol->size = unit->text.size - symbol->offset;
    return !g.failed && g.depth == 0;
}
