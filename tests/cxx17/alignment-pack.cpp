#include "alignment.h"

// A type pack is a sequence of alignment specifiers. A weaker final
// requirement must not reduce the strongest one in the sequence.
int main() {
    constexpr int a = alignof(Storage<char, long, int>);
    constexpr int b = sizeof(Storage<ShortRow, int>);
    if (a == 4 && b == 4) return 44;
    return a != 8 || b != 16;
}
