#include "explicit.h"
int answer() { return 42; }
template int twice<int>(int);
template long twice(long);
template int &identity(int &);
template int from_pointer(const int *);
template int select_value<nullptr>();
template int select_value<answer>();
template struct Box<int>;
