#include "virtual.h"

int inspect(const Source &s) {
    Triple r = s.wide(1, 2, 3, 4, 5, 6);
    if (r.a != 8 || r.b != 14 || r.c != 11) return -1;
    return s.read();
}
int invoke(const Abstract &a) { return a.apply(14); }
int from_library() {
    Offset obj;
    return observed(&obj);
}

bool identity(Identity &value) {
    return value.address(true) == nullptr && value.address(false) == &value && &value.self() == &value;
}
