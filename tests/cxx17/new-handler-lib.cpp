#ifndef TCPP_TRACK_NEW_HANDLER
#include <new>

std::new_handler library_get() noexcept { return std::get_new_handler(); }
std::new_handler library_set(std::new_handler next) noexcept {
    return std::set_new_handler(next);
}
#else
// This translation unit uses only implicit allocation declarations.
// The handler installed by the other object must still govern each retry.
int *library_scalar(int &side) { return new int(++side); }
int *library_array(int &side) { return new int[3]{++side, 40}; }

struct alignas(128) Line { int value; };
bool library_lines() {
    Line *p = new Line[2]();
    bool ok = reinterpret_cast<unsigned long>(p) % 128 == 0 &&
              p[0].value == 0 && p[1].value == 0;
    delete[] p;
    return ok;
}
#endif
