#include "alignment.h"

template<class T> struct Units {
    static const int width = sizeof(T);
};
template<class T> struct Payload : Units<T> {
    using Base = Units<T>;
    using Base::width;
    char tag;
    char __attribute__((aligned(width))) first[1], second[1];
    alignas(128) inline static int count = 42;
};
static_assert(sizeof(Payload<long>) == 24 && alignof(Payload<long>) == 8);
static_assert(sizeof(Payload<short>) == 6 && alignof(Payload<short>) == 2);

// A type pack is a sequence of alignment specifiers. A weaker final
// requirement must not reduce the strongest one in the sequence.
int main() {
    Payload<long> data;
    if (reinterpret_cast<unsigned long>(data.first) % 8 ||
        reinterpret_cast<unsigned long>(data.second) % 8 ||
        reinterpret_cast<unsigned long>(&Payload<long>::count) % 128 ||
        Payload<long>::count != 42) return 1;
    constexpr int a = alignof(Storage<char, long, int>);
    constexpr int b = sizeof(Storage<ShortRow, int>);
    if (a == 4 && b == 4) return 44;
    return a != 8 || b != 16;
}
