template<class T, int N> struct Slice {
    T *first;
    Slice(T (&data)[N]) : first(data) {}
    int size() const { return N; }
};
template<class T, int N> int last(const Slice<T, N> &s) {
    return s.first[N - 1];
}
template<class T, int N> struct View {
    int result;
    View(const Slice<T, N> &s) : result(last(s) + N) {}
};
template<int N> struct Tag {};
template<int N> struct Offset {
    int result;
    template<int M> Offset(Tag<M>) : result(N + M) {}
};
template<int K> Offset(Tag<K>) -> Offset<K + 2>;
template<int N = 8> struct Capacity {
    int size() const { return N; }
};

int values[3] = {1, 2, 39};
Slice global(values);
int main() {
    Slice<int, 3> *typed = &global;
    if (typed->first != values || global.size() != 3) return 1;
    View v(global);
    View<int, 3> *view = &v;
    if (view->result != 42) return 2;
    long other[2] = {1, 9};
    Slice s{other};
    if (last(s) != 9 || s.size() != 2) return 3;
    Tag<20> tag;
    Offset x(tag);
    Offset<22> *offset = &x;
    if (offset->result != 42) return 4;
    Capacity capacity;
    Capacity<8> *p = &capacity;
    return p->size() != 8;
}
