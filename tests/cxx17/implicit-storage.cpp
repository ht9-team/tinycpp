// Implicit global operators are visible before any standard header.
#if __cpp_sized_deallocation < 201309L || __cpp_aligned_new < 201606L
#error Missing C++17 allocation features
#endif
using Size = unsigned long;
using Release = void (*)(void *, Size) noexcept;

int main() {
    Release release = &::operator delete;
    Release release_array = &::operator delete[];
    Release local_name = &operator delete;
    Release array_name = operator delete[];
    if (local_name != release || array_name != release_array) return 2;
    void *one = ::operator new(17);
    void *many = ::operator new[](43);
    bool ok = Size(one) == reinterpret_cast<Size>(one) &&
              long(many) == reinterpret_cast<long>(many);
    release(one, 17);
    release_array(many, 43);
    ::operator delete(::operator new(42), 42UL);
    ::operator delete[](::operator new[](56), 56UL);
    return !ok;
}
