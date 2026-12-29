template<class T> T twice(T value) { return value + value; }
template<class T> T &identity(T &value) { return value; }
template<class T> T from_pointer(const T *value) { return *value; }
template<int (*F)()> int select_value() {
    if constexpr (F) return F();
    else return 7;
}
int answer();
template<class T> struct Box {
    T value;
    T get() const { return value; }
};
