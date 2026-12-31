#pragma once
template<int Offset, class... T> int weight(T... values) {
    static int previous;
    previous += Offset + (0 + ... + values);
    return previous;
}
int add_sample(int a, long b);

template<int... I> struct Factors {};
template<int... I, class... T> int weighted(Factors<I...>, T... x) {
    static int previous;
    previous += (0 + ... + (I * x));
    return previous;
}
int add_weighted(int a, long b);
