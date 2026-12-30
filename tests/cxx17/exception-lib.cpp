#include "exception.h"
int events;
int check(bool ok) {
    Guard inner(3);
    return ok ? 42 : throw 40;
}
int through_call() {
    Guard middle(2);
    return 2 + check(false);
}
void repeat_throw() { throw; }
void raise_case(int kind, Problem *object) {
    if (kind == 1) throw 1.25;
    if (kind == 2) throw Error::failed;
    if (kind == 3) throw *object;
    if (kind == 4) throw object;
    if (kind == 5) throw nullptr;
    if (kind == 6) {
        Secret value{};
        throw value;
    }
    if (kind == 7) {
        Ambiguous value{};
        throw value;
    }
    if (kind == 8) throw "text";
    throw check(false);
}
