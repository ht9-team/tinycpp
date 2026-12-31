#include "tcpplex.h"
#include "tcppmem.h"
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

// Advance through the unjoined source only once, even when a file has
// many separate raw strings. A CRLF continuation is a single line break.
static void map_byte(Splices *lines) {
    size_t i = lines->physical++;
    const char *s = lines->original.data;
    if (s[i] == 92 && i + 1 < lines->original.size && (s[i+1] == '\n' || s[i+1] == '\r')) {
        ++lines->physical;
        if (s[i+1] == '\r' && i + 2 < lines->original.size && s[i+2] == '\n') ++lines->physical;
    } else ++lines->logical;
}

// A user suffix is part of the preprocessing token. A macro with the
// same spelling must not expand between the closing quote and the suffix.
static void literal_suffix(Lexer *l) {
    if (peek(l) == '_')
        while (letter(peek(l)) || digit(peek(l))) advance(l);
}

static bool raw_string(Lexer *l, Token *token, Diagnostic *error, Splices *lines) {
    Lexer input = *l;
    size_t prefix = l->source.data + l->offset - token->text;
    if (lines) {
        while (lines->logical < l->offset && lines->physical < lines->original.size) map_byte(lines);
        input.source = lines->original;
        input.offset = lines->physical;
    }
    size_t start = input.offset;
    while (peek(&input) != '(') {
        unsigned char c = (unsigned char)peek(&input);
        if (input.offset - start == 16 || c < 33 || c > 126 || c == ')' || c == 92 ||
            c == '$' || c == '@' || c == 96) {
            *error = {token->at, "invalid raw string delimiter"};
            return false;
        }
        advance(&input);
    }
    size_t length = input.offset - start;
    advance(&input);
    while (peek(&input)) {
        if (peek(&input) == ')' && peek(&input, length + 1) == '"' &&
            !memcmp(input.source.data + start, input.source.data + input.offset + 1, length)) {
            for (size_t i = 0; i < length + 2; ++i) advance(&input);
            token->length = prefix + input.offset - start;
            if (lines) {
                while (lines->physical < input.offset) map_byte(lines);
                l->offset = lines->logical;
                l->at = input.at;
                size_t suffix = l->offset;
                literal_suffix(l);
                size_t extra = l->offset - suffix;
                char *text = (char *)lines->arena->alloc(token->length + extra);
                if (!text) {
                    *error = {token->at, "out of memory"};
                    return false;
                }
                memcpy(text, token->text, prefix);
                memcpy(text + prefix, input.source.data + start, input.offset - start);
                memcpy(text + token->length, l->source.data + suffix, extra);
                token->length += extra;
                token->text = text;
            } else {
                *l = input;
                literal_suffix(l);
                token->length += l->offset - input.offset;
            }
            return true;
        }
        advance(&input);
    }
    *error = {token->at, "unterminated raw string"};
    return false;
}

bool next_pp_token(Lexer *l, Token *token, Diagnostic *error, Splices *lines) {
    for (;;) {
        char c = peek(l);
        if (c == ' ' || (c >= '\t' && c <= '\r')) {
            advance(l);
        } else if (c == '/' && peek(l, 1) == '/') {
            while (peek(l) && peek(l) != '\n' && peek(l) != '\r')
                advance(l);
        } else if (c == '/' && peek(l, 1) == '*') {
            Location start = l->at;
            if (lines) lines->start = l->source.data + l->offset;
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
    char first_byte = peek(l);
    size_t prefix = first_byte == 'u' && peek(l, 1) == '8' ? 2 :
                    first_byte == 'u' || first_byte == 'U' || first_byte == 'L' ? 1 : 0;
    token->at = l->at;
    token->text = l->source.data + start;
    if (lines) lines->start = token->text;
    if (start == l->source.size) {
        token->kind = TK_END;
    } else if (peek(l, prefix) == 'R' && peek(l, prefix + 1) == '"') {
        token->kind = TK_QUOTED;
        while (peek(l) != '"') advance(l);
        advance(l);
        return raw_string(l, token, error, lines);
    } else if (peek(l, prefix) == '"' || peek(l, prefix) == 39) {
        token->kind = TK_QUOTED;
        for (size_t i = 0; i < prefix; ++i) advance(l);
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
        literal_suffix(l);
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
