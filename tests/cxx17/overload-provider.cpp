template<class T> int shared(T *p) { return *p + 2; }
template<class T> int shared(T x) { return x; }
template int shared<int>(int *);
template int shared<int>(int);
