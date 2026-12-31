#include <new>

using Size = std::size_t;
using Tag = std::align_val_t;
// The first request precedes the replacement definition.
void *get(Size n) { return ::operator new(n, static_cast<Tag>(64)); }
alignas(64) unsigned char memory[256];
int acquired, released, wrong;
void *operator new(Size n, Tag a) {
    if (static_cast<Size>(a) != 64 || n != 73) ++wrong;
    ++acquired;
    return memory;
}
void operator delete(void *p, Tag a) noexcept {
    if (p != memory || static_cast<Size>(a) != 64) ++wrong;
    ++released;
}
int main() {
    void *p = get(73);
    if (p != memory || acquired != 1 || wrong) return 1;
    ::operator delete(p, static_cast<Tag>(64));
    return wrong || released != 1;
}
