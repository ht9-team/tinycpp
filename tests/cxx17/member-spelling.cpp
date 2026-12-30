namespace sample {
int value = 11;
template<class T> void swap(T &a, T &b) {
    T tmp = a;
    a = b;
    b = tmp;
}
template<class T> struct Box {
    T value;
    explicit Box(T x) : value(x) {}
    void swap(Box &other) { sample::swap(value, other.value); }
    void exchange(Box &other) { swap(other); }
    int sum() const { return value + sample::value; }
};
int find(int x) { return x + 1; }
struct Index {
    int find(int x);
};
int Index::find(int x) { return sample::find(x) + 2; }
int query(Index &i) { return i.find(5); }
}

int main() {
    sample::Box<int> a(2), b(7);
    a.swap(b);
    if (a.sum() != 18 || b.value != 2) return 1;
    b.exchange(a);
    if (a.value != 2 || b.sum() != 18 || sample::value != 11) return 2;
    sample::Index i;
    return sample::query(i) != 8 || i.find(7) != 10;
}
