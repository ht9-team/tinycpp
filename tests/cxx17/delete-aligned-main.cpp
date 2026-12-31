#include "delete-aligned.h"

int evaluations;
View *once(View *p) { ++evaluations; return p; }
void discard(View *p) { ::delete once(p); }

int main() {
    discard(nullptr);
    if (evaluations != 1 || plain_out || aligned_out || member_out || errors) return 1;
    for (int i = 0; i < 4; ++i) {
        bool wide = i % 2 != 0;
        trace = 0;
        fail_destruction = i == 1;
        View *p = acquire(wide);
        if (!p || (void *)p == complete || dynamic_cast<void *>(p) != complete) return 2;
        if (fail_destruction) {
            try { discard(p); return 3; }
            catch (int n) { if (n != 42) return 4; }
        } else discard(p);
        if (complete || errors || member_out || evaluations != i + 2) return 5;
        if (trace != (wide ? 421 : 321) || plain_in != plain_out || aligned_in != aligned_out)
            return 6;
    }
    return plain_out != 2 || aligned_out != 2;
}
