#include <new>

alignas(16) unsigned char storage[128];
int attempts, frees, wrong, effect;
int *before() { return new int(42); }
void release(int *p) { delete p; }

void *operator new(unsigned long n) {
    if (++attempts > 1) throw std::bad_alloc();
    return storage;
}
void operator delete(void *p) noexcept {
    if (p != storage) ++wrong;
    ++frees;
}
int main() {
    int *p = before();
    if ((void *)p != storage || *p != 42 || attempts != 1) return 1;
    release(p);
    if (wrong || frees != 1) return 2;
    int *a = new(std::nothrow) int(++effect);
    if (a || attempts != 2 || effect) return 3;
    int *b = new(std::nothrow) int[2]{++effect};
    if (b || attempts != 3 || effect) return 4;
    return frees != 1 || wrong;
}
