#include "wide.h"
unsigned long long combine(unsigned long long prefix, long long suffix) {
    return (prefix << 32) | ((unsigned long long)suffix & 0xffff'ffffULL);
}
