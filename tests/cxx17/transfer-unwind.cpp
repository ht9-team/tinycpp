// Default construction numbers the base 1, the leading member 2, the
// nested array 3 and 4, the nested tail 5 and the final member 6.
int serial, live, errors, completed, attempts, operation, failure;
unsigned long order;
struct Part;
Part *built[7];

void begin_transfer(int kind, int stop) {
    attempts = completed = 0;
    order = 0;
    operation = kind;
    failure = stop;
}

struct Part {
    Part *self;
    int id;
    bool transferred;
    Part() : self(this), id(++serial), transferred(false) { ++live; }
    void visit(const Part &source, int kind) {
        ++attempts;
        if (kind != operation || source.self != &source || this == &source ||
            source.id != attempts || self != this) ++errors;
        if (source.id == failure) throw kind * 10 + failure;
    }
    void ready() {
        if (id < 1 || id > 6 || built[id]) ++errors;
        else built[id] = this;
        ++live;
    }
    Part(const Part &source) : self(this), id(source.id), transferred(true) {
        visit(source, 1);
        ready();
    }
    Part(Part &&source) : self(this), id(source.id), transferred(true) {
        visit(source, 2);
        ready();
    }
    Part &operator=(const Part &source) { visit(source, 3); id = source.id; return *this; }
    Part &operator=(Part &&source) { visit(source, 4); id = source.id; return *this; }
    ~Part() {
        if (self != this) ++errors;
        if (transferred) {
            if (id < 1 || id > 6 || built[id] != this) ++errors;
            else built[id] = nullptr;
            order = order * 10 + id;
        }
        --live;
    }
};

struct Group { Part items[2]; Part tail; };
alignas(16) unsigned char area[512];
struct Implicit : Part {
    Part first;
    Group group;
    Part last;
    static void *operator new(unsigned long n) {
        if (n > sizeof(area)) __builtin_abort();
        return area;
    }
    static void operator delete(void *p) noexcept {
        // The prefix must be gone before its storage is returned.
        if (p != area || live != 6) ++errors;
        order = order * 10 + 7;
    }
};
struct Defaulted : Part {
    Part first;
    Group group;
    Part last;
    Defaulted() = default;
    Defaulted(const Defaulted &) = default;
    Defaulted(Defaulted &&) = default;
    Defaulted &operator=(const Defaulted &) = default;
    Defaulted &operator=(Defaulted &&) = default;
    ~Defaulted() { ++completed; }
};

bool recovered(int code, unsigned long expected, int survivors = 6) {
    if (errors || completed || live != survivors || order != expected ||
        attempts != failure || code != operation * 10 + failure) return false;
    for (int i = 1; i <= 6; ++i) if (built[i]) return false;
    return true;
}

int implicit_cases() {
    Implicit source;
    if (live != 6 || serial != 6) return 1;
    unsigned long prefix[6] = {0, 1, 21, 321, 4321, 54321};
    for (int stop = 1; stop <= 6; ++stop) {
        begin_transfer(1, stop);
        try { Implicit copy(source); return 2; }
        catch (int code) { if (!recovered(code, prefix[stop - 1])) return 2 + stop; }
    }
    begin_transfer(2, 4);
    try { Implicit moved(static_cast<Implicit &&>(source)); return 9; }
    catch (int code) { if (!recovered(code, 321)) return 10; }

    begin_transfer(1, 4);
    try { Implicit *p = new Implicit(source); delete p; return 11; }
    catch (int code) { if (!recovered(code, 3217)) return 12; }
    // A C++17 prvalue uses the final destination throughout rollback.
    begin_transfer(1, 6);
    try { Implicit *p = new Implicit(Implicit(source)); delete p; return 13; }
    catch (int code) { if (!recovered(code, 543217)) return 14; }
    begin_transfer(1, 5);
    try { throw source; }
    catch (int code) { if (!recovered(code, 4321)) return 15; }
    catch (...) { return 16; }
    begin_transfer(1, 4);
    try { throw Implicit(source); }
    catch (int code) { if (!recovered(code, 321)) return 17; }
    catch (...) { return 18; }

    begin_transfer(1, 0);
    { Implicit copy(source); if (live != 12 || order || attempts != 6) return 19; }
    return errors || live != 6 || order != 654321 ? 20 : 0;
}

int defaulted_cases() {
    serial = 0;
    Defaulted source;
    if (live != 6 || serial != 6) return 21;
    begin_transfer(1, 4);
    try { Defaulted copy(source); return 22; }
    catch (int code) { if (!recovered(code, 321)) return 23; }
    begin_transfer(2, 6);
    try { Defaulted moved(static_cast<Defaulted &&>(source)); return 24; }
    catch (int code) { if (!recovered(code, 54321)) return 25; }
    begin_transfer(2, 5);
    try { Defaulted *p = new Defaulted(static_cast<Defaulted &&>(source)); delete p; return 26; }
    catch (int code) { if (!recovered(code, 4321)) return 27; }
    begin_transfer(2, 4);
    try { throw static_cast<Defaulted &&>(source); }
    catch (int code) { if (!recovered(code, 321)) return 28; }
    catch (...) { return 29; }

    // Both objects are already alive during assignment. Neither a failed
    // assignment nor an earlier successful one ends a subobject lifetime.
    serial = 0;
    Defaulted target;
    begin_transfer(3, 4);
    try { target = source; return 30; }
    catch (int code) { if (!recovered(code, 0, 12)) return 31; }
    begin_transfer(4, 5);
    try { target = static_cast<Defaulted &&>(source); return 32; }
    catch (int code) { if (!recovered(code, 0, 12)) return 33; }
    return 0;
}

int main() {
    int result = implicit_cases();
    if (result) return result;
    if (live || errors) return 34;
    result = defaulted_cases();
    if (result) return result;
    return live || errors || completed != 2 ? 35 : 0;
}
