#include "virtual.h"
#include <type_traits>

static_assert(sizeof(Source) == 16 && sizeof(Offset) == 16);
static_assert(sizeof(Abstract) == 8 && alignof(Abstract) == 8);
static_assert(std::is_abstract_v<Abstract> && !std::is_abstract_v<Times>);
static_assert(std::is_polymorphic_v<const Offset> && !std::is_polymorphic_v<Offset &>);
static_assert(std::is_final_v<Leaf> && !std::is_final_v<Offset> && !std::is_trivial_v<Source>);

int observed(const Source *s) { return s->read(); }
int calls, events;
Source *once(Source *p) { ++calls; return p; }

struct Start {
    Start() { events = code(); }
    virtual int code() { return 1; }
    ~Start() { events = events * 10 + code(); }
};
struct Stop : Start {
    int first;
    Stop() : first(code()) { events = events * 10 + code(); }
    int code() override { return 2; }
    ~Stop() { events = events * 10 + code(); }
};

int main() {
    Offset obj;
    Source *base = &obj;
    if (inspect(obj) != 14 || from_library() != 14) return 1;
    if (obj.read() != 21 || base->read() != 5) return 2;
    if (base->Source::read(1) != 6 || base->through_this() != 13) return 3;
    if (once(base)->read(4) != 16 || calls != 1) return 4;
    Leaf leaf{};
    if (inspect(leaf) != 28 || leaf.through_this() != 26) return 5;
    Times times;
    if (invoke(times) != 42) return 6;
    Offset copy = obj;
    if (inspect(copy) != 14) return 7;
    Source slice = obj;
    if (observed(&slice) != 7) return 8;
    slice.n = 10;
    *base = slice;
    if (observed(base) != 19 || obj.extra != 7) return 9;
    {
        Stop s;
        if (s.first != 2 || events != 12) return 10;
    }
    if (events != 1221) return 11;
    Object object;
    if (!identity(object) || object.address(false)->tag != 41) return 12;
    ++object.self().tag;
    if (object.tag != 42) return 13;
    Forward<Times> f;
    static_assert(std::is_final_v<Forward<Times>>);
    if (invoke(f) != 43) return 14;
    return 0;
}
