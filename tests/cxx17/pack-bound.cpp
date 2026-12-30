// Clang can retain the incomplete bound of a static array in a class
// template, even when all pack arguments have concrete values.
template<int... Values> struct Lookup {
    static constexpr int twice[] = {0, (2 * Values)..., -1};
};
static_assert(Lookup<10, 11>::twice[1] + Lookup<10, 11>::twice[2] == 42);

int main() {
    return Lookup<10, 11>::twice[3] != -1 || Lookup<>::twice[1] != -1;
}
