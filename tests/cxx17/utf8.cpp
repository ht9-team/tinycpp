#define SPELL(x) #x
#define PIECE R"tag(before\
after)tag" "!"
#define JOIN(x,y) x##y
#define EXPAND(x) x
#define NAME replaced
#define R 19
#define u8 23

static_assert(R + u8 == 42);
static_assert(u8'*' == 42 && sizeof(u8'x') == 1);
constexpr char bytes[] = u8"\u00a2\u4e2d\U0001f642";
static_assert(sizeof(bytes) == 10);
static_assert((unsigned char)bytes[0] == 0xc2 && (unsigned char)bytes[1] == 0xa2);
static_assert((unsigned char)bytes[2] == 0xe4 && (unsigned char)bytes[4] == 0xad);
static_assert((unsigned char)bytes[5] == 0xf0 && (unsigned char)bytes[8] == 0x82);
constexpr char combined[] = "A" u8"" R"(\n)" u8R"xx()")xx" "B";
static_assert(sizeof(combined) == 7);
constexpr char marks[] = "\a\b\f\v\?\x2A" "0";
static_assert(marks[0] == 7 && marks[1] == 8 && marks[2] == 12 && marks[3] == 11);
static_assert(marks[4] == '?' && marks[5] == '*' && marks[6] == '0');
constexpr char boundary[] = R"0123456789abcdef(ok)0123456789abcdef";
static_assert(sizeof(boundary) == 3);
constexpr char raw[] = EXPAND(R"lit(NAME, /* */ \u00a2
#if 0
)lit");
constexpr char joined[] = PIECE;
static_assert(joined[6] == '\\' && joined[7] == '\n' && joined[13] == '!');
constexpr bool equal_text(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
static_assert(equal_text(bytes, u8"¢中🙂"));
static_assert(equal_text(combined, "A\\n)\"B"));
static_assert(equal_text(raw, "NAME, /* */ \\u00a2\n#if 0\n"));
static_assert(equal_text(SPELL(u8"hi"), "u8\"hi\""));
static_assert(equal_text(JOIN(u8,"ok"), "ok"));

int main() {
    char copy[] = PIECE;
    if (!equal_text(copy, "before\\\nafter!")) return 1;
    if (!equal_text(bytes, "\xc2\xa2\xe4\xb8\xad\xf0\x9f\x99\x82")) return 2;
    if (!equal_text(raw, "NAME, /* */ \\u00a2\n#if 0\n")) return 3;
    return !equal_text(combined, "A\\n)\"B");
}
