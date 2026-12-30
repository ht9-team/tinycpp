#include "enum.h"
Status advance(Status s) {
    return s == Status::start ? Status::ok : Status::done;
}
int result(Status s) {
    switch (s) {
        case Status::start: return -1;
        case Status::ok: return 0;
        default: return 7;
    }
}
int result(Code c) { return static_cast<int>(c); }
Flag flip(Flag f) { return f == Flag::high ? Flag::low : Flag::high; }
Switch toggle(Switch s) { return Switch{!static_cast<bool>(s)}; }
