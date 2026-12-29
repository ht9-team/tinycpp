template<class X> int shared(X);
template<class X> int shared(X *);
extern template int shared<int>(int);
extern template int shared<int>(int *);
int main() {
    int n = 20;
    return shared(&n) + shared(n) != 42;
}
