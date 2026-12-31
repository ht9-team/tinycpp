#include "extern-class.h"

template struct Ledger<int>;
template<class U> U Storage<U>::count = 0;
template int Storage<int>::count;
template Ticket<int>::Ticket(int);
template Ticket<int>::~Ticket();
template Ticket<int>::operator int() const;
template int Ticket<int>::operator()(int) const;
template union Code<int>;
int *shared_total() { return &Ledger<int>::total; }
