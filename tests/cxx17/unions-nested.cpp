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
int main() {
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
