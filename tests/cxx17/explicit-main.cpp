#include "explicit.h"
extern template int twice(int);
extern template long twice<long>(long);
extern template int &identity<int>(int &);
extern template int from_pointer<int>(const int *);
extern template int select_value<nullptr>();
extern template int select_value<&answer>();

extern template int Select<int>::pick<int>(const int &) &;
extern template int Select<int>::pick(const int &) const &;
extern template int Select<int>::pick<int>(const int &) &&;
extern template int Select<int>::add<21>(int);
extern template int Select<int>::rank<int>(int) const;
extern template int Select<int>::rank<int>(int *) const;
extern template int Select<int>::get() const &;
extern template int Select<int>::get() &&;
extern template int Select<int>::bonus(int);
static_assert(Select<int>::bonus(40) == 42);

int main() {
    Select<int> a{40};
    const Select<int> b{44};
    int delta = 2;
    int (*add_two)(int) = &Select<int>::bonus;
    if (add_two(a.value) != 42) return 8;
    if (a.rank(delta) != 42 || b.rank(&delta) != 42) return 6;
    if (a.pick(delta) != 42 || b.pick(delta) != 42 || Select<int>{21}.pick(delta) != 42) return 4;
    if (Select<int>::add<21>(21) != 42 || b.get() != 44 || Select<int>{21}.get() != -21) return 5;
    int (*duplicate)(int) = twice;
    int (Select<int>::*rank)(int *) const = &Select<int>::rank;
    if (duplicate(21) != 42 || (b.*rank)(&delta) != 42) return 7;
    int n = 20;
    identity(n) += 1;
    if (twice(n) != 42 || twice(21L) != 42) return 1;
    if (from_pointer(&n) != 21) return 2;
    if (select_value<nullptr>() != 7 || select_value<answer>() != 42) return 3;
    Box<int> box{42};
    return box.get() != 42;
}
