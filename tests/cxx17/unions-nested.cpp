// Clang diagnoses nested anonymous types under -pedantic-errors.
struct Nested {
    char tag;
    union {
        long all;
        union {
            unsigned small : 6;
            union { int leaf; int other; };
        };
    };
    char tail;
    constexpr Nested(int n) : tag(1), leaf(n), tail(2) {}
};
constexpr Nested nested(39);
static_assert(nested.leaf + nested.tag + nested.tail == 42);
static_assert(sizeof(Nested) == 24 && alignof(Nested) == 8);
static union { int shared; unsigned char bytes[8]; };
int record(int n) {
    static union { int last; long spare; };
    if (n) last = n;
    return last;
}
int automatic(int n) {
    union { int current; unsigned char raw[4]; };
    current = n;
    if ((void *)&current != (void *)raw) return -1;
    { union { long current; int other; }; current = 7; if (current != 7) return -2; }
    return current;
}
int main() {
    shared = 19;
    if ((void *)&shared != (void *)bytes || automatic(23) + shared != 42) return 21;
    if (record(42) != 42 || record(0) != 42) return 22;
    bytes[0] = 11;
    if (bytes[0] != 11) return 23;
    int Nested::*ptr_leaf = &Nested::leaf;
    if (nested.*ptr_leaf != 39) return 18;
    Nested node(21);
    node.*ptr_leaf *= 2;
    if (node.leaf != 42 || node.tag != 1 || node.tail != 2) return 19;
    node.small = 35;
    if (node.small != 35 || node.tail != 2) return 20;
    node.all = 128;
    if (node.all != 128 || node.tag != 1) return 21;
    return 0;
}
