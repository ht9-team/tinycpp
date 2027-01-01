#include "exception-aligned.h"

#ifdef TCPP_TRACK_EXCEPTION_STORAGE
// Each fresh cell is zero-filled and deliberately displaced by 16 bytes.
// Check both boundaries and accept only the actual start of the allocation.
alignas(4096) unsigned char cells[8][12288];
unsigned long lengths[8];
int requests, releases, ordinary;
extern "C" void *calloc(unsigned long count, unsigned long bytes) {
    if (count != 1 || !bytes || bytes > sizeof(cells[0]) - 32 || requests >= 8)
        __builtin_abort();
    if (bytes == sizeof(int) + 32) ++ordinary;
    int i = requests++;
    lengths[i] = bytes;
    cells[i][15] = 17;
    cells[i][16 + bytes] = 42;
    return cells[i] + 16;
}
extern "C" void free(void *p) {
    if (!p) return;
    for (int i = 0; i < requests; ++i) {
        if (p != (void *)(cells[i] + 16)) continue;
        if (!lengths[i] || cells[i][15] != 17 || cells[i][16 + lengths[i]] != 42)
            __builtin_abort();
        lengths[i] = 0;
        ++releases;
        return;
    }
    __builtin_abort();
}
#endif

int main() {
    const Fault *seen = nullptr;
    try {
        try { raise_fault(41); return 1; }
        catch (Report &part) {
            if (part.code != 41 || live != 1 || parts != 1) return 2;
            ++part.code;
            // The nested handler ends while the outer handler still owns
            // the same complete object, reached first via its second base.
            try { throw; }
            catch (const Fault &f) {
                if (f.tag != 17 || f.code != 42 || f.self != &f ||
                    static_cast<const Report *>(&f) != &part || (const void *)&f == (const void *)&part)
                    return 3;
#ifdef TCPP_CHECK_EXCEPTION_ALIGNMENT
                if (reinterpret_cast<unsigned long>(&f) % 4096 ||
                    reinterpret_cast<unsigned long>(&part) % 64) return 4;
#endif
                seen = &f;
            }
            if (live != 1 || parts != 1 || dropped) return 5;
            throw;
        }
    } catch (const Fault &f) {
        if (seen != &f || f.code != 42 || dropped) return 6;
    }
    if (live || parts || wrong || dropped != 1) return 7;
    {
        Fault source(42);
        try {
            try { raise_copy(source); return 8; }
            catch (Fault value) {
                if (value.self != &value || value.code != 42 || live != 3 ||
                    parts != 3 || copies != 2 || reinterpret_cast<unsigned long>(&value) % 4096)
                    return 9;
                value.code = 0;
                throw;
            }
        } catch (const Fault &f) {
            if (f.code != 42 || f.self != &f || &f == &source || live != 2 || parts != 2)
                return 10;
        }
        if (live != 1 || parts != 1 || wrong || dropped != 3) return 11;
        source.code = -1;
        try { raise_copy(source); return 12; }
        catch (int n) { if (n != 72 || live != 1 || parts != 1 || dropped != 3) return 13; }
    }
    try { raise_fault(-1); return 14; }
    catch (int n) { if (n != 71) return 15; }
    if (live || parts || wrong || dropped != 4 || copies != 2) return 16;
    try { raise_note(); return 17; }
    catch (Note n) {
        if (n.code != 23 || reinterpret_cast<unsigned long>(&n) % 32) return 18;
    }
    try { raise_message(); return 19; }
    catch (const Message &m) {
        if (m.tag != 17 || m.code != 42) return 20;
#ifdef TCPP_CHECK_EXCEPTION_ALIGNMENT
        if (reinterpret_cast<unsigned long>(&m) % 128 ||
            reinterpret_cast<unsigned long>(&m.code) % 128) return 21;
#endif
    }
#ifdef TCPP_TRACK_EXCEPTION_STORAGE
    // Four complete or failed Fault initializations, two int exceptions,
    // one Note and one Message. Rethrows reuse the active allocation.
    if (requests != 8 || releases != 8 || ordinary != 2) return 22;
#endif
    return 0;
}
