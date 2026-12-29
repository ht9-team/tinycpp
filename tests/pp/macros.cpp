#define RAW(x) #x
#define STR(x) RAW(x)
#define JOIN(a, b) a ## b
#define CAT(a, b) JOIN(a, b)
#define TRIPLE(a, b, c) a ## b ## c
#define LOG(...) #__VA_ARGS__
#define SUM(a, b, c) ((a) + (b) + (c))
#define ALL(...) SUM(__VA_ARGS__)
#define MORE(n, ...) ((n) + ALL(__VA_ARGS__))
#define STEP(x) ((x) + 1)
#define NEXT STEP
#define HEAD(x) <x.h>
#include HEAD(value)
#define LOCAL "include/nested.h"
#include LOCAL
#define PREFIX answer
#define EXPRESSION(x) STR(x+1)
#define VALUE_42 42
#if CAT(VALUE_, ANSWER) != 42 || MORE(1, 2, 3, 4) != 10
#error failed preprocessor rescan
#endif
extern "C" int puts(const char *);
int main() {
    int JOIN(PREFIX, 1) = 40;
    int CAT(PREFIX, 1) = STEP(STEP(PREFIX1));
    int total = MORE(30,
                     (1 + 2), 4,
                     5);
    puts(RAW(   ANSWER /* spacing */ +  a[0] ));
    puts(STR(ANSWER));
    puts(RAW("line\n" '\\'));
    puts(LOG(a,  b +  c, (1,2)));
    puts(LOG());
    puts(EXPRESSION(ANSWER));
    puts(STR(TRIPLE(hello, , world)));
    if (JOIN(,answer1) != JOIN(42,)) return 1;
    if (JOIN(total + ans, wer1) != 84) return 2;
    if (NEXT(41) != total || STEP
        (41) != total) return 3;
    return half(total) != 21;
}
