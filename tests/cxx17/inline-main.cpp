#include "inline.h"
int main() {
    static_assert(scale(2) == 6);
    Reader r;
    static_assert(*upper == 42 && upper - &bounds.high == 0);
    if (other_upper() != &bounds.high || upper != other_upper() || *upper != 42) return 5;
    static_assert(Reader::limits[0] + Reader::limits[1] == 42 && Reader::limits[3] == 0);
    if (r.limits != other_limits() || other_limits()[2] != 42) return 3;
    static_assert(*third_limit == 42 && third_limit - Reader::limits == 2);
    if (other_third() != r.limits + 2 || third_limit != other_third()) return 4;
    if (&shared_value != other_address() || other_increment() != 5) return 1;
    if (increment() != 6 || *other_address() != 6 || r.read() != 6) return 2;
    [[maybe_unused]] int saved = shared_value;
    int count = 0;
    switch (shared_value) {
        case 6: ++count; [[fallthrough]];
        case 7: ++count; [[fallthrough, custom::tag(1, 2)]];
        default: ++count;
    }
    return count != 3 || scale(shared_value) != 18;
}
