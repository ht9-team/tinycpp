#include "explicit.h"
extern template int twice(int);
extern template long twice<long>(long);
extern template int &identity<int>(int &);
extern template int from_pointer<int>(const int *);
extern template int select_value<nullptr>();
extern template int select_value<&answer>();

int main() {
    int n = 20;
    identity(n) += 1;
    if (twice(n) != 42 || twice(21L) != 42) return 1;
    if (from_pointer(&n) != 21) return 2;
    if (select_value<nullptr>() != 7 || select_value<answer>() != 42) return 3;
    Box<int> box{42};
    return box.get() != 42;
}
