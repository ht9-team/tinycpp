template<class> struct Reader;
class Record {
    template<class> friend struct Reader;
    template<class> friend class Later;
    int value = 40;
protected:
    int step = 2;
};
struct Left : virtual Record {};
struct Right : virtual Record {};
struct Pair : Left, Right {};
template<class T> struct Reader {
    static int read(const Record &r) { return r.value + r.step; }
};
template<class T> struct Reader<T *> {
    static int read(Pair &p) { return p.value + p.step; }
};
template<> struct Reader<long> {
    static int read(Record &r) { return [&r]() { return r.value + r.step; }(); }
};
template<class T> class Later {
public:
    static int read(Record &r) { return r.value + r.step; }
};
int main() {
    Record r;
    Pair pair;
    if (Reader<int>::read(r) != 42 || Reader<int *>::read(pair) != 42) return 1;
    if (Reader<long>::read(r) != 42 || Later<int>::read(r) != 42) return 2;
    return 0;
}
