#include <new>

int calls, sequence;
unsigned long bytes;
void *once(void *p) { ++calls; return p; }
struct Stamp {
    int value;
    static void *operator new(unsigned long size, void *where, int tag) noexcept {
        bytes = size;
        sequence = tag;
        return where;
    }
    Stamp(int n) : value(n) { sequence = 10 * sequence + 2; }
};
struct Optional {
    int n;
    void *operator new(unsigned long size, int tag) noexcept { return nullptr; }
    Optional(int x) : n(x) {}
};
struct Value {
    int n;
    template<class... T> Value(T... xs) : n(xs...) {}
};
struct Pair { int x; int y = 23; };
int main() {
    alignas(16) unsigned char buf[64] = {};
    buf[15] = 7;
    buf[16] = 99;
    buf[48] = 9;
    void *p = buf + 16;
    Pair *pair = new (once(p)) Pair();
    if ((void *)pair != p || pair->x != 0 || pair->y != 23 || calls != 1) return 1;
    Stamp *stamp = new (once(p), 1) Stamp(42);
    if (bytes != sizeof(Stamp) || sequence != 12 || stamp->value != 42 || calls != 2) return 2;
    Stamp *bypass = ::new (p) Stamp(19);
    if ((void *)bypass != p || bypass->value != 19 || sequence != 122) return 3;
    int *number = new (p) int{42};
    if (*number != 42 || (void *)number != p || buf[15] != 7 || buf[48] != 9) return 4;
    Value *zeroed = new (p) Value;
    if (zeroed->n != 0) return 6;
    Value *assigned = new (p) Value(42);
    if (assigned->n != 42) return 7;
    int side = 0;
    Optional *absent = new (3) Optional(++side);
    if (absent != nullptr || side != 0) return 5;
    return 0;
}
