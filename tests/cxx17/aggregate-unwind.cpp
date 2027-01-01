int attempts, failure, live, errors, supplied, bodies, complete;
int allocations, releases;
unsigned long order, at_release;

void reset(int stop) {
    if (live) ++errors;
    attempts = supplied = bodies = complete = 0;
    allocations = releases = 0;
    order = at_release = 0;
    failure = stop;
}
void mark(int digit) noexcept { order = order * 10 + digit; }
struct Item {
    Item *self;
    int id;
    Item(int expected = 0) : self(this), id(++attempts) {
        if (expected) {
            ++supplied;
            if (expected != id) ++errors;
        }
        if (id == failure) throw 100 + id;
        ++live;
    }
    ~Item() {
        if (self != this || !live) ++errors;
        --live;
        mark(id);
    }
};
bool recovered(int code, unsigned long expected, int explicit_count = 0) {
    return !errors && !live && attempts == failure && code == 100 + failure &&
           supplied == explicit_count && order == expected;
}

struct Implicit : Item { Item pair[2]; Item last; };
struct Record { Item head; Item pair[2]; Item last; };
struct Passive { ~Passive() { mark(7); } };
struct WithPassive { Passive first; Item last; };
struct Owner : Item {
    Item members[3];
    Item last;
    Owner() {
        ++bodies;
        if (failure < 0) throw 42;
    }
    ~Owner() { ++complete; mark(8); }
};

alignas(16) unsigned char storage[512];
struct Row {
    Item pair[2];
    Item last;
    ~Row() { ++complete; mark(9); }
    static void *operator new[](unsigned long n) {
        if (n > sizeof(storage)) __builtin_abort();
        ++allocations;
        return storage;
    }
    static void operator delete[](void *p) noexcept {
        if (p != storage || live) ++errors;
        ++releases;
        at_release = order;
    }
};

int main() {
    reset(4);
    try { Item local[5]; return 1; }
    catch (int code) { if (!recovered(code, 321)) return 2; }
    reset(5);
    try { Item grid[2][3]; return 3; }
    catch (int code) { if (!recovered(code, 4321)) return 4; }
    reset(3);
    try { Implicit value; return 5; }
    catch (int code) { if (!recovered(code, 21)) return 6; }
    // A trivially initialized member can still need destruction.
    reset(1);
    try { WithPassive value; return 7; }
    catch (int code) { if (!recovered(code, 7)) return 8; }

    // Fail first in the explicit prefix, then in the omitted suffix.
    reset(2);
    try { Item list[4] = {{1}, {2}, {3}}; return 9; }
    catch (int code) { if (!recovered(code, 1, 2)) return 10; }
    reset(4);
    try { Item list[5] = {{1}, {2}}; return 11; }
    catch (int code) { if (!recovered(code, 321, 2)) return 12; }
    reset(4);
    try { Record value = {{1}, {{2}}}; return 13; }
    catch (int code) { if (!recovered(code, 321, 2)) return 14; }

    reset(4);
    try { Owner value; return 15; }
    catch (int code) { if (!recovered(code, 321) || bodies || complete) return 16; }
    // The constructor's own unwind path now owns every completed member.
    reset(-1);
    try { Owner value; return 17; }
    catch (int code) {
        if (code != 42 || attempts != 5 || bodies != 1 || complete ||
            errors || live || order != 54321) return 18;
    }
    reset(0);
    { Owner value; if (live != 5 || order) return 19; }
    if (errors || live || bodies != 1 || complete != 1 || order != 854321) return 20;

    // The third row loses its partial pair first. Only the preceding
    // complete rows emit 9, and deallocation must see the entire trace.
    reset(8);
    try { Row *rows = new Row[3]; delete[] rows; return 21; }
    catch (int code) {
        if (!recovered(code, 796549321) || complete != 2 || allocations != 1 ||
            releases != 1 || at_release != order) return 22;
    }
    reset(9);
    try { Row *rows = new Row[3]; delete[] rows; return 23; }
    catch (int code) {
        if (!recovered(code, 8796549321UL) || complete != 2 || allocations != 1 ||
            releases != 1 || at_release != order) return 24;
    }
    reset(0);
    Row *rows = new Row[2];
    if (live != 6 || order || complete || releases) return 25;
    delete[] rows;
    if (errors || live || complete != 2 || order != 96549321 ||
        allocations != 1 || releases != 1 || at_release != order) return 26;
    return 0;
}
