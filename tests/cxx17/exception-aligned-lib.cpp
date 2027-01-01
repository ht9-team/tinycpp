#include "exception-aligned.h"

int live, parts, copies, dropped, wrong;
Lifetime::Lifetime() { ++parts; }
Lifetime::~Lifetime() { --parts; }

static void inspect(const Fault *p) {
    if (p->self != p) ++wrong;
#ifdef TCPP_CHECK_EXCEPTION_ALIGNMENT
    if (reinterpret_cast<unsigned long>(p) % 4096 ||
        reinterpret_cast<unsigned long>(&p->code) % 64) ++wrong;
#endif
}

Fault::Fault(int n) : self(this) {
    tag = 17;
    code = n;
    inspect(this);
    if (n < 0) throw 71;
    ++live;
}
Fault::Fault(const Fault &other) : self(this) {
    tag = other.tag;
    code = other.code;
    inspect(this);
    if (code < 0) throw 72;
    ++copies;
    ++live;
}
Fault::~Fault() {
    inspect(this);
    --live;
    ++dropped;
}

void raise_fault(int n) { throw Fault(n); }
void raise_copy(const Fault &source) { throw source; }
void raise_note() { throw Note{23}; }
void raise_message() { throw Message{17, 42}; }
