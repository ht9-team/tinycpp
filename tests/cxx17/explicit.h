template<class U> U twice(U);
template<class V> V &identity(V &);
template<class X> X from_pointer(const X *);
template<int (*Callback)()> int select_value();
int answer();
template<class T> struct Box {
    T value;
    T get() const { return value; }
};
