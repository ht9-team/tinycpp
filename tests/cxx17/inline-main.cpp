#include "inline.h"
int main() {
    static_assert(scale(2) == 6);
    Reader r;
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
