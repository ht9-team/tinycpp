#include "tcpp.h"
#include <string.h>

struct Item {
    Token token;
    Item *next;
    bool spaced;
};

struct Macro {
    Token name;
    Item *params, *body;
    bool function, active, variadic;
    Macro *next;
};

struct SavedMacro {
    Token name;
    Macro *definition;
    SavedMacro *next;
};

struct Guard {
    bool parent, selected, seen_else;
};

struct Once {
    const char *path;
    Once *next;
};

static bool match(const Item *i, const char *text) {
    if (!i) return false;
    if (*text == '#' && i->token.text[0] == '%')
        text = text[1] ? "%:%:" : "%:";
    return i->token.length == strlen(text) && !memcmp(i->token.text, text, i->token.length);
}

static bool equal(Token a, Token b) {
    return a.length == b.length && !memcmp(a.text, b.text, a.length);
}

static bool word(const Item *i) {
    return i && i->token.kind == TK_WORD;
}

static bool append(ObjectImage *out, const char *p, size_t n) {
    size_t pos = out->size;
    if (n > 64 * 1024 * 1024 - pos || !out->resize(pos + n))
        return false;
    if (n)
        memcpy(out->data + pos, p, n);
    return true;
}

// Arguments remain borrowed token ranges, never splice a macro's definition.
struct Argument {
    Token name;
    Item *first, *end;
    Argument *next;
};

struct Preprocessor {
    TCPPState *state;
    Unit *unit;
    Arena arena;
    Macro *macros;
    SavedMacro *saved_macros;
    Once *once;
    const char *path;
    Location at;
    size_t budget;
    bool macros_only;

    bool error(const char *message) {
        if (!state->error.message) {
            state->error = {at, message};
            if (path) {
                size_t n = strlen(path);
                if (n >= sizeof(state->error_file))
                    n = sizeof(state->error_file) - 1;
                memcpy(state->error_file, path, n);
                state->error_file[n] = 0;
            }
        }
        return false;
    }

    Item *copy(Token tok) {
        if (!budget) {
            error("preprocessor token limit exceeded");
            return nullptr;
        }
        --budget;
        Item *item = (Item *)arena.alloc(sizeof(Item));
        if (!item) {
            error("out of memory");
            return nullptr;
        }
        item->token = tok;
        return item;
    }

    Macro *find(Token name) {
        for (Macro *m = macros; m; m = m->next)
            if (equal(name, m->name))
                return m;
        return nullptr;
    }

    void remove(Token name) {
        Macro **ptr = &macros;
        while (*ptr) {
            if (equal(name, (*ptr)->name)) {
                *ptr = (*ptr)->next;
                return;
            }
            ptr = &(*ptr)->next;
        }
    }

    bool macro_stack(Item *arg);
    bool define(Item *i, bool command_line);
    bool expand(Item *i, ObjectImage *out, int depth, bool condition, Item ***tokens = nullptr);
    Item *stringify(Argument *arg);
    bool paste(Item *left, Item *right);
    bool substitute(Macro *m, Argument *args, int depth, Item **replacement);
    bool include(Item *i, ObjectImage *out, int depth, bool *present = nullptr);
    bool file(IncludeFile input, ObjectImage *out, int depth, bool command_line = false);
};

bool Preprocessor::macro_stack(Item *arg) {
    if (!match(arg->next, "(")) return error("expected '(' after macro pragma");
    Item *item = arg->next->next;
    if (!item || item->token.kind != TK_QUOTED || item->token.text[0] != '"' ||
        !match(item->next, ")") || item->next->next)
        return error("expected quoted macro name");
    Lexer input = {{item->token.text + 1, item->token.length - 2}, 0, at};
    Token name;
    if (!next_pp_token(&input, &name, &state->error) || name.kind != TK_WORD ||
        name.length != input.source.size) return error("invalid macro name");
    if (match(arg, "push_macro")) {
        SavedMacro *s = (SavedMacro *)arena.alloc(sizeof(SavedMacro));
        if (!s) return error("out of memory");
        *s = {name, find(name), saved_macros};
        saved_macros = s;
    } else {
        SavedMacro **link = &saved_macros;
        while (*link && !equal((*link)->name, name))
            link = &(*link)->next;
        if (!*link) return true;
        Macro *m = (*link)->definition;
        *link = (*link)->next;
        remove(name);
        if (m) {
            m->next = macros;
            macros = m;
        }
    }
    return true;
}

bool Preprocessor::define(Item *i, bool command_line) {
    if (!word(i))
        return error("expected macro name");
    Macro *m = (Macro *)arena.alloc(sizeof(Macro));
    if (!m)
        return error("out of memory");
    m->name = i->token;
    i = i->next;
    if (command_line) {
        if (!i)
            i = copy({TK_DECIMAL, at, "1", 1});
        else if (match(i, "="))
            i = i->next;
        else
            return error("expected -DNAME or -DNAME=VALUE");
    } else if (match(i, "(") && i->token.text == m->name.text + m->name.length) {
        m->function = true;
        i = i->next;
        Item **tail = &m->params;
        if (!match(i, ")")) {
            for (;;) {
                if (match(i, "...")) {
                    *tail = copy({TK_WORD, i->token.at, "__VA_ARGS__", 11});
                    if (!*tail) return false;
                    m->variadic = true;
                    i = i->next;
                    break;
                }
                if (!word(i) || match(i, "__VA_ARGS__"))
                    return error("expected macro parameter");
                for (Item *param = m->params; param; param = param->next)
                    if (equal(i->token, param->token))
                        return error("duplicate macro parameter");
                *tail = copy(i->token);
                if (!*tail)
                    return false;
                tail = &(*tail)->next;
                i = i->next;
                if (!match(i, ","))
                    break;
                i = i->next;
            }
        }
        if (!match(i, ")"))
            return error("expected ')' after macro parameters");
        i = i->next;
    }
    for (Item *b = i; b; b = b->next) {
        if (match(b, "##") && (b == i || !b->next || match(b->next, "##")))
            return error("misplaced token paste");
        if (m->function && match(b, "#")) {
            Item *param = m->params;
            while (param && b->next && !equal(param->token, b->next->token))
                param = param->next;
            if (!param || !b->next) return error("expected macro parameter after '#'");
        }
        if (match(b, "__VA_ARGS__") && !m->variadic)
            return error("variadic placeholder outside variadic macro");
    }
    m->body = i;
    remove(m->name);
    m->next = macros;
    macros = m;
    return !state->error.message;
}

Item *Preprocessor::stringify(Argument *arg) {
    size_t capacity = 2;
    for (Item *t = arg->first; t != arg->end; t = t->next) {
        if (capacity > 67108863 || t->token.length > (67108863 - capacity) / 2) {
            error("stringified macro argument too large");
            return nullptr;
        }
        capacity += 2 * t->token.length + 1;
    }
    char *text = (char *)arena.alloc(capacity);
    if (!text) {
        error("out of memory");
        return nullptr;
    }
    size_t length = 0;
    text[length++] = '"';
    for (Item *t = arg->first; t != arg->end; t = t->next) {
        Token tok = t->token;
        if (t != arg->first && t->spaced) text[length++] = ' ';
        for (size_t j = 0; j < tok.length; ++j) {
            char c = tok.text[j];
            if (tok.kind == TK_QUOTED && (c == '\r' || c == '\n')) {
                if (c == '\r' && j + 1 < tok.length && tok.text[j + 1] == '\n') ++j;
                text[length++] = 92;
                c = 'n';
            } else if (tok.kind == TK_QUOTED && (c == '"' || c == 92)) text[length++] = 92;
            text[length++] = c;
        }
    }
    text[length++] = '"';
    return copy({TK_QUOTED, at, text, length});
}

bool Preprocessor::paste(Item *left, Item *right) {
    size_t len = left->token.length + right->token.length;
    if (len > 67108864) return error("pasted token too large");
    char *text = (char *)arena.alloc(len);
    if (!text) return error("out of memory");
    memcpy(text, left->token.text, left->token.length);
    memcpy(text + left->token.length, right->token.text, right->token.length);
    Lexer joined = {{text, len}, 0, at};
    Token tok;
    Diagnostic diag = {};
    if (!next_pp_token(&joined, &tok, &diag) || tok.kind == TK_END || tok.length != len)
        return error("paste does not form a single token");
    left->token = tok;
    return true;
}

bool Preprocessor::substitute(Macro *m, Argument *args, int depth, Item **replacement) {
    Item **tail = replacement;
    Item *last = nullptr;
    bool join = false;
    for (Item *b = m->body; b; b = b->next) {
        if (match(b, "##")) {
            join = true;
            continue;
        }
        bool quote = m->function && match(b, "#");
        if (quote) b = b->next;
        Argument *arg = args;
        while (arg && !equal(arg->name, b->token)) arg = arg->next;
        Item *part = nullptr;
        if (quote) {
            if (!arg || !(part = stringify(arg))) return false;
        } else if (arg) {
            Item *raw = nullptr;
            Item **end = &raw;
            for (Item *t = arg->first; t != arg->end; t = t->next) {
                *end = copy(t->token);
                if (!*end) return false;
                (*end)->spaced = t->spaced;
                end = &(*end)->next;
            }
            if (join || match(b->next, "##")) part = raw;
            else {
                Item **output = &part;
                if (!expand(raw, nullptr, depth + 1, false, &output)) return false;
            }
        } else {
            part = copy(b->token);
            if (!part) return false;
        }
        if (part) part->spaced = b->spaced;
        // Empty paste operands act as placemarkers; never merge a token
        // preceding the empty operand with the following argument.
        if (join && last && part) {
            if (!paste(last, part)) return false;
            part = part->next;
        } else if (!part && !join) {
            last = nullptr;
        }
        if (part) {
            *tail = part;
            while (part) {
                last = part;
                tail = &part->next;
                part = part->next;
            }
        }
        join = false;
    }
    return true;
}

bool Preprocessor::expand(Item *i, ObjectImage *out, int depth, bool condition, Item ***tokens) {
    if (depth > 64)
        return error("macro expansion too deep");
    while (i) {
        if (condition && match(i, "__has_include")) {
            if (!match(i->next, "(")) return error("expected '(' after __has_include");
            i = i->next->next;
            Item *header = nullptr;
            Item **tail = &header;
            int nesting = 0;
            while (i && (nesting || !match(i, ")"))) {
                if (match(i, "(")) ++nesting;
                if (match(i, ")")) --nesting;
                *tail = copy(i->token);
                if (!*tail) return false;
                (*tail)->spaced = i->spaced;
                tail = &(*tail)->next;
                i = i->next;
            }
            if (!i) return error("unterminated __has_include");
            i = i->next;
            bool present = false;
            if (!include(header, nullptr, 0, &present)) return false;
            if (!append(out, present ? "1 " : "0 ", 2))
                return error("preprocessed output too large");
            continue;
        }
        if (condition && match(i, "defined")) {
            i = i->next;
            bool paren = match(i, "(");
            if (paren)
                i = i->next;
            if (!word(i))
                return error("expected identifier after defined");
            bool present = match(i, "__has_include") || find(i->token) != nullptr;
            i = i->next;
            if (paren) {
                if (!match(i, ")"))
                    return error("expected ')' after defined");
                i = i->next;
            }
            if (!append(out, present ? "1 " : "0 ", 2))
                return error("preprocessed output too large");
            continue;
        }
        Macro *m = word(i) ? find(i->token) : nullptr;
        if (!m || m->active || (m->function && !match(i->next, "("))) {
            bool zero = condition && word(i) && !match(i, "true") && !match(i, "false");
            if (tokens) {
                **tokens = copy(i->token);
                if (!**tokens) return false;
                (**tokens)->spaced = i->spaced;
                *tokens = &(**tokens)->next;
            } else if (!append(out, zero ? "0" : i->token.text, zero ? 1 : i->token.length) ||
                       !append(out, " ", 1))
                return error("preprocessed output too large");
            i = i->next;
            continue;
        }
        if (!budget)
            return error("macro expansion limit exceeded");
        --budget;
        bool spaced = i->spaced;
        i = i->next;
        Item *replacement = nullptr;
        Argument *args = nullptr;
        if (m->function) {
            i = i->next;
            for (Item *param = m->params; param; param = param->next) {
                Item *start = i;
                int level = 0;
                bool pack = m->variadic && !param->next;
                while (i) {
                    if (!level && ((!pack && match(i, ",")) || match(i, ")")))
                        break;
                    if (match(i, "("))
                        ++level;
                    if (match(i, ")"))
                        --level;
                    i = i->next;
                }
                if (!match(i, param->next ? "," : ")"))
                    return error("macro argument count mismatch");
                Argument *arg = (Argument *)arena.alloc(sizeof(Argument));
                if (!arg)
                    return error("out of memory");
                *arg = {param->token, start, i, args};
                args = arg;
                if (param->next)
                    i = i->next;
            }
            if (!match(i, ")"))
                return error("macro argument count mismatch");
            i = i->next;
        }
        if (!substitute(m, args, depth, &replacement)) return false;
        if (replacement) {
            replacement->spaced = spaced;
            // A replacement ending in a function macro can consume the
            // parenthesized arguments immediately following the invocation.
            Item *end = replacement;
            while (end->next) end = end->next;
            Macro *callee = word(end) ? find(end->token) : nullptr;
            if (callee && callee != m && !callee->active && callee->function && match(i, "(")) {
                int nesting = 0;
                do {
                    if (match(i, "(")) ++nesting;
                    if (match(i, ")")) --nesting;
                    end->next = copy(i->token);
                    if (!end->next) return false;
                    end = end->next;
                    end->spaced = i->spaced;
                    i = i->next;
                } while (i && nesting);
            }
        }
        m->active = true;
        bool ok = expand(replacement, out, depth + 1, condition, tokens);
        m->active = false;
        if (!ok)
            return false;
    }
    return true;
}

bool Preprocessor::include(Item *i, ObjectImage *out, int depth, bool *present) {
    if (!present && !state->pp.include)
        return error("no header resolver for this compilation");
    if (word(i)) {
        Item *expanded = nullptr;
        Item **tail = &expanded;
        if (!expand(i, nullptr, 0, false, &tail)) return false;
        i = expanded;
    }
    bool system = match(i, "<");
    const char *begin;
    size_t length;
    if (system) {
        char *joined = (char *)arena.alloc(4097);
        if (!joined) return error("out of memory");
        begin = joined;
        length = 0;
        for (i = i->next; i && !match(i, ">"); i = i->next) {
            if (i->token.length > 4096 - length) return error("header name too long");
            memcpy(joined + length, i->token.text, i->token.length);
            length += i->token.length;
        }
        if (!i || i->next)
            return error("invalid angle header");
    } else if (i && !i->next && i->token.kind == TK_QUOTED && i->token.text[0] == '"') {
        begin = i->token.text + 1;
        length = i->token.length - 2;
    } else {
        return error("expected quoted or angle header");
    }
    if (!length || length > 4096)
        return error("invalid header name");
    char *name = (char *)arena.alloc(length + 1);
    if (!name)
        return error("out of memory");
    memcpy(name, begin, length);
    if (present) {
        *present = state->pp.include && state->pp.include(state->pp.context, &arena, path, name, system, nullptr);
        return true;
    }
    IncludeFile input = {};
    if (!state->pp.include(state->pp.context, &arena, path, name, system, &input))
        return error("cannot open header");
    return file(input, out, depth + 1);
}

bool Preprocessor::file(IncludeFile input, ObjectImage *out, int depth, bool command_line) {
    if (depth > 32)
        return error("include nesting limit exceeded");
    for (Once *o = once; o; o = o->next)
        if (input.path && !strcmp(o->path, input.path))
            return true;
    const char *saved = path;
    path = input.path;
    Guard guards[64] = {};
    int level = 0;
    bool active = true;
    // Translation phase 2 precedes comments, identifiers and quoted tokens.
    // Macro bodies may outlive this file, so the joined bytes live in the arena.
    Source source = input.contents;
    char *joined = nullptr;
    size_t length = 0;
    for (size_t i = 0; i < source.size; ++i) {
        if (source.data[i] == 92 && i + 1 < source.size &&
            (source.data[i + 1] == '\n' || source.data[i + 1] == '\r')) {
            if (!joined) {
                joined = (char *)arena.alloc(source.size);
                if (!joined) return error("out of memory");
                memcpy(joined, source.data, i);
                length = i;
            }
            ++i;
            if (source.data[i] == '\r' && i + 1 < source.size && source.data[i + 1] == '\n')
                ++i;
        } else if (joined) {
            joined[length++] = source.data[i];
        }
    }
    Splices lines = {source, 0, 0, &arena, nullptr};
    if (joined) source = {joined, length};
    Lexer lexer = {source, 0, {1, 1}};
    Token tok = {};
    Diagnostic diag = {};
    if (!next_pp_token(&lexer, &tok, &diag, joined ? &lines : nullptr)) {
        at = diag.at;
        return error(diag.message);
    }
    if (command_line && tok.kind == TK_END)
        return error("empty macro name");
    while (tok.kind != TK_END) {
        at = tok.at;
        Item *line = nullptr;
        Item **tail = &line;
        size_t logical = at.line;
        int invocation = 0;
        Macro *previous = nullptr;
        const char *prior_end = nullptr;
        while (tok.kind != TK_END && (tok.at.line == logical || invocation ||
               (previous && tok.length == 1 && tok.text[0] == '('))) {
            logical = lexer.at.line;
            *tail = copy(tok);
            if (!*tail)
                return false;
            (*tail)->spaced = prior_end && prior_end != (joined ? lines.start : tok.text);
            prior_end = source.data + lexer.offset;
            if (!command_line && active && !match(line, "#")) {
                if (match(*tail, "(") && (invocation || previous))
                    ++invocation;
                if (invocation && match(*tail, ")")) --invocation;
                previous = word(*tail) ? find(tok) : nullptr;
            }
            tail = &(*tail)->next;
            if (!next_pp_token(&lexer, &tok, &diag, joined ? &lines : nullptr)) {
                at = diag.at;
                return error(diag.message);
            }
        }
        if (command_line) {
            if (tok.kind != TK_END)
                return error("invalid multiline definition");
            if (!define(line, true))
                return false;
            break;
        }
        if (!match(line, "#")) {
            if (active && !macros_only && (!expand(line, out, 0, false) || !append(out, "\n", 1)))
                return error("preprocessed output too large");
            continue;
        }
        Item *dir = line->next;
        if (!dir)
            continue;
        Item *arg = dir->next;
        if (match(dir, "if") || match(dir, "ifdef") || match(dir, "ifndef") ||
            match(dir, "elif")) {
            if (match(dir, "elif")) {
                if (!level || guards[level-1].seen_else)
                    return error("unexpected #elif");
            } else {
                if (level == 64)
                    return error("conditional nesting limit exceeded");
                guards[level++] = {active, false, false};
            }
            Guard *g = &guards[level-1];
            active = false;
            if (g->parent && !g->selected) {
                if (match(dir, "ifdef") || match(dir, "ifndef")) {
                    if (!word(arg) || arg->next)
                        return error("expected one macro name");
                    active = (match(arg, "__has_include") || find(arg->token) != nullptr) != match(dir, "ifndef");
                } else {
                    ObjectImage expression = {};
                    if (!expand(arg, &expression, 0, true) ||
                        !condition_value({(const char *)expression.data, expression.size}, &active))
                        return error("invalid preprocessor condition");
                }
                g->selected = active;
            }
        } else if (match(dir, "else")) {
            if (arg || !level || guards[level-1].seen_else)
                return error("unexpected #else");
            Guard *g = &guards[level-1];
            active = g->parent && !g->selected;
            g->seen_else = true;
        } else if (match(dir, "endif")) {
            if (arg || !level)
                return error("unexpected #endif");
            active = guards[--level].parent;
        } else if (active) {
            if (match(dir, "define")) {
                if (!define(arg, false))
                    return false;
            } else if (match(dir, "undef")) {
                if (!word(arg) || arg->next)
                    return error("expected macro name");
                remove(arg->token);
            } else if (match(dir, "include")) {
                if (!include(arg, out, depth))
                    return false;
            } else if (match(dir, "pragma") && (match(arg, "push_macro") || match(arg, "pop_macro"))) {
                if (!macro_stack(arg)) return false;
            } else if (match(dir, "pragma") && match(arg, "weak")) {
                if (!word(arg->next) || arg->next->next)
                    return error("expected one assembler name after #pragma weak");
                if (macros_only) continue;
                Token name = arg->next->token;
                if (!unit) {
                    // Keep -E output usable as input to a later compilation.
                    if (!append(out, "#pragma weak ", 13) || !append(out, name.text, name.length) ||
                        !append(out, "\n", 1)) return error("preprocessed output too large");
                } else {
                    // Tokens can point into the preprocessor's splice arena.
                    WeakName *entry = (WeakName *)unit->persistent.alloc(sizeof(WeakName));
                    char *copy_name = (char *)unit->persistent.alloc(name.length + 1);
                    if (!entry || !copy_name) return error("out of memory");
                    memcpy(copy_name, name.text, name.length);
                    copy_name[name.length] = 0;
                    *entry = {copy_name, unit->weak_names};
                    unit->weak_names = entry;
                }
            } else if (match(dir, "pragma") && match(arg, "once") && !arg->next) {
                Once *o = (Once *)arena.alloc(sizeof(Once));
                if (!o)
                    return error("out of memory");
                *o = {path, once};
                once = o;
            } else {
                return error(match(dir, "error") ? "#error directive" : "unsupported directive");
            }
        }
    }
    if (level)
        return error("missing #endif");
    path = saved;
    return true;
}

bool preprocess(TCPPState *state, Source source, ObjectImage *out, Unit *unit) {
    Preprocessor pp = {};
    pp.state = state;
    pp.unit = unit;
    pp.budget = 1000000;
    state->error = {};
    state->error_file[0] = 0;
    out->size = 0;
    // The target is LP64 even when the host compiler uses LLP64.
    const char *builtins[] = {"__cplusplus=201703L", "__UINTPTR_TYPE__=unsigned long",
                              "__SIZE_TYPE__=unsigned long", "__PTRDIFF_TYPE__=long",
                              "__INTPTR_TYPE__=long", "__cpp_fold_expressions=201603L",
                              "__cpp_unicode_characters=201411L", "__cpp_unicode_literals=200710L",
                              "__WCHAR_TYPE__=int", "__CHAR16_TYPE__=unsigned short", "__CHAR32_TYPE__=unsigned int",
                              "__cpp_raw_strings=200710L", "__cpp_aggregate_bases=201603L", "__cpp_enumerator_attributes=201411L"};
    for (size_t i = 0; i < sizeof(builtins) / sizeof(*builtins); ++i) {
        const char *d = builtins[i];
        if (!pp.file({"<built-in>", {d, strlen(d)}}, out, 0, true)) return false;
    }
    for (size_t i = 0; i < state->pp.define_count; ++i) {
        const char *d = state->pp.defines[i];
        if (state->pp.undefines && state->pp.undefines[i]) {
            Lexer lexer = {{d, strlen(d)}, 0, {1, 1}};
            Token name;
            if (!next_pp_token(&lexer, &name, &state->error) || name.kind != TK_WORD ||
                name.length != lexer.source.size) return pp.error("expected macro name after -U");
            pp.remove(name);
        } else if (!pp.file({"<command line>", {d, strlen(d)}}, out, 0, true)) {
            return false;
        }
    }
    // Command-line headers start in the working directory, independently
    // of the main file. Nested includes use their actual parent as usual.
    for (int phase = 0; phase < 2; ++phase) {
        pp.macros_only = phase == 0;
        for (size_t i = 0; i < state->pp.forced_count; ++i) {
            const ForcedHeader *header = &state->pp.forced[i];
            if (header->macros_only != pp.macros_only) continue;
            IncludeFile input = {};
            if (!state->pp.include || !state->pp.include(state->pp.context, &pp.arena, "",
                                                        header->path, false, &input)) {
                pp.path = header->path;
                pp.at = {1, 1};
                return pp.error("cannot open forced header");
            }
            if (!pp.file(input, out, 1)) return false;
        }
    }
    return pp.file({state->pp.input, source}, out, 0);
}
