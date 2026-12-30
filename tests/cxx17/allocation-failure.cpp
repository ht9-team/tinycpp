// Standalone link only. Fail the next raw allocation, but leave memory
// available to the exception runtime. Each cell can be released only once.
#include <new>
static_assert(sizeof(std::bad_alloc) >= sizeof(void *));
alignas(16) unsigned long cells[12][32];
int used, freed, requests, invalid, fail_next;
extern "C" void *calloc(unsigned long count, unsigned long width) {
    ++requests;
    if (fail_next) { fail_next = 0; return nullptr; }
    if (count != 1 || width > sizeof(cells[0]) || used >= 12) __builtin_abort();
    return cells[used++];
}
extern "C" void free(void *p) {
    if (!p) return;
    for (int i = 0; i < used; ++i) {
        if ((void *)cells[i] != p) continue;
        if (cells[i][31]) ++invalid;
        cells[i][31] = 1;
        ++freed;
        return;
    }
    ++invalid;
}
int side;
int main() {
    fail_next = 1;
    try { int *p = new int(++side); delete p; return 1; }
    catch (const std::bad_array_new_length &) { return 2; }
    catch (const std::bad_alloc &e) { if (!e.what()[0] || side) return 3; }
    if (requests != 2 || used != 1 || freed != 1 || invalid) return 4;
    int n = 0;
    try { char *p = new char[--n]; delete[] p; return 5; }
    catch (const std::bad_array_new_length &) { if (n != -1) return 6; }
    unsigned long huge = ~0UL;
    try { auto p = new int[huge][3]; delete[] p; return 7; }
    catch (const std::bad_array_new_length &e) {
        const std::bad_alloc &base = e;
        if (!base.what()[0]) return 8;
    }
    if (requests != 4 || used != 3 || freed != 3 || invalid) return 9;
    int *ok = new int(42);
    if (*ok != 42) return 10;
    delete ok;
    return requests != 5 || freed != 4 || used != 4 || invalid;
}
