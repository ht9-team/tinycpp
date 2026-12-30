// Definitions are deliberately in a different object from every use.
extern "C" void *malloc(unsigned long);
extern "C" void free(void *);
int scalar_in, scalar_out, array_in, array_out, wrong;
unsigned long bytes;
void *last;
void *operator new(unsigned long n) {
    ++scalar_in;
    bytes = n;
    last = malloc(n);
    if (!last) __builtin_abort();
    return last;
}
void operator delete(void *p) noexcept {
    ++scalar_out;
    if (p != last) ++wrong;
    free(p);
}
void *operator new[](unsigned long n) {
    ++array_in;
    bytes = n;
    last = malloc(n);
    if (!last) __builtin_abort();
    for (unsigned long i = 0; i < n; ++i) ((unsigned char *)last)[i] = 77;
    return last;
}
void operator delete[](void *p) noexcept {
    ++array_out;
    if (p != last) ++wrong;
    free(p);
}
