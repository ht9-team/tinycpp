#include <cstddef>
#include <cstdio>
#include <cstring>

int main() {
    // Five destinations also exercise variadic arguments passed on the stack.
    int d = 0, i = 0;
    unsigned u = 0, x = 0, o = 0;
    if (std::sscanf(" \t-42 +052 4000000000 0XfF 755", "%d %i %u %x %o",
                    &d, &i, &u, &x, &o) != 5) return 1;
    if (d != -42 || i != 42) return 2;
    if (u != 4000000000U || x != 255 || o != 493) return 3;
    int decimal = 0;
    if (std::sscanf("-0x2a 42 +08", "%i %i %d", &i, &decimal, &d) != 3 ||
        i != -42 || decimal != 42 || d != 8) return 4;

    long l = 0;
    long long ll = 0;
    unsigned long long large = 0;
    std::size_t count = 0;
    if (std::sscanf("-123456 -9223372036854775808 18446744073709551615 4096",
                    "%ld %lld %llu %zu", &l, &ll, &large, &count) != 4) return 5;
    if (l != -123456L || ll != -9223372036854775807LL - 1) return 6;
    if (large != 18446744073709551615ULL || count != 4096) return 7;

    short narrow[3] = {11, 0, 22};
    unsigned short small = 0;
    signed char tiny[3] = {33, 0, 44};
    unsigned char byte = 0;
    if (std::sscanf("-32000 fffe -120 250", "%hd %hx %hhd %hhu",
                    narrow + 1, &small, tiny + 1, &byte) != 4) return 8;
    if (narrow[0] != 11 || narrow[1] != -32000 || narrow[2] != 22 || small != 65534) return 9;
    if (tiny[0] != 33 || tiny[1] != -120 || tiny[2] != 44 || byte != 250) return 10;

    // A sign consumes one character of the field width. Suppressed
    // conversions and literal percent signs consume no destination.
    if (std::sscanf("id=-1234% skip 007:2a", "id=%3d%2u%% %*s %*3o:%x",
                    &d, &u, &x) != 3) return 11;
    if (d != -12 || u != 34 || x != 42) return 12;
    char raw[4] = {'?', '?', '?', '!'};
    char word[8] = {};
    char mark = 0;
    word[3] = '?';
    word[4] = '!';
    if (std::sscanf("\t A  abcdef", "%3c%3s%c", raw, word, &mark) != 3) return 13;
    if (raw[0] != '\t' || raw[1] != ' ' || raw[2] != 'A' || raw[3] != '!') return 14;
    if (std::strcmp(word, "abc") || word[4] != '!' || mark != 'd') return 15;

    d = 91;
    if (std::sscanf("", "%d", &d) != EOF || d != 91) return 16;
    if (std::sscanf(" \t\n", "%d", &d) != EOF || d != 91) return 17;
    if (std::sscanf("x", "%d", &d) != 0 || d != 91) return 18;
    if (std::sscanf("7#9", "%i:%d", &i, &d) != 1 || i != 7 || d != 91) return 19;
    if (std::sscanf("8", "%i%d", &i, &d) != 1 || i != 8 || d != 91) return 20;

    // Each delimiter read ahead by scanf must be visible to the next
    // stdio operation, including a block read across embedded binary bytes.
    if (std::scanf("job=%d", &d) != 1 || d != 42) return 21;
    if (std::fgetc(stdin) != '%') return 22;
    if (std::scanf(";%7s", word) != 1 || std::strcmp(word, "alpha")) return 23;
    if (!std::fgets(word, sizeof(word), stdin) || std::strcmp(word, " rest\n")) return 24;
    if (std::scanf("%d", &d) != 1 || d != 17) return 25;
    raw[3] = '?';
    if (std::fread(raw, 2, 2, stdin) != 2) return 26;
    if (raw[0] != 'X' || raw[1] || (unsigned char)raw[2] != 255 || raw[3] != '!') return 27;
    if (std::scanf("%c", &mark) != 1 || mark != '\n') return 28;
    if (std::scanf("%d", &d) != 0 || d != 17) return 29;
    if (std::fgetc(stdin) != '?') return 30;
    if (std::scanf(" %i", &i) != 1 || i != -42) return 31;
    if (std::scanf("%d", &d) != EOF || d != 17) return 32;
    if (std::fgetc(stdin) != EOF || std::fread(raw, 1, 1, stdin) != 0) return 33;
    return std::fgets(word, sizeof(word), stdin) ? 34 : 0;
}
