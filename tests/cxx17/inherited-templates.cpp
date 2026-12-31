template<class A> struct Base {
    A value;
    Base() : value(0) {}
    Base(int n) : value(n * 2) {}
    template<class U> Base(U n) : value(n + 1) {}
    template<class U> explicit Base(U *p) : value(*p + 2) {}
};
template<class T> struct Child : Base<T> {
    using Base<T>::Base;
    T next = 1;
};
struct Leaf : Child<int> { using Child<int>::Child; };
struct Local : Child<int> {
    using Child<int>::Child;
    template<class T> Local(T n) : Child<int>(int(n)) {}
};
struct Left {
    int left;
    Left() : left(0) {}
    Left(int n) : left(n) {}
};
struct Right {
    int right;
    Right() : right(0) {}
    Right(long n) : right(n) {}
};
template<class... Bases> struct Join : Bases... { using Bases::Bases...; };
struct Borrow {
    int *address;
    template<class U> Borrow(U &&n) : address(&n) {}
};
struct Ref : Borrow { using Borrow::Borrow; };
struct Lazy {
    Lazy(int) {}
    template<class U> Lazy(U n) { n.missing(); }
};
struct Pick : Lazy { using Lazy::Lazy; };
int main() {
    int n = 40;
    Child<int> a(21), b(41L), c(&n);
    if (a.value != 42 || b.value != 42 || c.value != 42 || c.next != 1) return 1;
    Leaf d = 41L;
    Leaf e(&n);
    if (d.value != 42 || e.value != 42) return 2;
    Local local(21L);
    if (local.value != 42) return 3;
    Join<Left, Right> left(42), right(42L), empty;
    if (left.left != 42 || left.right || right.left || right.right != 42 || empty.left || empty.right) return 4;
    Ref ref(n);
    *ref.address += 2;
    Pick pick(1);
    return n != 42;
}
