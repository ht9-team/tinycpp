#include "destructor-try.h"

// Positive results are int exceptions, negative results are OtherError.
// The handler appends 7 on entry and its own local appends 8 on exit.
static bool check(int fault, Handling action, bool early, int expected,
                  unsigned long order, int caught) {
    int result = 0;
    try { destroy_subject(fault, action, early); }
    catch (int n) { result = n; }
    catch (const OtherError &error) { result = -error.value; }
    catch (...) { return false; }
    return result == expected && events == order && received == caught &&
           before_handler == (caught ? order / 100 : 0);
}

int main() {
    // Normal flow handles 9 in the nested try. An early return skips it.
    if (!check(0, FallThrough, false, 0, 6954321, 0)) return 1;
    if (!check(0, FallThrough, true, 0, 654321, 0)) return 2;

    // Both forms of rethrow must preserve the change through int&.
    if (!check(6, FallThrough, false, 206, 65432178, 106)) return 3;
    if (!check(6, Consume, false, 0, 65432178, 106)) return 4;
    if (!check(6, Propagate, false, 206, 65432178, 106)) return 5;
    if (!check(6, Translate, false, -1206, 65432178, 106)) return 6;
    if (!check(9, Consume, false, -109, 654321, 0)) return 7;

    // A failure during normal destruction must finish the remaining
    // subobjects exactly once, before entering the function handler.
    if (!check(4, FallThrough, false, 204, 695432178, 104)) return 8;
    if (!check(3, Consume, false, 0, 695432178, 103)) return 9;
    if (!check(2, FallThrough, true, 202, 65432178, 102)) return 10;
    if (!check(1, Propagate, false, 201, 695432178, 101)) return 11;
    if (!check(5, Consume, false, 0, 695432178, 105)) return 12;

    swallow_default();
    if (events != 67) return 13;
    return 0;
}
