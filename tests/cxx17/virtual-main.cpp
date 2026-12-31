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
    constexpr ConstantPair from_client(21);
    if (from_constant()->right() != 42 || via_constant(from_client) != 23) return 27;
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
    static_assert(sizeof(Combined) == 32 && sizeof(Nested) == 40);
    static_assert(std::is_abstract_v<Channel> && !std::is_abstract_v<Combined>);
    Combined full;
    Key *key = &full;
    Channel *channel = &full;
    if ((void *)key != (void *)&full || (char *)channel - (char *)&full != 16) return 15;
    if (key_value(key) != 26 || channel_value(channel) != 26 || !check_packet(channel)) return 16;
    if (full.Channel::common() != 5 || full.Key::common() != 3) return 17;
    ChannelOp op = &Channel::common;
    CombinedOp adjusted = op;
    if (through_member(full, adjusted) != 26 || through_member(full, &Combined::common) != 26) return 18;
    More more;
    if (channel_value(&more) != 22 || !check_packet(&more) || from_secondary() != 22) return 19;
    Combined sliced = more;
    if (channel_value(&sliced) != 26 || key_value(&sliced) != 26) return 20;
    Nested nested;
    if (key_value(&nested) != 26 || channel_value(&nested) != 26 || !check_packet(&nested)) return 21;
    Introduce intro;
    intro.a = 35;
    if (intro.data() != 42 || sizeof(Introduce) != 40) return 22;
    RowReader rows;
    if (!read_base(rows, &rows.row) || !read_row(rows, &rows.row)) return 23;
    RichReader rich;
    if (!read_base(rich, &rich.rich) || !read_row(rich, &rich.rich)) return 24;
    if (&rich.ref() != &rich.rich || rich.read(1,2,3,4,5,6,7,2.5) != &rich.rich) return 25;
    Panel panel;
    if (!check_side(&panel) || &panel.view() != &panel || panel.probe(1,2,3,4,5,6) != &panel) return 26;
    return 0;
}
