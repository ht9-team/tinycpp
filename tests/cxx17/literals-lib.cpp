#include "literals.h"

unsigned long long operator""_twice(unsigned long long n) { return n * 2; }
int operator""_kind(char c) { return c + 1; }
int operator""_kind(wchar_t c) { return c + 2; }
int operator""_kind(char16_t c) { return c + 3; }
int operator""_kind(char32_t c) { return c + 4; }
int operator"" _w(const char *raw) {
    return raw[0] == '0' && raw[1] == 'x' && raw[2] == 'F' && raw[3] == '\'' &&
           raw[4] == 'a' && raw[5] == 0;
}
int operator"" _w(const char *s, unsigned long n) {
    return n == 3 && s[0] == 'a' && s[1] == 0 && s[2] == 'b' && !s[3];
}
int operator"" _units(const char16_t *s, unsigned long n) {
    return n == 3 && s[0] == 0xd83d && s[1] == 0xde42 && s[2] == u'中' && !s[3];
}
