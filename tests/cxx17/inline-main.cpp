#include "inline.h"
int main() {
    static_assert(scale(2) == 6);
    Reader r;
    static_assert(Reader::limits[0] + Reader::limits[1] == 42 && Reader::limits[3] == 0);
    if (r.limits != other_limits() || other_limits()[2] != 42) return 3;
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
