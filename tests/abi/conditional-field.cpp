#include <type_traits>

struct SmallField { unsigned code : 5; };

int main() {
    SmallField field = {31};
    if (field.code != 31) return 1;
    auto selected = field.code != 0 ? field.code : -1;
    if (selected != 31) return 2;
    auto absent = field.code == 0 ? field.code : -1;
    auto reversed = field.code != 0 ? -1 : field.code;
    if ((long)absent != (long)reversed) return 3;
    if (std::is_same_v<decltype(absent), int> && (long)absent == -1) return 0;
    // Give the exact unsigned result of a reference compiler its own status.
    if (std::is_same_v<decltype(absent), unsigned> && (long)absent == 4294967295L) return 6;
    return 4;
}
