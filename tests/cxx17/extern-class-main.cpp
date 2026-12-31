#include "extern-class.h"

// A full specialization already supplies its own definitions.
template<class T> struct Tag { int read() { return T::missing; } };
template<> struct Tag<int> { int read() { return 42; } };
extern template struct Tag<int>;

int main() {
    Ledger<int> book;
    int (*twice)(int) = &Ledger<int>::twice;
    if (twice(21) != 42 || book.local(41L) != 42) return 1;
    if (shared_total() != &Ledger<int>::total) return 2;
    Ledger<int>::total = 20;
    if (book.add(20) != 42 || *shared_total() != 42) return 3;
    Ledger<long> other;
    if (other.add(3) != 5 || Ledger<int>::total != 42) return 4;
    {
        Ticket<int> ticket(40);
        int original = ticket;
        if (original != 40 || ticket(2) != 42 || Storage<int>::count) return 5;
    }
    if (Storage<int>::count != 1) return 6;
    int observed = 0;
    {
        Parcel<int> parcel(40, &observed);
        parcel[0] += 2;
        if (parcel.read() != 42 || observed) return 7;
    }
    if (observed != 42) return 8;
    Code<int> code{42};
    Tag<int> tag;
    return code.get() != 42 || tag.read() != 42;
}
