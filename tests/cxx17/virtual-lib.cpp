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

int key_value(const Key *p) { return p->common(); }
int channel_value(const Channel *p) { return p->common(); }
int check_packet(const Channel *p) {
    Triple block = p->packet(1, 2, 3, 4, 5, 6);
    return block.a == 14 && block.b == 10 && block.c == 16 && p->scale(2.5) == 27.5;
}
int through_member(const Combined &obj, CombinedOp fn) { return (obj.*fn)(); }
int from_secondary() {
    More obj;
    return channel_value(&obj);
}
bool read_base(Reader &reader, RowBase *expected) {
    return reader.read(1,2,3,4,5,6,7,2.5) == expected && &reader.ref() == expected &&
           reader.read(1,2,3,4,5,6,0,2.5) == nullptr;
}
bool read_row(RowReader &reader, Row *expected) {
    return reader.read(1,2,3,4,5,6,7,2.5) == expected && &reader.ref() == expected &&
           reader.read(1,2,3,4,5,6,7,0.5) == nullptr;
}
bool check_side(Side *side) {
    return side->probe(1,2,3,4,5,6) == side && side->probe(0,2,3,4,5,6) == nullptr &&
           &side->view() == side;
}

constexpr ConstantPair from_library_pair(40);
static_assert(from_library_pair.n == 40);
const ConstantRight *from_constant() { return &from_library_pair; }
int via_constant(const ConstantRight &value) { return value.right(); }
