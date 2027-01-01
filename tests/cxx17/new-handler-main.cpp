#include <new>
static_assert(noexcept(std::get_new_handler()));
static_assert(noexcept(std::set_new_handler(nullptr)));

#ifndef TCPP_TRACK_NEW_HANDLER
std::new_handler library_get() noexcept;
std::new_handler library_set(std::new_handler) noexcept;

int calls;
void first() { ++calls; }
void second() { calls += 2; }

int main() {
    // Use only the addresses here, with direct calls in the other object.
    auto get = &std::get_new_handler;
    auto set = &std::set_new_handler;
    if (get() || library_get()) return 1;
    if (set(first) || library_get() != first) return 2;
    if (library_set(second) != first || get() != second) return 3;
    std::new_handler current = get();
    current();
    if (calls != 2 || set(second) != second) return 4;
    if (library_set(nullptr) != second || get() || set(nullptr)) return 5;
    return 0;
}
#else
int *library_scalar(int &);
int *library_array(int &);
bool library_lines();

// Consume only the injected failures. The following calloc remains
// available for the exception object when a handler throws or is cleared.
alignas(128) unsigned char cells[16][1024];
bool live[16];
int used, released, ordinary, aligned, fail_plain, fail_aligned, trace;

void *reserve(unsigned long bytes) {
    if (!bytes || bytes > sizeof(cells[0]) || used >= 16) __builtin_abort();
    live[used] = true;
    return cells[used++];
}
extern "C" void *calloc(unsigned long count, unsigned long bytes) {
    if (count != 1) __builtin_abort();
    ++ordinary;
    if (fail_plain) { --fail_plain; return nullptr; }
    return reserve(bytes);
}
extern "C" void *aligned_alloc(unsigned long boundary, unsigned long bytes) {
    if (boundary != 128 || !bytes || bytes % boundary) __builtin_abort();
    ++aligned;
    if (fail_aligned) { --fail_aligned; return nullptr; }
    return reserve(bytes);
}
extern "C" void free(void *p) {
    if (!p) return;
    for (int i = 0; i < used; ++i) {
        if ((void *)cells[i] != p) continue;
        if (!live[i]) __builtin_abort();
        live[i] = false;
        ++released;
        return;
    }
    __builtin_abort();
}

void arm(int plain, int wide) {
    fail_plain = plain;
    fail_aligned = wide;
    ordinary = aligned = trace = 0;
}
bool finished(int plain, int wide, int callbacks) {
    return ordinary == plain && aligned == wide && trace == callbacks &&
           !fail_plain && !fail_aligned && used == released;
}
void recover() { trace = trace * 10 + 2; }
void replace() {
    trace = trace * 10 + 1;
    if (std::set_new_handler(recover) != replace) __builtin_abort();
}
void clear() {
    trace = trace * 10 + 3;
    if (std::set_new_handler(nullptr) != clear) __builtin_abort();
}
void deny() {
    trace = trace * 10 + 4;
    // A distinguishable bad_alloc subtype must survive the throwing form.
    throw std::bad_array_new_length();
}
int constructed;
struct alignas(128) Probe { Probe() { ++constructed; } };

int main() {
    int side = 0;
    if (std::set_new_handler(replace)) return 10;
    arm(2, 0);
    int *one = library_scalar(side);
    if (*one != 1 || side != 1 || std::get_new_handler() != recover) return 11;
    delete one;
    if (!finished(3, 0, 12)) return 12;

    arm(1, 0);
    int *many = library_array(side);
    if (side != 2 || many[0] != 2 || many[1] != 40 || many[2]) return 13;
    delete[] many;
    if (!finished(2, 0, 2)) return 14;

    if (std::set_new_handler(replace) != recover) return 15;
    arm(0, 2);
    if (!library_lines() || !finished(0, 3, 12)) return 16;

    // Returning after clearing the handler allows one last raw attempt.
    if (std::set_new_handler(clear) != recover) return 17;
    arm(2, 0);
    try { delete library_scalar(side); return 18; }
    catch (const std::bad_array_new_length &) { return 19; }
    catch (const std::bad_alloc &) {}
    if (side != 2 || std::get_new_handler() || !finished(3, 0, 3)) return 20;

    if (std::set_new_handler(deny)) return 21;
    arm(1, 0);
    try { delete library_scalar(side); return 22; }
    catch (const std::bad_array_new_length &) {}
    if (side != 2 || !finished(2, 0, 4)) return 23;

    arm(1, 0);
    if (new (std::nothrow) int(++side) || side != 2 || !finished(2, 0, 4)) return 24;
    arm(0, 1);
    if (new (std::nothrow) Probe[2] || constructed || !finished(1, 1, 4)) return 25;

    if (std::set_new_handler(recover) != deny) return 26;
    arm(0, 1);
    Probe *probe = new (std::nothrow) Probe;
    if (!probe || constructed != 1 || reinterpret_cast<unsigned long>(probe) % 128) return 27;
    delete probe;
    if (!finished(0, 2, 2)) return 28;

    // An invalid array bound fails before calling the allocator.
    arm(0, 0);
    int n = -1;
    try { delete[] new int[n]; return 29; }
    catch (const std::bad_array_new_length &) {}
    if (!finished(1, 0, 0)) return 30;

    // Aligned-size rounding cannot wrap into a small successful request.
    std::set_new_handler(clear);
    arm(0, 0);
    try { ::operator new(~0UL, static_cast<std::align_val_t>(128)); return 31; }
    catch (const std::bad_alloc &) {}
    return !finished(1, 0, 3) || std::get_new_handler() ? 32 : 0;
}
#endif
