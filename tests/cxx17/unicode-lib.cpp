#include "unicode.h"
int tag(char16_t) { return 16; }
int tag(char32_t) { return 32; }
int tag(wchar_t) { return 4; }
char16_t next_unit(char16_t value) { return value + 1; }
unsigned long widen(char32_t value) { return value; }
int inspect_text(const char16_t *a, const char32_t *b, const wchar_t *c) {
    if ((unsigned long)a % 2 || (unsigned long)b % 4 || (unsigned long)c % 4) return 1;
    if (a[0] != 0xd83d || a[1] != 0xde42 || a[2] != u'中' || a[3]) return 2;
    if (b[0] != 0x1f642 || b[1] != U'中' || b[2]) return 3;
    return c[0] != L'中' || c[1] != L'🙂' || c[2] != 0;
}
