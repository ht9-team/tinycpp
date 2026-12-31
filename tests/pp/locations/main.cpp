#if !defined(__FILE__) || !defined(__LINE__) || !defined(__DATE__) || !defined(__TIME__)
#error missing source information
#endif
#ifndef __STDC_HOSTED__
#error missing environment macro
#endif
static_assert(__cplusplus == 201703L);
static_assert(__STDCPP_DEFAULT_NEW_ALIGNMENT__ == 16);
static_assert(sizeof(__STDCPP_DEFAULT_NEW_ALIGNMENT__) == sizeof(__SIZE_TYPE__));
static_assert(sizeof(__DATE__) == 12 && sizeof(__TIME__) == 9);

#define STRINGIFY(x) #x
#define AS_TEXT(x) STRINGIFY(x)
#define ID(x) x
#define VIA_ID(x) ID(x)
#define START 400
#define VIRTUAL "generated/main.cpp"
#define PLACE START VIRTUAL

#line PLACE
#include "detail.h"
#include "detail.h"
static_assert(__LINE__ == 402);
static_assert(FROM_HEADER == 403);
static_assert(VIA_ID(__LINE__) == 404);
static_assert(header_line == 61 && after_relative == 64 && relative_line == 2);
const char *expanded = AS_TEXT(__LINE__);
const char *quoted = STRINGIFY(__LINE__);
const char *main_path = CURRENT_PATH();
#if __LINE__ != 409
#error incorrect conditional line number
#endif

#line 700
static_assert(__LINE__ == 700);
const char *same_path = __FILE__;
#if 0
#line 83 "ignored"
#endif
static_assert(__LINE__ == 705);
#line 800 \
    "expanded.hpp"
static_assert(__LINE__ == 800);
static_assert( \
    __LINE__ == 802);
static_assert(__LINE__ == 803);
const char *raw = R"text(first
second
third)text";
static_assert(__LINE__ == 807);

#line 50 "quoted\"file\\name.cpp"
const char *escaped = __FILE__;
const char *date_text = __DATE__;
const char *clock_text = __TIME__;
bool equal(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
bool ends_with(const char *text, const char *part) {
    while (*text) if (equal(text++, part)) return true;
    return false;
}
int main() {
    if (!equal(expanded, "406") || !equal(quoted, "__LINE__")) return 1;
    if (!equal(main_path, VIRTUAL) || !equal(same_path, VIRTUAL)) return 2;
    if (!equal(header_path, "generated/detail.hpp") || !ends_with(relative_path, "relative.h")) return 3;
    if (!equal(escaped, "quoted\"file\\name.cpp")) return 4;
    if (!equal(date_text, __DATE__) || !equal(clock_text, __TIME__)) return 5;
    if (date_text[3] != ' ' || date_text[6] != ' ' || clock_text[2] != ':' || clock_text[5] != ':') return 6;
    return raw[0] != 'f';
}
