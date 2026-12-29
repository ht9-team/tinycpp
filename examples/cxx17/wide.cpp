#include "wide.h"
unsigned long long combine(unsigned long long prefix, long long suffix) {
    return (prefix << 32) | ((unsigned long long)suffix & 0xffff'ffffULL);
}
unsigned long long library_sum(unsigned a, unsigned b) {
    return sum_words(a, b);
}
