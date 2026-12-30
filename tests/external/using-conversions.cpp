// Run with the unmodified GCC test in the same directory. The upstream
// declarations and global instance precede these out-of-line definitions.
#include "using-variadic3.C"

template<class U> As<U>::operator U() { return static_cast<U>(sizeof(U)); }

int main() {
    int a = x;
    float b = x;
    char c = x;
    if (a != 4 || b != 4.0f || c != 1) return 1;
    AsAll<long, short> another;
    long wide = another;
    short narrow = another;
    return wide != 8 || narrow != 2 || x.operator char() != 1;
}
