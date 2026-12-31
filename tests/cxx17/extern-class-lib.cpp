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

template<class U> Parcel<U>::Parcel(U n, U *p) : data(n), output(p) {}
template<class U> Parcel<U>::~Parcel() { *output = data; }
template<class U> U &Parcel<U>::operator[](int) { return data; }
template<class U> auto Parcel<U>::read() const -> U { return data; }
template Parcel<int>::Parcel(int, int *);
template Parcel<int>::~Parcel();
template int &Parcel<int>::operator[](int);
template int Parcel<int>::read() const;
