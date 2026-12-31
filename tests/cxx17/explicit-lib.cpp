#include "explicit.h"
int answer() { return 42; }
template<class T> T twice(T value) { return value + value; }
template<class T> T &identity(T &value) { return value; }
template<class T> T from_pointer(const T *value) { return *value; }
template<int (*F)()> int select_value() {
    if constexpr (F) return F();
    else return 7;
}

template int twice<int>(int);
template long twice(long);
template int &identity(int &);
template int from_pointer(const int *);
template int select_value<nullptr>();
template int select_value<answer>();
template struct Box<int>;
template int Select<int>::pick<int>(const int &) &;
template int Select<int>::pick<int>(const int &) const &;
template int Select<int>::pick<int>(const int &) &&;
template int Select<int>::add<21>(int);
template int Select<int>::rank<int>(int) const;
template int Select<int>::rank<int>(int *) const;
template int Select<int>::get() const &;
template int Select<int>::get() &&;
template int Select<int>::bonus(int);
