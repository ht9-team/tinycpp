#include "static-template.h"

static bool isolated(Counter here, Counter there) {
    return here != there && here(11) == 11 && there(31) == 31 &&
           here(9) == 20 && there(11) == 42;
}

int main() {
    Counter local = &counters::local<int>;
    Counter other = library_local();
    if (!isolated(local, other)) return 1;
    if (other != library_local() || counters::local(1) != 21 || other(1) != 43) return 2;
    if (counters::local(5L) != 5 || local(0) != 21) return 3;
    if (!isolated(&counters::declared<int>, library_declared())) return 4;

    // The guard and the object are both private to the translation unit.
    Counter seeded = &counters::seeded<int>;
    Counter remote = library_seeded();
    if (seeded == remote || seeded(10) != 11 || remote(40) != 41) return 5;
    if (seeded(99) != 12 || remote(99) != 42) return 6;

    // A direct generic lambda call reads the state updated via its pointer.
    Counter callback = &counters::callback<int>;
    Counter peer = library_callback();
    if (!isolated(callback, peer) || callback(0) != 20 || peer(0) != 42) return 7;

    Counter shared = &counters::shared<int>;
    if (shared != library_shared() || shared(20) != 20) return 8;
    if (library_update(22) != 42 || counters::shared(0) != 42) return 9;
    if (counters::before_definition(0) != 20 || library_before() != 42) return 10;
    if (!isolated(&counters::special<int>, library_special())) return 11;
    if (!isolated(&hidden<int>, library_hidden())) return 12;
    if (library_cell() == &counters::cell<int>) return 13;
    counters::cell<int> = 22;
    *library_cell() = 20;
    if (*library_cell() + counters::cell<int> != 42) return 14;
    initial = 40;
    if (imported(2) != 42) return 15;
    return 42;
}
