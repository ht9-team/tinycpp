#include "tcppast.h"
#include <string.h>

static const unsigned char regs[6] = {7, 6, 2, 1, 0, 1};
static const unsigned cc[6] = {0x9c, 0x9e, 0x9f, 0x9d, 0x94, 0x95};
static const unsigned ptr_cc[6] = {0x92, 0x96, 0x97, 0x93, 0x94, 0x95};

struct Loop {
    Label stop, step;
    Loop *outer;
    bool selection;
};

struct ProtectedScope {
    Node *region;
    ProtectedScope *outer;
};

// Only the initialization subtree sees the destination substitution. Nested
// initializers may target a field of an enclosing result under construction.
struct Placement {
    Node *destination;
    int slot;
    Placement *previous;
};

// A call can abandon a partially evaluated expression. Transfer to a
// shared out-of-line cleanup path for this lexical state and handler.
struct Rollback {
    Node *release;
    Rollback *previous;
    Placement *placement;
};

// Completed backing arrays awaiting the end of the full-expression.
// A landing may still refer to this chain after codegen leaves the call.
struct ListCleanup {
    Node *action;
    ListCleanup *previous;
};

struct Landing {
    Label label, suffix;
    Node *cleanups, *handler, *parameters, *guard, *completed;
    Rollback *rollback;
    ListCleanup *lists;
    Landing *next;
};

struct Generator {
    Unit *unit;
    ObjectImage *text;
    Loop *loop;
    int depth, result_pointer, incoming_frame;
    bool failed;
    Placement *placement;
    ProtectedScope *protection;
    Node *guard, *completed;
    Landing *landings;
    Rollback *rollback;
    ListCleanup *lists;
    int exception_slot, frame_bytes, list_base;
    bool unwinding, evaluating;
    Label terminate;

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

    // Each forward displacement holds the previous unresolved offset.
    void jump(Label *label, int condition = 0) {
        if (condition)
            pair(0x0f, condition);
        else
            emit(0xe9);
        size_t pos = text->size;
        if (label->position) {
            word((uint32_t)(label->position - 1 - pos - 4));
            return;
        }
        word((uint32_t)label->head);
        label->head = pos;
    }

    void bind(Label *label) {
        label->position = text->size + 1;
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

    void cleanup_result(Node *cleanup) {
        if (!cleanup) return;
        emit(0x50); // preserve the scalar bits or address across destructors
        ++depth;
        statement(cleanup);
        --depth;
        emit(0x58);
    }

    void finish_frame() {
        if (incoming_frame) {
            pair(0x48, 0x8b);
            emit(0xad); // mov rbp, [rbp - incoming_frame]
            word(-incoming_frame);
        }
        pair(0xc9, 0xc3); // leave, ret
    }

    void local_address(int slot) {
        for (Placement *p = placement; p; p = p->previous) {
            int offset = p->slot - slot;
            if (offset < 0 || offset >= p->destination->type->size) continue;
            Placement *saved = placement;
            placement = p->previous;
            address(p->destination);
            placement = saved;
            if (offset) {
                pair(0x48, 0x05);
                word(offset);
            }
            return;
        }
        pair(0x48, 0x8d);
        emit(0x85);
        word(-slot);
    }

    int field_key(Node *n) {
        return n->bits ? 8 * n->bits->bit_width + n->bits->bit_shift : 0;
    }

    // Once the selected lvalue's address has been evaluated, no calls
    // intervene before its load or store. Keep its layout in r11d.
    void select_layout(Node *n) {
        if (n->mixed_bits) return;
        pair(0x41, 0xbb);
        word(field_key(n));
    }

    void adjust_base(int slot, int delta) {
        if (slot) {
            pair(0x4c, 0x8b);
            emit(0x18); // mov r11, [rax]
            pair(0x49, 0x03);
            emit(0x83); // add rax, [r11 - (slot + 2) * 8]
            word(-8 * (slot + 2));
        }
        if (delta) {
            pair(0x48, 0x05);
            word(delta);
        }
    }

    void address(Node *n) {
        if (n->kind == RESULT_OBJECT) {
            if (!result_pointer) failed = true;
            pair(0x48, 0x8b);
            emit(0x85);
            word(-result_pointer);
        } else if (n->kind == RAISE || n->kind == TEMPORARY || n->kind == METHOD_VALUE || ((n->kind == CALL || n->kind == VA_ARG) && aggregate_abi(n->type))) {
            expr(n);
        } else if (n->kind == DEREF) {
            expr(n->left);
        } else if (n->kind == MEMBER) {
            address(n->left);
            adjust_base(n->base_slot, n->value);
        } else if (n->kind == SEQUENCE) {
            statement(n->left);
            address(n->right);
        } else if (n->kind == CHOOSE) {
            Label no = {}, end = {};
            expr(n->left);
            test(n->left->type);
            jump(&no, 0x84);
            address(n->right);
            if (n->mixed_bits) select_layout(n->right);
            jump(&end);
            bind(&no);
            address(n->third);
            if (n->mixed_bits) select_layout(n->third);
            bind(&end);
        } else if (n->kind == ASSIGN || n->kind == COMPOUND || n->kind == PREINC) {
            expr(n);
            if (!aggregate_abi(n->type) && n->type->kind != ARRAY) {
                pair(0x48, 0x89);
                emit(0xc8); // the scalar store left the destination in rcx
            }
        } else if (n->kind == VAR) {
            if (n->symbol) {
                pair(0x48, 0x8d);
                emit(0x05);
                relocate(n->symbol, 2); // R_X86_64_PC32
            } else local_address(n->value);
        } else {
            failed = true;
        }
    }

    // Dispatch only the memory access. Re-evaluating either operand
    // here would repeat side effects in the condition or the subscript.
    void access_layout(Node *n, bool write, Label *done, bool last) {
        if (n->mixed_bits) {
            if (n->kind == CHOOSE) {
                access_layout(n->right, write, done, false);
                access_layout(n->third, write, done, last);
            } else access_layout(n->kind == SEQUENCE ? n->right : n->left, write, done, last);
            return;
        }
        Label skip = {};
        if (!last) {
            pair(0x41, 0x81);
            emit(0xfb); // cmp r11d, layout
            word(field_key(n));
            jump(&skip, 0x85);
        }
        if (write) store(n);
        else load(n);
        if (!last) {
            jump(done);
            bind(&skip);
        }
    }

    void extract_bits(Field *field) {
        int shift = 64 - field->bit_width;
        if (shift > field->bit_shift) {
            pair(0x48, 0xc1);
            pair(0xe0, shift - field->bit_shift); // shl rax
        }
        if (shift) {
            pair(0x48, 0xc1);
            pair(signed_bits(field->type) ? 0xf8 : 0xe8, shift);
        }
        if (field->type->size < 8) pair(0x89, 0xc0);
    }

    // Touch only the bytes spanned by the field. The declared type can
    // be wider than the space left in a base subobject or a packed run.
    void load(Node *operand) {
        if (operand->mixed_bits) {
            Label done = {};
            access_layout(operand, false, &done, true);
            bind(&done);
            return;
        }
        Type *t = operand->type;
        Field *field = operand->bits;
        if (field) {
            pair(0x49, 0x89);
            emit(0xc0); // mov r8,rax
            pair(0x31, 0xc0);
            int bytes = (field->bit_shift + field->bit_width + 7) / 8;
            for (int i = bytes - 1; i >= 0; --i) {
                if (i < bytes - 1) {
                    pair(0x48, 0xc1);
                    pair(0xe0, 8);
                }
                pair(0x41, 0x8a);
                pair(0x40, i); // mov al,[r8+i]
            }
            extract_bits(field);
            return;
        }
        t = representation(t);
        if (t->kind == ARRAY || aggregate_abi(t))
            return;
        if (t->size == 2) {
            pair(0x0f, t->kind == SHORT_TYPE ? 0xbf : 0xb7);
            emit(0x00);
        } else if (t->size == 1) {
            pair(0x0f, t->kind == CHAR_TYPE || t->kind == SCHAR_TYPE ? 0xbe : 0xb6);
            emit(0x00); // movsx eax, byte [rax]
        } else {
            if (t->size == 8)
                emit(0x48);
            pair(0x8b, 0x00);
        }
    }

    // RCX stays live for a chained assignment, RDX for postfix ++/--.
    void store(Node *operand) {
        if (operand->mixed_bits) {
            Label done = {};
            access_layout(operand, true, &done, true);
            bind(&done);
            return;
        }
        Type *t = operand->type;
        Field *field = operand->bits;
        if (field) {
            if (t->kind == BOOL_TYPE) {
                pair(0x85, 0xc0);
                boolean(0x95);
            }
            if (field->bit_shift) {
                pair(0x48, 0xc1);
                pair(0xe0, field->bit_shift);
            }
            pair(0x49, 0x89);
            emit(0xc0); // mov r8,rax
            int end = field->bit_shift + field->bit_width;
            for (int i = 0; 8 * i < end; ++i) {
                int mask = end - 8 * i >= 8 ? 255 : (1 << (end - 8 * i)) - 1;
                if (!i) mask &= 255 << field->bit_shift;
                if (i) {
                    pair(0x49, 0xc1);
                    pair(0xe8, 8); // shr r8,8
                }
                if (mask == 255) {
                    pair(0x44, 0x88);
                    pair(0x41, i); // mov [rcx+i],r8b
                } else {
                    pair(0x45, 0x89);
                    emit(0xc1); // mov r9d,r8d
                    pair(0x41, 0x80);
                    pair(0xe1, mask); // and r9b,mask
                    pair(0x44, 0x8a);
                    pair(0x51, i); // mov r10b,[rcx+i]
                    pair(0x41, 0x80);
                    pair(0xe2, mask ^ 255);
                    pair(0x45, 0x08);
                    emit(0xd1); // or r9b,r10b
                    pair(0x44, 0x88);
                    pair(0x49, i); // mov [rcx+i],r9b
                }
            }
            extract_bits(field);
            return;
        }
        t = representation(t);
        // RCX holds the address, RAX the value of the assignment expression.
        if (t->size == 8)
            emit(0x48);
        if (t->kind == BOOL_TYPE) {
            pair(0x85, 0xc0);
            boolean(0x95);
        }
        if (t->size == 2)
            emit(0x66);
        pair(t->size == 1 ? 0x88 : 0x89, 0x01);
        if (t->size == 2) {
            pair(0x0f, t->kind == SHORT_TYPE ? 0xbf : 0xb7);
            emit(0xc0);
        }
        if (t->kind == CHAR_TYPE || t->kind == SCHAR_TYPE || t->kind == UCHAR_TYPE) {
            pair(0x0f, t->kind == CHAR_TYPE || t->kind == SCHAR_TYPE ? 0xbe : 0xb6);
            emit(0xc0);
        }
    }

    void test(Type *t) {
        if (pointer_like(t) || t->size == 8)
            emit(0x48);
        if (floating(t)) pair(0xd1, 0xe0); // discard sign, including -0
        else pair(0x85, 0xc0);
    }

    // Expressions use raw bits in RAX, so ordinary loads, spills, stack
    // temporaries and stores do not depend on the floating-point width.
    void xmm(Type *type, bool read, int reg = 0) {
        emit(0x66);
        if (type->size == 8) emit(0x48);
        pair(0x0f, read ? 0x7e : 0x6e);
        emit(0xc0 + 9 * reg);
    }

    void real_op(Type *type, unsigned opcode, unsigned modrm) {
        emit(type->size == 8 ? 0xf2 : 0xf3);
        pair(0x0f, opcode);
        emit(modrm);
    }

    void real_convert(Type *from, Type *to);
    void calculate(Kind kind, Type *left, Type *right);

    void boolean(unsigned cc) {
        pair(0x0f, cc);
        emit(0xc0);
        pair(0x0f, 0xb6);
        emit(0xc0); // movzx eax, al
    }

    void call(Node *n);
    void va_record(Node *n);
    void transfer(Node *n, int condition);
    void push_rollback(Node *release);
    void guarded_init(Node *init, Node *release);
    void emit_landings(Symbol *symbol);
    void load_exit_top() {
        pair(0x48, 0x8b);
        emit(0x05); // mov rax,[rip+top]
        relocate(unit->exit_top, 2);
    }
    void replace_exit_top(Label *retry) {
        pair(0xf0, 0x48);
        pair(0x0f, 0xb1);
        emit(0x0d); // lock cmpxchg [rip+top],rcx
        relocate(unit->exit_top, 2);
        jump(retry, 0x85);
    }
    void exception_word(bool store) {
        Symbol *state = exception_storage(unit);
        if (!state) {
            failed = true;
            return;
        }
        pair(0x4c, store ? 0x89 : 0x8b);
        emit(0x1d); // mov [rip+pending], r11 or the inverse
        relocate(state, 2);
    }
    void immediate(Type *type, int64_t value);
    void list_flag(int index, bool active) {
        pair(0xc6, 0x85); // mov byte ptr [rbp-offset], imm8
        word(-(list_base + index));
        emit(active);
    }
    void finish_lists();
    void evaluate(Node *n);
    void expr(Node *n);
    void statement(Node *n);
};

void Generator::real_convert(Type *from, Type *to) {
    from = representation(from);
    to = representation(to);
    if (from->kind == to->kind || to->kind == VOID_TYPE) return;
    if (floating(from)) {
        xmm(from, false);
        if (floating(to)) {
            real_op(from, 0x5a, 0xc0);
            xmm(to, true);
            return;
        }
        bool upper = unsigned_integer(to) && to->size == 8;
        Label low = {}, done = {};
        if (upper) {
            // Subtract 2^63 before CVTT for the unsigned upper half.
            immediate(from, from->size == 8 ? 0x43e0000000000000LL : 0x5f000000);
            pair(0x48, 0x89);
            emit(0xc1);
            xmm(from, false, 1);
            if (from->size == 8) emit(0x66);
            pair(0x0f, 0x2e);
            emit(0xc1);
            jump(&low, 0x82);
            real_op(from, 0x5c, 0xc1);
            pair(from->size == 8 ? 0xf2 : 0xf3, 0x48);
            pair(0x0f, 0x2c);
            emit(0xc0);
            pair(0x48, 0x0f);
            pair(0xba, 0xe8);
            emit(63);
            jump(&done);
            bind(&low);
        }
        pair(from->size == 8 ? 0xf2 : 0xf3, 0x48);
        pair(0x0f, 0x2c);
        emit(0xc0);
        if (upper) bind(&done);
        return;
    }
    if (from->size < 8) {
        if (unsigned_integer(from)) pair(0x89, 0xc0);
        else pair(0x48, 0x98);
    }
    bool upper = unsigned_integer(from) && from->size == 8;
    Label low = {}, done = {};
    if (upper) {
        pair(0x48, 0x85);
        emit(0xc0);
        jump(&low, 0x89);
        // Halve with a sticky bit before signed conversion, then double.
        pair(0x48, 0x89);
        emit(0xc2);
        pair(0x83, 0xe2);
        emit(1);
        pair(0x48, 0xd1);
        emit(0xe8);
        pair(0x48, 0x09);
        emit(0xd0);
        pair(to->size == 8 ? 0xf2 : 0xf3, 0x48);
        pair(0x0f, 0x2a);
        emit(0xc0);
        real_op(to, 0x58, 0xc0);
        jump(&done);
        bind(&low);
    }
    pair(to->size == 8 ? 0xf2 : 0xf3, 0x48);
    pair(0x0f, 0x2a);
    emit(0xc0);
    if (upper) bind(&done);
    xmm(to, true);
}

void Generator::transfer(Node *n, int condition) {
    if (unwinding) {
        jump(&terminate, condition);
        return;
    }
    Node *params = n->kind == CALL ? n->third : nullptr;
    Node *handler = protection ? protection->region : nullptr;
    // A handler inside the body keeps the constructed subobjects alive.
    Node *members = !handler || handler->value ? completed : nullptr;
    for (Landing *p = landings; p; p = p->next) {
        if (p->guard == guard && p->rollback == rollback && p->lists == lists && p->handler == handler &&
            p->completed == members && p->cleanups == n->unwind && p->parameters == params) {
            jump(&p->label, condition);
            return;
        }
    }
    Landing *path = (Landing *)unit->persistent.alloc(sizeof(Landing));
    if (!path) {
        failed = true;
        return;
    }
    path->cleanups = n->unwind;
    path->completed = members;
    path->handler = handler;
    path->guard = guard;
    path->rollback = rollback;
    path->lists = lists;
    path->parameters = params;
    path->next = landings;
    landings = path;
    jump(&path->label, condition);
}

// Only guard initialization after the allocation has returned. A landing
// can outlive this recursive walk and shares the outer rollback chain.
void Generator::push_rollback(Node *release) {
    Rollback *r = (Rollback *)unit->persistent.alloc(sizeof(Rollback));
    if (!r) {
        failed = true;
        return;
    }
    r->release = release;
    r->previous = rollback;
    r->placement = placement;
    rollback = r;
}

void Generator::guarded_init(Node *init, Node *release) {
    Rollback *saved = rollback;
    push_rollback(release);
    statement(init);
    rollback = saved;
}

void Generator::emit_landings(Symbol *symbol) {
    unwinding = true;
    bool barrier = symbol->nonthrowing || symbol->init_order || symbol->fini_order ||
                   (symbol->link_name && !strcmp(symbol->link_name, "main"));
    for (Landing *p = landings; p && !failed; p = p->next) {
        bind(&p->label);
        if (!p->handler && !p->parameters && !p->cleanups && !p->guard && !p->rollback && !p->completed && !p->lists) {
            if (barrier) jump(&terminate);
            else {
                exception_word(true);
                finish_frame();
            }
            continue;
        }
        // Discard argument staging and expression temporaries. Local
        // addresses are still relative to the aligned frame pointer.
        pair(0x48, 0x8d);
        emit(0xa5); // lea rsp, [rbp-frame_bytes]
        word(-frame_bytes);
        int slot = p->handler ? p->handler->result_slot : exception_slot;
        pair(0x4c, 0x89);
        emit(0x9d); // mov [rbp-slot], r11
        word(-slot);
        pair(0x45, 0x31);
        emit(0xdb); // xor r11d, r11d
        exception_word(true);
        statement(p->parameters);
        if (p->suffix.position) {
            jump(&p->suffix);
            continue;
        }
        for (Rollback *r = p->rollback; r; r = r->previous) {
            // A redirected prvalue already lives in the final destination.
            // The outer allocation and its inner members can use different slots.
            placement = r->placement;
            if (r->release->kind != BLOCK || r->release->right) {
                statement(r->release);
                continue;
            }
            // Consecutive array elements usually differ by one destructor.
            // Emit their shared tail once, after saving each exception.
            Landing *q = p->next;
            for (Node *s = r->release->left; s; s = s->next) {
                if (q && q->handler == p->handler && q->guard == p->guard && q->cleanups == p->cleanups &&
                    q->completed == p->completed && q->lists == p->lists && q->rollback && !q->suffix.position &&
                    q->rollback->previous == r->previous && q->rollback->placement == placement &&
                    q->rollback->release->kind == BLOCK && !q->rollback->release->right &&
                    q->rollback->release->left == s) {
                    bind(&q->suffix);
                    q = q->next;
                }
                statement(s);
            }
        }
        placement = nullptr;
        lists = p->lists;
        evaluating = true;
        finish_lists();
        evaluating = false;
        // A retry must not reuse the static storage while its previous
        // attempt is still destroying partially constructed subobjects.
        if (p->guard) {
            address(p->guard);
            pair(0xc7, 0x00);
            word(0);
        }
        Node *stop = p->handler ? p->handler->unwind : nullptr;
        for (Node *c = p->cleanups; c && c != stop; c = c->next) statement(c);
        for (Node *c = p->completed; c; c = c->next) statement(c);
        if (p->handler) {
            jump(&p->handler->target);
        } else if (barrier) {
            jump(&terminate);
        } else {
            pair(0x4c, 0x8b);
            emit(0x9d);
            word(-slot);
            exception_word(true);
            finish_frame();
        }
    }
    if (terminate.head) {
        bind(&terminate);
        // Linux x86-64 default terminate: raise SIGABRT, then exit if
        // a signal handler returns. No host unwinder or runtime required.
        emit(0xb8); word(39); pair(0x0f, 0x05); // getpid
        pair(0x89, 0xc7);
        emit(0xbe); word(6);
        emit(0xb8); word(62); pair(0x0f, 0x05); // kill
        emit(0xbf); word(134);
        emit(0xb8); word(231); pair(0x0f, 0x05); // exit_group
        pair(0x0f, 0x0b);
    }
}

// The incoming stack argument area starts at rsp + 8. Its alignment is
// set by the strongest memory argument, excluding invisible references.
// A variadic caller also considers the actual unnamed arguments.
static int argument_alignment(Symbol *symbol) {
    int alignment = 16;
    if (symbol->stack_words) {
        for (Parameter *p = symbol->params; p; p = p->next)
            if (p->abi_slot >= 6 && !p->abi_pointer && p->type->align > alignment)
                alignment = p->type->align;
    }
    return alignment;
}

void Generator::call(Node *n) {
    int count = n->symbol->registers;
    int stack = n->symbol->stack_words;
    int vectors = n->symbol->vector_registers;
    int alignment = argument_alignment(n->symbol);
    if (n->symbol->variadic) {
        for (Node *arg = n->left; arg; arg = arg->next) {
            int slot = arg->abi_slot;
            if (slot < -8) continue;
            bool aggregate = aggregate_abi(arg->type);
            if (slot >= 6) {
                int end = slot - 6 + (aggregate ? (arg->type->size + 7) / 8 : 1);
                if (end > stack) stack = end;
                if (aggregate && arg->type->align > alignment) alignment = arg->type->align;
                continue;
            }
            int parts = aggregate && register_bytes(arg->type) > 8 ? 2 : 1;
            for (int i = 0; i < parts; ++i) {
                int reg = i ? arg->abi_tail : slot;
                if (reg < 0 && -reg > vectors) vectors = -reg;
                if (reg >= count) count = reg + 1;
            }
        }
    }
    // C++17 sequences the callee before its arguments. Keep its address
    // above the outgoing area, safe from nested argument evaluations.
    if (n->right) expr(n->right);
    int outer_depth = depth, pad = 0, slots = count + vectors;
    if (alignment > 16) {
        // Variable padding belongs *above* the arguments. Save the
        // original stack pointer there, outside the callee's writable
        // parameter slots. Exception paths already reset rsp from rbp.
        pair(0x49, 0x89);
        emit(0xe3); // mov r11, rsp
        pair(0x48, 0x81);
        emit(0xec);
        word(8 * (stack + (n->right ? 2 : 1)));
        pair(0x48, 0x81);
        emit(0xe4); // and rsp, -alignment
        word(-alignment);
        pair(0x4c, 0x89);
        pair(0x9c, 0x24); // mov [rsp+stack*8], r11
        word(8 * stack);
        if (n->right) {
            pair(0x48, 0x89);
            pair(0x84, 0x24); // mov [rsp+stack*8+8], rax
            word(8 * (stack + 1));
        }
        depth = 0; // count nested pushes from the newly aligned area
    } else {
        if (n->right) {
            emit(0x50);
            ++depth;
        }
        pad = (depth + stack) & 1;
        slots += stack + pad;
    }
    if (slots) {
        pair(0x48, 0x81);
        emit(0xec);
        word(8 * slots);
        depth += slots;
    }
    // Stage register values below the outgoing stack area. Nested calls
    // use lower addresses, so a partial argument list stays intact.
    Rollback *before_args = rollback;
    for (Node *arg = n->left; arg; arg = arg->next) {
        expr(arg);
        if (arg->after_call && (arg->next || n->construction)) push_rollback(arg->after_call);
        int pos = arg->abi_slot;
        if (pos < -8) continue; // empty argument, still evaluated above
        if (pos < 0) pos = count - 1 - pos;
        else if (pos >= 6) pos += count + vectors - 6;
        if (aggregate_abi(arg->type)) {
            pair(0x48, 0x89);
            emit(0xc6); // mov rsi, rax
            int remaining = arg->abi_slot < 6 ? register_bytes(arg->type) : arg->type->size;
            bool split = remaining > 8 && arg->abi_slot < 6;
            do {
                int bytes = split ? 8 : remaining;
                pair(0x48, 0x8d);
                pair(0xbc, 0x24); // lea rdi, [rsp+disp32]
                word(8 * pos);
                emit(0xb9);
                word(bytes);
                pair(0xf3, 0xa4);
                remaining -= bytes;
                split = false;
                pos = arg->abi_tail < 0 ? count - 1 - arg->abi_tail : arg->abi_tail;
            } while (remaining);
        } else {
            pair(0x48, 0x89);
            pair(0x84, 0x24);
            word(8 * pos);
        }
    }
    if (n->symbol->indirect_return) {
        local_address(n->result_slot);
        pair(0x48, 0x89);
        pair(0x04, 0x24); // first staged argument is the result buffer
    }
    if (n->construction) {
        expr(n->construction);
        pair(0x49, 0x89);
        emit(0xc2); // mov r10, rax (base construction context)
    }
    // Once all arguments are ready the call's own cleanup covers them.
    rollback = before_args;
    if (n->right) {
        pair(0x4c, 0x8b);
        pair(0x9c, 0x24);
        word(8 * (slots + (alignment > 16 ? stack + 1 : 0)));
    }
    for (int i = 0; i < count; ++i) {
        if (i >= 4)
            emit(0x41);
        emit(0x58 + regs[i]);
        --depth;
    }
    if (vectors) {
        for (int i = 0; i < vectors; ++i) {
            pair(0xf3, 0x0f);
            pair(0x7e, 0x44 + 8 * i);
            pair(0x24, i * 8);
        }
        pair(0x48, 0x83);
        pair(0xc4, 8 * vectors);
        depth -= vectors;
    }
    if (n->symbol->variadic) pair(0xb0, vectors); // SysV vector argument count
    if (n->virtual_slot) {
        // This has already been evaluated exactly once. A hidden result
        // buffer shifts it from RDI to RSI without changing the slot.
        pair(0x4c, 0x8b);
        emit(n->symbol->indirect_return ? 0x1e : 0x1f); // mov r11, [this]
        pair(0x41, 0xff);
        emit(0x93);
        word(8 * (n->virtual_slot - 1)); // call [r11 + displacement]
    } else if (n->right) {
        pair(0x41, 0xff);
        emit(0xd3); // call r11
    } else {
        emit(0xe8);
        relocate(n->symbol, 4); // R_X86_64_PLT32
    }
    if (alignment > 16) {
        pair(0x48, 0x8b);
        pair(0xa4, 0x24); // mov rsp, [rsp+stack*8]
        word(8 * stack);
        depth += outer_depth;
        return;
    }
    if (n->right) ++pad;
    if (stack + pad) {
        pair(0x48, 0x81);
        emit(0xc4);
        word(8 * (stack + pad));
        depth -= stack + pad;
    }
}

void Generator::immediate(Type *type, int64_t value) {
    if (type->size == 8 && (uint64_t)value > UINT32_MAX) {
        pair(0x48, 0xb8);
        word((uint32_t)value);
        word((uint32_t)((uint64_t)value >> 32));
    } else {
        emit(0xb8);
        word((uint32_t)value);
    }
}

// va_list points at separate GP and SSE save areas. If either bank
// cannot fit the complete object, leave both offsets for later arguments.
void Generator::va_record(Node *n) {
    Type *type = n->type;
    int words = (register_bytes(type) + 7) / 8;
    int mask = vector_mask(type);
    int fp = (mask & 1) + ((mask >> 1) & 1);
    Label spill = {}, ready = {};
    expr(n->left);
    if (!words) {
        local_address(n->result_slot);
        return;
    }
    if (words <= 2) {
        if (words > fp) {
            pair(0x83, 0x38); // cmp dword [rax],last valid GP offset
            emit(48 - 8 * (words - fp));
            jump(&spill, 0x87); // ja
        }
        if (fp) {
            pair(0x81, 0x78);
            emit(4);
            word(176 - 16 * fp);
            jump(&spill, 0x87);
        }
        for (int i = 0; i < words; ++i) {
            bool vector = (mask & (1 << i)) != 0;
            pair(0x8b, 0x48);
            emit(vector ? 4 : 0); // mov ecx,[rax+offset]
            pair(0x83, 0x40);
            pair(vector ? 4 : 0, vector ? 16 : 8);
            pair(0x48, 0x03);
            pair(0x48, 16); // add rcx,[rax+16]
            pair(0x48, 0x8b);
            emit(0x09); // mov rcx,[rcx]
            pair(0x48, 0x89);
            emit(0x8d);
            word(8 * i - n->result_slot);
        }
        jump(&ready);
    }
    bind(&spill);
    pair(0x48, 0x8b);
    pair(0x70, 8); // mov rsi,[rax+8]
    // Skip any padding before this object in the overflow area.
    if (type->align > 128) {
        pair(0x48, 0x81);
        emit(0xc6); word(type->align - 1);
        pair(0x48, 0x81);
        emit(0xe6); word(-type->align);
    } else if (type->align > 8) {
        pair(0x48, 0x83);
        pair(0xc6, type->align - 1);
        pair(0x48, 0x83);
        pair(0xe6, -type->align);
    }
    pair(0x48, 0x8d);
    emit(0x8e);
    word(align_to(type->size, 8)); // lea rcx,[rsi+rounded size]
    pair(0x48, 0x89);
    pair(0x48, 8);
    pair(0x48, 0x8d);
    emit(0xbd);
    word(-n->result_slot); // lea rdi,[rbp-slot]
    emit(0xb9);
    word(type->size);
    pair(0xf3, 0xa4); // rep movsb
    bind(&ready);
    local_address(n->result_slot);
}

void Generator::finish_lists() {
    if (!lists) return;
    emit(0x50); // preserve scalar bits or the result address
    ++depth;
    while (lists && !failed) {
        Node *action = lists->action;
        lists = lists->previous;
        // An untaken conditional or short-circuit arm built no array.
        Label skip = {};
        pair(0x80, 0xbd); // cmp byte ptr [rbp-offset], 0
        word(-(list_base + action->value));
        emit(0);
        jump(&skip, 0x84);
        list_flag(action->value, false);
        statement(action);
        bind(&skip);
    }
    --depth;
    emit(0x58);
}

void Generator::expr(Node *n) {
    if (evaluating) {
        evaluate(n);
        return;
    }
    evaluating = true;
    evaluate(n);
    finish_lists();
    evaluating = false;
}

void Generator::evaluate(Node *n) {
    if (failed)
        return;
    switch (n->kind) {
    case SEQUENCE:
        statement(n->left);
        expr(n->right);
        cleanup_result(n->third);
        return;
    case EXCHANGE_POINTER:
        // The slot is an aligned global. On x86-64 its plain load is an
        // acquire load, and xchg with memory is an atomic read-modify-write.
        expr(n->right);
        pair(0x48, 0x89);
        emit(0xc1); // mov rcx,rax
        address(n->left); // RIP-relative lea, preserving rcx
        pair(0x48, 0x87);
        emit(0x08); // xchg [rax],rcx
        pair(0x48, 0x91); // return the old value in rax
        return;
    case VA_START:
        expr(n->left);
        pair(0xc7, 0x00);
        word(8 * n->symbol->registers);
        pair(0xc7, 0x40);
        emit(4);
        word(48 + 16 * n->symbol->vector_registers);
        if (incoming_frame) {
            pair(0x48, 0x8b);
            emit(0x8d); // mov rcx, [rbp - incoming_frame]
            word(-incoming_frame);
            pair(0x48, 0x81);
            emit(0xc1); // add rcx, displacement
        } else {
            pair(0x48, 0x8d);
            emit(0x8d); // lea rcx, [rbp + displacement]
        }
        word(16 + 8 * n->symbol->stack_words);
        pair(0x48, 0x89);
        pair(0x48, 8);
        pair(0x48, 0x8d);
        emit(0x8d);
        word(-n->value);
        pair(0x48, 0x89);
        pair(0x48, 16);
        return;
    case VA_ARG: {
        if (aggregate_abi(n->type)) { va_record(n); return; }
        // RAX points to the cursor. The two register banks have
        // independent offsets, but share a single stack overflow area.
        bool fp = floating(n->type);
        Label spill = {}, ready = {};
        expr(n->left);
        pair(0x8b, 0x48);
        emit(fp ? 4 : 0); // mov ecx,[rax+offset]
        pair(0x81, 0xf9);
        word(fp ? 176 : 48);
        jump(&spill, 0x83); // jae
        pair(0x83, 0x40);
        pair(fp ? 4 : 0, fp ? 16 : 8);
        pair(0x48, 0x03);
        pair(0x48, 16); // add rcx,[rax+16]
        jump(&ready);
        bind(&spill);
        pair(0x48, 0x8b);
        pair(0x48, 8); // mov rcx,[rax+8]
        pair(0x48, 0x83);
        pair(0x40, 8);
        emit(8); // add qword [rax+8],8
        bind(&ready);
        pair(0x48, 0x89);
        emit(0xc8); // mov rax,rcx
        load(n);
        return;
    }
    case METHOD_VALUE:
        if (n->left) expr(n->left); // preserve a nullptr_t operand's side effects
        if (n->symbol && !n->symbol->virtual_slot) {
            pair(0x48, 0x8d);
            emit(0x05);
            relocate(n->symbol, 2);
        } else {
            immediate(&long_type, n->symbol ? 1 + 8 * (n->symbol->virtual_slot - 1) : 0);
        }
        pair(0x48, 0x89);
        emit(0x85);
        word(-n->result_slot);
        pair(0x48, 0xc7);
        emit(0x85);
        word(8 - n->result_slot);
        word(0);
        local_address(n->result_slot);
        return;
    case METHOD_TARGET: {
        // Finish the receiver and the member pointer before evaluating
        // explicit arguments. Both indirect and direct targets use this slot.
        address(n->left);
        emit(0x50);
        ++depth;
        expr(n->right);
        emit(0x59);
        --depth;
        pair(0x48, 0x03);
        pair(0x48, 8); // add rcx,[rax+8] (signed this adjustment)
        pair(0x48, 0x89);
        emit(0x8d);
        word(-n->result_slot);
        pair(0x48, 0x8b);
        emit(0x00); // mov rax,[rax]
        Label direct = {};
        pair(0xa8, 1);
        jump(&direct, 0x84);
        pair(0x48, 0x8b);
        emit(0x09); // mov rcx,[rcx] (vptr)
        pair(0x48, 0x8b);
        pair(0x44, 0x01);
        emit(0xff); // mov rax,[rcx+rax-1]
        bind(&direct);
        return;
    }
    case NUM:
        immediate(n->type, n->value);
        return;
    case REINTERPRET: case CONVERT:
        expr(n->left);
        if (n->kind == CONVERT && method_pointer(n->type) && n->result_slot) {
            pair(0x48, 0x8b);
            emit(0x08); // mov rcx,[rax]
            pair(0x48, 0x89);
            emit(0x8d);
            word(-n->result_slot);
            pair(0x48, 0x8b);
            pair(0x40, 8);
            pair(0x48, 0x05);
            word(n->value);
            pair(0x48, 0x89);
            emit(0x85);
            word(8 - n->result_slot);
            local_address(n->result_slot);
            return;
        }
        if (n->kind == CONVERT && n->type->kind == MEMBER_POINTER && n->left->type->kind == NULLPTR_TYPE) {
            immediate(n->type, -1);
            return;
        }
        if (n->kind == CONVERT && n->type->kind == POINTER && (n->value || n->base_slot)) {
            // A null pointer stays null even when the subobject is displaced.
            test(n->type);
            Label done = {};
            jump(&done, 0x84);
            adjust_base(n->base_slot, n->value);
            bind(&done);
            return;
        }
        if (representation(n->type)->kind != BOOL_TYPE && (floating(n->type) || floating(n->left->type))) {
            real_convert(n->left->type, n->type);
            if (n->type->size >= 4) return;
        }
        if (representation(n->type)->kind == BOOL_TYPE) {
            test(n->left->type);
            boolean(0x95);
        } else if (n->type->size == 2) {
            pair(0x0f, representation(n->type)->kind == SHORT_TYPE ? 0xbf : 0xb7);
            emit(0xc0);
        } else if (n->type->size == 1) {
            pair(0x0f, representation(n->type)->kind == UCHAR_TYPE ? 0xb6 : 0xbe);
            emit(0xc0);
        } else if (n->type->size == 4) {
            pair(0x89, 0xc0);
        } else if (n->type->size == 8 && n->left->type->size < 8 &&
                   !pointer_like(n->left->type)) {
            if (representation(n->left->type)->kind == UINT_TYPE)
                pair(0x89, 0xc0);
            else
                pair(0x48, 0x98);
        }
        return;
    case TEMPORARY:
        statement(n->left);
        if (n->third) {
            ListCleanup *entry = (ListCleanup *)unit->persistent.alloc(sizeof(ListCleanup));
            if (!entry) {
                failed = true;
                return;
            }
            *entry = {n->third, lists};
            lists = entry;
            list_flag(n->third->value, true);
        }
        pair(0x48, 0x8d);
        emit(0x85);
        word(-n->value);
        return;
    case ADDR:
        address(n->left);
        return;
    case VAR: case DEREF: case MEMBER:
        if (n->kind == VAR && n->symbol && n->symbol->is_static && n->constant_value && !n->type->is_volatile) {
            immediate(n->type, *n->constant_value);
            return;
        }
        address(n);
        load(n);
        if (n->kind == MEMBER && !aggregate_abi(n->type) && n->type->kind != ARRAY) {
            Node *base = n->left;
            while (base->kind == MEMBER) base = base->left;
            if (base->kind == SEQUENCE && base->result_slot) cleanup_result(base->third);
        }
        return;
    case RAISE:
        if (n->right) {
            expr(n->right); // reserve the exception object
            guarded_init(n->third, n->fourth);
        }
        expr(n->left);
        pair(0x49, 0x89);
        emit(0xc3); // mov r11, rax
        transfer(n, 0);
        return;
    case CALL:
        call(n);
        if (!n->symbol->nonthrowing) {
            exception_word(false);
            pair(0x4d, 0x85);
            emit(0xdb); // test r11, r11 without disturbing the result
            transfer(n, 0x85);
        }
        if (floating(n->type)) xmm(n->type, true);
        if (aggregate_abi(n->type)) {
            if (!n->symbol->indirect_return) {
                // Return banks advance independently (RAX/RDX, XMM0/XMM1).
                int mask = vector_mask(n->type);
                int gp = 0, fp = 0;
                for (int i = 0; i < register_bytes(n->type); i += 8) {
                    if (mask & 1) {
                        pair(0x66, 0x0f);
                        pair(0xd6, 0x85 + 8 * fp++);
                    } else {
                        pair(0x48, 0x89);
                        emit(gp++ ? 0x95 : 0x85);
                    }
                    word(i - n->result_slot);
                    mask >>= 1;
                }
            }
            local_address(n->result_slot);
        } else if (n->type->size == 2) {
            pair(0x0f, representation(n->type)->kind == SHORT_TYPE ? 0xbf : 0xb7);
            emit(0xc0);
        } else if (n->type->size == 1) {
            pair(0x0f, representation(n->type)->kind == CHAR_TYPE || representation(n->type)->kind == SCHAR_TYPE ? 0xbe : 0xb6);
            emit(0xc0);
        }
        cleanup_result(n->third);
        return;
    case ASSIGN: case COMPOUND:
        expr(n->right);
        emit(0x50);
        ++depth;
        address(n->left);
        --depth;
        emit(0x59); // pop rcx
        if (aggregate_abi(n->type) || n->type->kind == ARRAY) {
            pair(0x48, 0x89);
            emit(0xc7); // mov rdi, rax
            pair(0x48, 0x89);
            emit(0xce); // mov rsi, rcx
            emit(0xb9);
            word(n->type->size);
            pair(0xf3, 0xa4); // rep movsb
            return;
        }
        if (n->kind == ASSIGN) {
            pair(0x48, 0x91); // xchg rax, rcx
        } else {
            emit(0x50); // evaluate lvalue only once
            load(n->left);
            Type *common = n->calculation_type;
            if (common && floating(common)) {
                real_convert(n->type, common);
                calculate((Kind)n->value, common, common);
                real_convert(common, n->type);
            } else if (common && !pointer_like(common)) {
                // The address is already saved. Promote the loaded value in
                // place so a side-effecting left operand is evaluated once.
                if (common->size == 8 && n->type->size < 8 && !unsigned_integer(n->type))
                    pair(0x48, 0x98); // cdqe
                calculate((Kind)n->value, common, common);
                if (n->type->kind == BOOL_TYPE && common->size == 8) {
                    test(common);
                    boolean(0x95);
                }
            } else calculate((Kind)n->value, n->type, n->right->type);
            emit(0x59);
        }
        store(n->left);
        return;
    case PREINC: case POSTINC:
        address(n->left);
        emit(0x50);
        load(n->left);
        if (n->kind == POSTINC) {
            pair(0x48, 0x89);
            emit(0xc2); // save old value in rdx
        }
        if (floating(n->type)) {
            if (n->type->size == 8) {
                pair(0x48, 0xb9);
                word(0);
                word(0x3ff00000);
            } else {
                emit(0xb9);
                word(0x3f800000);
            }
            calculate(n->value > 0 ? ADD : SUB, n->type, n->type);
        } else {
            if (n->type->size == 8) emit(0x48);
            emit(0x05);
            word(n->value * (n->type->kind == POINTER ? n->type->base->size : 1));
        }
        emit(0x59);
        store(n->left);
        if (n->kind == POSTINC) {
            pair(0x48, 0x89);
            emit(0xd0);
        }
        return;
    case NEG: case INV: case NOT:
        expr(n->left);
        if (n->kind == NOT) {
            test(n->left->type);
            boolean(0x94);
        } else if (floating(n->type)) {
            if (n->type->size == 8) emit(0x48);
            pair(0x0f, 0xba);
            pair(0xf8, n->type->size * 8 - 1);
        } else {
            if (n->type->size == 8)
                emit(0x48);
            pair(0xf7, n->kind == NEG ? 0xd8 : 0xd0);
        }
        return;
    case LAND: case LOR: {
        Label end = {};
        expr(n->left);
        test(n->left->type);
        jump(&end, n->kind == LAND ? 0x84 : 0x85);
        expr(n->right);
        test(n->right->type);
        bind(&end);
        boolean(0x95);
        return;
    }
    case CHOOSE: {
        Label no = {}, end = {};
        expr(n->left);
        test(n->left->type);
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
    if ((n->kind == EQ || n->kind == NE) && method_pointer(n->left->type)) {
        // Snapshot both words before evaluating the other operand. A null
        // member pointer's adjustment word has no specified value.
        expr(n->left);
        pair(0xff, 0x70);
        emit(8);
        pair(0xff, 0x30);
        depth += 2;
        expr(n->right);
        emit(0x59);
        emit(0x5a);
        depth -= 2;
        Label done = {};
        pair(0x48, 0x3b);
        emit(0x08); // cmp rcx,[rax]
        jump(&done, 0x85);
        pair(0x48, 0x85);
        emit(0xc9);
        jump(&done, 0x84);
        pair(0x48, 0x3b);
        pair(0x50, 8); // cmp rdx,[rax+8]
        bind(&done);
        boolean(n->kind == EQ ? 0x94 : 0x95);
        return;
    }
    expr(n->left);
    emit(0x50); // save lhs
    ++depth;
    expr(n->right);
    --depth;
    pair(0x48, 0x89);
    emit(0xc1); // mov rcx, rax
    emit(0x58);
    calculate(n->kind, n->left->type, n->right->type);
}

void Generator::calculate(Kind kind, Type *left, Type *right) {
    if (floating(left)) {
        xmm(left, false);
        xmm(right, false, 1);
        if (kind >= LT && kind <= NE) {
            if (left->size == 8) emit(0x66);
            pair(0x0f, 0x2e); // UCOMISS/UCOMISD, unordered sets ZF, PF and CF
            emit(kind == LT || kind == LE ? 0xc8 : 0xc1);
            if (kind == EQ || kind == NE) {
                pair(0x0f, kind == EQ ? 0x9b : 0x9a);
                emit(0xc2);
                boolean(kind == EQ ? 0x94 : 0x95);
                pair(kind == EQ ? 0x20 : 0x08, 0xd0);
            } else boolean(kind == LT || kind == GT ? 0x97 : 0x93);
        } else {
            real_op(left, kind == ADD ? 0x58 : kind == SUB ? 0x5c : kind == MUL ? 0x59 : 0x5e, 0xc1);
            xmm(left, true);
        }
        return;
    }
    if (kind == ADD && !pointer_like(left) && pointer_like(right)) {
        pair(0x48, 0x91); // scale the index after both expressions have run
        Type *index = left;
        left = right;
        right = index;
    }
    if (pointer_like(left) && (kind == ADD || kind == SUB)) {
        if (pointer_like(right)) {
            pair(0x48, 0x29);
            emit(0xc8); // sub rax, rcx
            pair(0x48, 0x99); // cqo
            emit(0xb9);
            word(left->base->size);
            pair(0x48, 0xf7);
            emit(0xf9); // idiv rcx
        } else {
            if (right->size < 8 && right->kind != UINT_TYPE) {
                pair(0x48, 0x63);
                emit(0xc9); // sign extend index
            }
            pair(0x48, 0x69);
            emit(0xc9);
            word(left->base->size);
            pair(0x48, kind == ADD ? 0x01 : 0x29);
            emit(0xc8);
        }
        return;
    }
    bool wide = left->size == 8 || right->size == 8 ||
                pointer_like(left) || pointer_like(right);
    bool unsign = unsigned_integer(left) || unsigned_integer(right) ||
                  pointer_like(left) || pointer_like(right);
    if (kind == SHL || kind == SHR) {
        wide = left->size == 8;
        unsign = unsigned_integer(left);
    }
    if (wide && kind != DIVIDE && kind != MOD)
        emit(0x48);
    switch (kind) {
    case ADD: pair(0x01, 0xc8); break;
    case SUB: pair(0x29, 0xc8); break;
    case MUL: pair(0x0f, 0xaf); emit(0xc1); break;
    case DIVIDE: case MOD:
        if (unsign) {
            pair(0x31, 0xd2);
        } else {
            if (wide)
                emit(0x48);
            emit(0x99);
        }
        if (wide)
            emit(0x48);
        pair(0xf7, unsign ? 0xf1 : 0xf9);
        if (kind == MOD) {
            if (wide)
                emit(0x48);
            pair(0x89, 0xd0);
        }
        break;
    case BAND: pair(0x21, 0xc8); break;
    case BXOR: pair(0x31, 0xc8); break;
    case BOR: pair(0x09, 0xc8); break;
    case SHL: pair(0xd3, 0xe0); break;
    case SHR: pair(0xd3, unsign ? 0xe8 : 0xf8); break;
    case LT: case LE: case GT: case GE: case EQ: case NE: {
        pair(0x39, 0xc8);
        boolean(unsign ? ptr_cc[kind - LT] : cc[kind - LT]);
        break;
    }
    default: failed = true;
    }
}

void Generator::statement(Node *n) {
    if (!n || failed)
        return;
    switch (n->kind) {
    case ROLLBACK_SCOPE:
        guarded_init(n->left, n->right);
        break;
    case PROTECTED_BLOCK: {
        ProtectedScope inner = {n, protection};
        protection = &inner;
        statement(n->left);
        if (n->value) completed = nullptr; // constructor handler sees a destroyed object
        protection = inner.outer;
        Label done = {};
        jump(&done);
        bind(&n->target);
        bool fallback = false;
        for (Node *entry = n->right; entry; entry = entry->next) {
            Label next = {};
            if (entry->left) {
                expr(entry->left);
                test(entry->left->type);
                jump(&next, 0x84);
            } else fallback = true;
            if (entry->third) {
                // A throwing copy into a catch parameter calls terminate.
                bool prior = unwinding;
                unwinding = true;
                statement(entry->third);
                unwinding = prior;
            }
            statement(entry->right);
            jump(&done);
            bind(&next);
        }
        if (!fallback) {
            pair(0x4c, 0x8b);
            emit(0x9d);
            word(-n->result_slot);
            transfer(n, 0);
        }
        bind(&done);
        break;
    }
    case INITIALIZE_INTO: {
        // A deferred landing can still need this binding after the local
        // initialization subtree has finished emitting instructions.
        Placement *target = (Placement *)unit->persistent.alloc(sizeof(Placement));
        if (!target) {
            failed = true;
            return;
        }
        *target = {n->right, n->result_slot, placement};
        placement = target;
        statement(n->left);
        placement = target->previous;
        break;
    }
    case BLOCK: {
        ProtectedScope *saved = protection;
        for (Node *s = n->left; s && s != n->right; s = s->next) {
            // A jump's cleanup list can cross several try boundaries.
            // The first cleanup already active on entry belongs outside
            // that try, even if multiple regions share the same boundary.
            while (protection && s == protection->region->unwind)
                protection = protection->outer;
            statement(s);
            if (s->unwind && (s->kind == EXPR || s->kind == BLOCK || s->kind == IF ||
                              s->kind == INITIALIZE_INTO || s->kind == ROLLBACK_SCOPE))
                completed = s->unwind;
        }
        protection = saved;
        break;
    }
    case RETURN: {
        statement(n->third);
        evaluating = true;
        evaluate(n->left);
        Type *result = n->left->type;
        bool small = aggregate_abi(result) && !indirect_result(result);
        if (aggregate_abi(result)) {
            // Copy before running cleanups. Never read past a short record,
            // even if the source ends at a page boundary.
            pair(0x48, 0x89);
            emit(0xc6); // mov rsi, rax
            if (small) {
                pair(0x6a, 0);
                pair(0x6a, 0);
                depth += 2;
                pair(0x48, 0x89);
                emit(0xe7); // mov rdi, rsp
            } else {
                pair(0x48, 0x8b);
                emit(0xbd);
                word(-result_pointer);
                pair(0x48, 0x89);
                emit(0xf8); // return the incoming buffer address in rax
            }
            emit(0xb9);
            word(result->size);
            pair(0xf3, 0xa4);
        }
        finish_lists();
        evaluating = false;
        cleanup_result(n->right);
        if (small) {
            emit(0x58); // pop rax
            emit(0x5a); // pop rdx
            depth -= 2;
            int mask = vector_mask(result);
            if (mask & 1) xmm(&double_type, false);
            if (mask & 2) {
                pair(0x66, 0x48);
                pair(0x0f, 0x6e);
                emit(mask == 3 ? 0xca : 0xc2); // movq xmm1 or xmm0, rdx
            } else if (mask == 1 && register_bytes(result) > 8) {
                pair(0x48, 0x89);
                emit(0xd0); // second eightbyte is the first integer
            }
        }
        if (floating(result)) xmm(result, false);
        finish_frame();
        break;
    }
    case ZERO_FILL: {
        address(n->left);
        pair(0x48, 0x89);
        emit(0xc7); // mov rdi, rax
        emit(0xb9);
        Type *zero_type = n->left->type;
        word(n->left->base_subobject && zero_type->info && zero_type->info->virtuals
             ? zero_type->info->nonvirtual_size : zero_type->size);
        pair(0x31, 0xc0);
        pair(0xf3, 0xaa); // rep stosb
        break;
    }
    case EXPR:
        expr(n->left);
        break;
    case REGISTER_STATIC: {
        // The initializer owns the record exclusively until publication.
        // A concurrent push can only change its predecessor.
        pair(0x48, 0x8d);
        emit(0x0d); // lea rcx,[rip+record]
        relocate(n->symbol, 2);
        load_exit_top();
        Label retry = {};
        bind(&retry);
        pair(0x48, 0x89);
        emit(0x01); // mov [rcx],rax
        replace_exit_top(&retry);
        break;
    }
    case DRAIN_STATICS: {
        // Stop at the next global. Pop before the call so a destructor
        // can itself initialize another function-local static.
        Label retry = {}, done = {};
        bind(&retry);
        load_exit_top();
        pair(0x48, 0x85);
        emit(0xc0);
        jump(&done, 0x84);
        pair(0x48, 0x8b);
        pair(0x50, 8); // mov rdx,[rax+8]
        pair(0x48, 0x85);
        emit(0xd2);
        jump(&done, 0x84);
        pair(0x48, 0x8b);
        emit(0x08); // mov rcx,[rax]
        replace_exit_top(&retry);
        pair(0xff, 0xd2); // call rdx (nonthrowing complete-object cleanup)
        jump(&retry);
        bind(&done);
        break;
    }
    case FINISH_STATIC: {
        // This fini slot owns exactly one boundary. If another callback
        // was published, drain it before removing the boundary.
        Label retry = {}, mismatch = {}, done = {};
        bind(&retry);
        emit(0xe8);
        relocate(unit->exit_drain, 4);
        pair(0x48, 0x8d);
        emit(0x05); // lea rax,[rip+marker]
        relocate(n->symbol, 2);
        pair(0x48, 0x8b);
        emit(0x08); // mov rcx,[rax]
        replace_exit_top(&mismatch);
        statement(n->left);
        jump(&done);
        bind(&mismatch);
        // Hosted exit during startup can visit fini slots whose objects
        // were never constructed. Neither an empty stack nor an earlier
        // global marker belongs to this object.
        pair(0x48, 0x85);
        emit(0xc0);
        jump(&done, 0x84);
        pair(0x48, 0x83);
        pair(0x78, 8);
        emit(0); // cmp qword [rax+8],0
        jump(&retry, 0x85);
        bind(&done);
        break;
    }
    case STATIC_INIT: {
        // x86 TSO gives the aligned ready load/store acquire/release
        // ordering. Only the thread changing 0 to 2 runs the initializer.
        Label done = {}, initialize = {}, retry = {};
        address(n->left);
        pair(0x48, 0x89);
        emit(0xc1); // mov rcx, rax
        bind(&retry);
        pair(0x83, 0x39);
        emit(1); // cmp dword [rcx], 1
        jump(&done, 0x84);
        pair(0x31, 0xc0); // xor eax, eax
        emit(0xba);
        word(2);
        pair(0xf0, 0x0f);
        pair(0xb1, 0x11); // lock cmpxchg [rcx], edx
        jump(&initialize, 0x84);
        pair(0xf3, 0x90); // pause
        jump(&retry);
        bind(&initialize);
        Node *outer = guard;
        guard = n->left;
        statement(n->right);
        guard = outer;
        address(n->left);
        pair(0xc7, 0x00);
        word(1); // mov dword [rax], 1
        bind(&done);
        break;
    }
    case IF: {
        Label no = {}, end = {};
        expr(n->left);
        test(n->left->type);
        jump(&no, 0x84);
        statement(n->right);
        if (n->third)
            jump(&end);
        bind(&no);
        statement(n->third);
        bind(&end);
        break;
    }
    case SWITCH: {
        Loop inner = {{}, {}, loop, true};
        loop = &inner;
        expr(n->left);
        Label *fallback = &inner.stop;
        for (Node *entry = n->right; entry; entry = entry->third) {
            if (entry->kind == DEFAULT_LABEL) {
                fallback = &entry->target;
            } else {
                if (n->left->type->size == 8) {
                    pair(0x48, 0xb9); // movabs rcx, imm64
                    word((uint32_t)entry->value);
                    word((uint32_t)((uint64_t)entry->value >> 32));
                    pair(0x48, 0x39);
                    emit(0xc8); // cmp rax, rcx
                } else {
                    emit(0x3d); // cmp eax, imm32
                    word(entry->value);
                }
                jump(&entry->target, 0x84);
            }
        }
        jump(fallback);
        statement(n->third);
        bind(&inner.stop);
        loop = inner.outer;
        break;
    }
    case GOTO_STMT:
        statement(n->left);
        jump(&n->right->target);
        break;
    case CASE_LABEL: case DEFAULT_LABEL: case NAMED_LABEL:
        bind(&n->target);
        statement(n->left);
        break;
    case LOOP: {
        Loop inner = {{}, {}, loop, false};
        loop = &inner;
        statement(n->left);
        size_t start = text->size;
        if (n->right && !n->value) {
            expr(n->right);
            test(n->right->type);
            jump(&inner.stop, 0x84);
        }
        statement(n->fourth);
        bind(&inner.step);
        if (n->value) {
            expr(n->right);
            test(n->right->type);
            jump(&inner.stop, 0x84);
        }
        if (n->third)
            expr(n->third);
        emit(0xe9);
        word((uint32_t)(start - text->size - 4));
        bind(&inner.stop);
        loop = inner.outer;
        break;
    }
    case BREAK: statement(n->left); jump(&loop->stop); break;
    case CONTINUE: {
        Loop *dest = loop;
        while (dest->selection)
            dest = dest->outer;
        statement(n->left);
        jump(&dest->step);
        break;
    }
    default: failed = true;
    }
}

// A receiver-only thunk can tail jump. Covariant returns require a real
// call with the same stack arguments and an adjustment to a non-null RAX.
// Each push moves the next source word to the same displacement from RSP.
static void virtual_thunk(Generator *g, Node *entry) {
    Symbol *target = entry->symbol;
    if (entry->value) {
        g->pair(0x48, 0x81);
        g->emit(target->indirect_return ? 0xc6 : 0xc7); // add rsi/rdi, imm32
        g->word((uint32_t)entry->value);
    }
    if (!entry->left->value && !entry->left->base_slot) {
        g->emit(0xe9);
        g->relocate(target, 4);
        return;
    }
    int words = target->stack_words;
    // Entry rsp + 8 already has the alignment required by the override.
    // Include the thunk's own return address before rounding the area.
    int bytes = align_to(8 * (words + 1), argument_alignment(target)) - 8;
    int pad = bytes - 8 * words;
    if (pad == 8) g->emit(0x50);
    else if (pad) {
        g->pair(0x48, 0x81);
        g->emit(0xec);
        g->word(pad);
    }
    if (words) {
        g->pair(0x41, 0xbb); // mov r11d, words
        g->word(words);
        Label copy = {};
        g->bind(&copy);
        g->pair(0xff, 0xb4);
        g->emit(0x24);
        g->word(bytes); // push [rsp + bytes]
        g->pair(0x41, 0xff);
        g->emit(0xcb); // dec r11d
        g->jump(&copy, 0x85);
    }
    g->emit(0xe8);
    g->relocate(target, 4);
    g->pair(0x48, 0x81);
    g->emit(0xc4);
    g->word(bytes);
    Label done = {};
    if (!target->nonthrowing) {
        g->exception_word(false);
        g->pair(0x4d, 0x85);
        g->emit(0xdb); // exceptional returns carry no pointer to adjust
        g->jump(&done, 0x85);
    }
    g->pair(0x48, 0x85);
    g->emit(0xc0); // test rax, rax
    g->jump(&done, 0x84);
    g->adjust_base(entry->left->base_slot, entry->left->value);
    g->bind(&done);
    g->emit(0xc3);
}

bool x86_64_generate(Unit *unit, const Function *fn) {
    Generator g = {};
    g.unit = unit;
    g.text = &unit->text;
    Symbol *symbol = fn->symbol;
    symbol->offset = unit->text.size;
    if (symbol->context_slot) {
        // Complete entry loads its own table. The base entry skips these
        // eight bytes, preserving the context supplied by the caller.
        g.pair(0x4c, 0x8d);
        g.emit(0x15); // lea r10, [rip+context]
        g.relocate(symbol->owner->info->table, 2);
        g.emit(0x90);
    }
    Node *first = fn->body->left;
    if (first && first->kind == VIRTUAL_THUNK) {
        virtual_thunk(&g, first);
    } else if (first && !first->next && first->kind == RETURN && !first->right && first->left->kind == NUM) {
        g.expr(first->left);
        if (floating(symbol->type)) g.xmm(symbol->type, false);
        g.emit(0xc3);
    } else {
        g.emit(0x55);
        int frame = fn->frame;
        int alignment = argument_alignment(symbol);
        if (fn->stack_alignment > alignment) alignment = fn->stack_alignment;
        if (alignment > 16) {
            // Keep the pre-alignment frame for incoming stack arguments,
            // va_start and leave. No calls intervene before parameter spills.
            g.pair(0x49, 0x89);
            g.emit(0xe3); // mov r11, rsp
            g.pair(0x48, 0x81);
            g.emit(0xe4); // and rsp, -alignment
            g.word(-alignment);
            frame = align_to(frame, 8) + 8;
            g.incoming_frame = frame;
        }
        g.pair(0x48, 0x89);
        g.emit(0xe5); // mov rbp, rsp
        if (symbol->indirect_return) {
            frame = align_to(frame, 8) + 8;
            g.result_pointer = frame;
        }
        frame = align_to(frame, 8) + 8;
        g.exception_slot = frame;
        g.list_base = frame;
        frame += fn->list_flags;
        g.frame_bytes = align_to(frame, 16);
        if (frame) {
            g.pair(0x48, 0x81);
            g.emit(0xec);
            g.word((frame + 15) & ~15);
        }
        if (symbol->context_slot) {
            g.pair(0x4c, 0x89);
            g.emit(0x95);
            g.word(-symbol->context_slot); // mov [rbp-slot], r10
        }
        if (g.incoming_frame) {
            g.pair(0x4c, 0x89);
            g.emit(0x9d); // mov [rbp - incoming_frame], r11
            g.word(-g.incoming_frame);
        }
        if (g.result_pointer) {
            g.pair(0x48, 0x89);
            g.emit(0xbd);
            g.word(-g.result_pointer); // spill rdi beyond source locals
        }
        if (fn->save_area) {
            for (int i = 0; i < 6; ++i) {
                g.emit(i < 4 ? 0x48 : 0x4c);
                g.pair(0x89, 0x85 + regs[i] * 8);
                g.word(-fn->save_area + 8 * i);
            }
            for (int i = 0; i < 8; ++i) {
                g.pair(0x0f, 0x11);
                g.emit(0x85 + 8 * i);
                g.word(-fn->save_area + 48 + 16 * i);
            }
        }
        int offset = 0;
        for (Parameter *param = symbol->params; param; param = param->next) {
            Type *type = param->abi_pointer ? param->abi_pointer : param->type;
            bool record = aggregate_abi(type);
            int words = (type->size + 7) / 8;
            if (record)
                offset = align_to(offset, type->align > 8 ? type->align : 8) + 8 * words;
            else
                offset = align_to(offset + type->size, type->align);
            if (record && param->abi_slot < 6) words = (register_bytes(type) + 7) / 8;
            if (record && param->abi_slot >= 6 && type->align > 16) {
                // A page-aligned record can have hundreds of words.
                // r11 holds the incoming frame and r10 is free after the
                // context spill. Keep all later GP and SSE arguments live.
                g.pair(0x41, 0xba); // mov r10d, words
                g.word(words);
                Label copy = {};
                g.bind(&copy);
                g.pair(0x41, 0xff);
                g.emit(0xca); // dec r10d
                g.pair(0x4b, 0x8b);
                g.pair(0x84, 0xd3); // mov rax, [r11+r10*8+disp32]
                g.word(16 + 8 * (param->abi_slot - 6));
                g.pair(0x4a, 0x89);
                g.pair(0x84, 0xd5); // mov [rbp+r10*8-offset], rax
                g.word(-offset);
                g.jump(&copy, 0x85); // mov preserves the counter's ZF
                continue;
            }
            for (int part = 0; part < words; ++part) {
                int slot = part && param->abi_slot < 6 ? param->abi_tail : param->abi_slot + part;
                unsigned reg = 0;
                if (slot < 0) {
                    g.pair(record || type->size == 8 ? 0xf2 : 0xf3, 0x0f);
                    g.pair(0x11, 0x85 + 8 * (-slot - 1));
                    g.word(-offset + 8 * part);
                    continue;
                }
                if (slot >= 6) {
                    if (g.incoming_frame)
                        g.emit(record || type->size == 8 ? 0x49 : 0x41);
                    else if (record || type->size == 8)
                        g.emit(0x48);
                    g.pair(0x8b, g.incoming_frame ? 0x83 : 0x85); // r11 or rbp
                    g.word(16 + 8 * (slot - 6));
                } else {
                    reg = regs[slot];
                }
                unsigned rex = 0x40;
                if (record || type->size == 8)
                    rex |= 8;
                if (slot >= 4 && slot < 6)
                    rex |= 4;
                if (!record && type->size == 2)
                    g.emit(0x66);
                if (rex != 0x40 || (type->size == 1 && reg >= 4))
                    g.emit(rex);
                g.pair(!record && type->size == 1 ? 0x88 : 0x89, 0x85 + reg * 8);
                g.word(-offset + 8 * part);
            }
        }
        for (int i = 1; i <= fn->list_flags; ++i) g.list_flag(i, false);
        g.statement(fn->body);
        g.pair(0x31, 0xc0); // implicit return 0 for main
        g.finish_frame();
        g.emit_landings(symbol);
    }
    // The low address bit tags virtual member pointers. Keep every
    // function boundary even, including after whole-function layout passes.
    if (unit->text.size & 1) g.emit(0x90);
    symbol->size = unit->text.size - symbol->offset;
    return !g.failed && g.depth == 0;
}
