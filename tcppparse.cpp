#include "tcpp.h"
#include <string.h>

struct Parser {
    Lexer lexer;
    Token token;
    Diagnostic *error;

    bool next() {
        return next_token(&lexer, &token, error);
    }

    bool fail(const char *message) {
        *error = {token.at, message};
        return false;
    }

    bool is(const char *text) const {
        return token.length == strlen(text) && !memcmp(token.text, text, token.length);
    }

    bool expect(const char *text, const char *message) {
        return is(text) ? next() : fail(message);
    }

    bool literal(IntegerLiteral *result) {
        bool negative = is("-");
        if (negative && !next())
            return false;
        if (token.kind != TK_DECIMAL)
            return fail("expected decimal integer");
        if (token.length > 1 && token.text[0] == '0')
            return fail("only decimal literals without leading zeroes are supported");

        int32_t value = 0;
        for (size_t i = 0; i < token.length; ++i) {
            int digit = token.text[i] - '0';
            if (value > (INT32_MAX - digit) / 10)
                return fail("integer literal exceeds INT32_MAX");
            value = value * 10 + digit;
        }
        *result = {TY_I32, negative ? -value : value};
        return next();
    }
};

bool parse_function(Source source, Function *fn, Diagnostic *error) {
    Parser p = {{source, 0, {1, 1}}, {}, error};
    if (!p.next() ||
        !p.expect("int", "expected 'int'") ||
        !p.expect("main", "expected 'main'") ||
        !p.expect("(", "expected '('") ||
        !p.expect(")", "expected ')'") ||
        !p.expect("{", "expected '{'") ||
        !p.expect("return", "expected 'return'") ||
        !p.literal(&fn->result) ||
        !p.expect(";", "expected ';'") ||
        !p.expect("}", "expected '}'"))
        return false;
    if (p.token.kind != TK_END)
        return p.fail("unexpected input after main");
    fn->symbol = "main";
    return true;
}
