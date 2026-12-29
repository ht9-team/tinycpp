#include "tcpplex.h"
#include <string.h>

// Keep the spelling until macro stringification and token pasting are done.
struct Alternative {
    char spelling[7], primary[3];
};
static const Alternative alternatives[] = {
    {"and", "&&"}, {"and_eq", "&="}, {"bitand", "&"}, {"bitor", "|"},
    {"compl", "~"}, {"not", "!"}, {"not_eq", "!="}, {"or", "||"},
    {"or_eq", "|="}, {"xor", "^"}, {"xor_eq", "^="},
    {"<:", "["}, {":>", "]"}, {"<%", "{"}, {"%>", "}"}, {"%:", "#"}, {"%:%:", "##"}
};

static const char *primary(const Token *token) {
    if (token->length < 2 || token->length > 6) return nullptr;
    for (size_t i = 0; i < sizeof(alternatives) / sizeof(*alternatives); ++i) {
        const char *s = alternatives[i].spelling;
        if (*s == token->text[0] && strlen(s) == token->length && !memcmp(token->text, s, token->length))
            return alternatives[i].primary;
    }
    return nullptr;
}

static bool digit(char c) {
    return c >= '0' && c <= '9';
}

static bool letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static char peek(const Lexer *l, size_t ahead = 0) {
    return ahead < l->source.size - l->offset ? l->source.data[l->offset + ahead] : 0;
}

static void advance(Lexer *l) {
    char c = l->source.data[l->offset++];
    if (c == '\r' || c == '\n') {
        if (c == '\r' && peek(l) == '\n')
            ++l->offset;
        ++l->at.line;
        l->at.column = 1;
    } else {
        ++l->at.column;
    }
}

bool next_pp_token(Lexer *l, Token *token, Diagnostic *error) {
    for (;;) {
        char c = peek(l);
        if (c == ' ' || (c >= '\t' && c <= '\r')) {
            advance(l);
        } else if (c == '/' && peek(l, 1) == '/') {
            while (peek(l) && peek(l) != '\n' && peek(l) != '\r')
                advance(l);
        } else if (c == '/' && peek(l, 1) == '*') {
            Location start = l->at;
            advance(l);
            advance(l);
            while (peek(l) && !(peek(l) == '*' && peek(l, 1) == '/'))
                advance(l);
            if (!peek(l)) {
                *error = {start, "unterminated block comment"};
                return false;
            }
            advance(l);
            advance(l);
        } else {
            break;
        }
    }

    size_t start = l->offset;
    token->at = l->at;
    token->text = l->source.data + start;
    if (start == l->source.size) {
        token->kind = TK_END;
    } else if (peek(l) == '"' || peek(l) == 39) {
        token->kind = TK_QUOTED;
        char quote = peek(l);
        advance(l);
        while (peek(l) && peek(l) != quote && peek(l) != '\n' && peek(l) != '\r') {
            if (peek(l) == 92 && peek(l, 1))
                advance(l);
            advance(l);
        }
        if (peek(l) != quote) {
            *error = {token->at, "unterminated quoted token"};
            return false;
        }
        advance(l);
    } else if (letter(peek(l))) {
        token->kind = TK_WORD;
        while (letter(peek(l)) || digit(peek(l)))
            advance(l);
    } else if (digit(peek(l)) || (peek(l) == '.' && digit(peek(l, 1)))) {
        token->kind = TK_DECIMAL;
        bool sign = false;
        while (digit(peek(l)) || letter(peek(l)) || peek(l) == 39 || peek(l) == '.' ||
               (sign && (peek(l) == '+' || peek(l) == '-'))) {
            char c = peek(l);
            sign = c == 'e' || c == 'E' || c == 'p' || c == 'P';
            advance(l);
        }
    } else {
        token->kind = TK_PUNCT;
        char first = peek(l);
        advance(l);
        char second = peek(l);
        if (first == '%' && second == ':' && peek(l, 1) == '%' && peek(l, 2) == ':') {
            advance(l);
            advance(l);
            advance(l);
        } else if ((first == '<' && second == ':' &&
                    !(peek(l, 1) == ':' && peek(l, 2) != ':' && peek(l, 2) != '>')) ||
                   (first == ':' && second == '>') || (first == '<' && second == '%') ||
                   (first == '%' && (second == '>' || second == ':'))) {
            advance(l);
        } else if (first == '.' && second == '*') {
            advance(l);
        } else if ((first == '-' && second == '>' && peek(l, 1) == '*') ||
                   (first == '.' && second == '.' && peek(l, 1) == '.')) {
            advance(l);
            advance(l);
        } else if ((first == '#' && second == '#') || (first == ':' && second == ':') || (first == '-' && second == '>') ||
            (first == second && (first == '+' || first == '-' || first == '&' ||
                                 first == '|' || first == '<' || first == '>')) ||
            (second == '=' && (first == '<' || first == '>' || first == '!' ||
                               first == '=' || first == '+' || first == '-' ||
                               first == '&' || first == '|' || first == '^' ||
                               first == '*' || first == '/' || first == '%')))
            advance(l);
        if ((first == '<' || first == '>') && first == second && peek(l) == '=')
            advance(l);
    }
    token->length = l->offset - start;
    if (token->kind == TK_WORD && primary(token)) token->kind = TK_PUNCT;
    return true;
}

bool next_token(Lexer *l, Token *token, Diagnostic *error) {
    if (!next_pp_token(l, token, error)) return false;
    if (token->kind == TK_PUNCT) {
        const char *op = primary(token);
        if (op) {
            token->text = op;
            token->length = strlen(op);
        }
    }
    return true;
}
