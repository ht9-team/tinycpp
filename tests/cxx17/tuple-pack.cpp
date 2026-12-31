namespace rows {
template<class... T> struct Row { int x, y; };
int calls;
template<int I, class... T> int &get(Row<T...> &r) {
    calls = calls * 10 + I + 1;
    if (I == 0) return r.y;
    return r.x;
}
}
namespace std {
template<class> struct tuple_size;
template<unsigned long, class> struct tuple_element;
template<class... T> struct tuple_size<rows::Row<T...>> {
    static constexpr int value = sizeof...(T);
};
template<class H, class... T> struct tuple_element<0,rows::Row<H,T...>> { using type = H; };
template<class A, class B> struct tuple_element<1,rows::Row<A,B>> { using type = B; };
}
int main() {
    rows::Row<int,int> r{20,21};
    auto &[a,b] = r;
    if (rows::calls != 12 || &a != &r.y || &b != &r.x) return 1;
    ++a;
    return rows::get<0>(r) + b != 42 || rows::calls != 121;
}
