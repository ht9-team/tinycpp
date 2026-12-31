#pragma once
template<int Offset, class... T> int weight(T... values) {
    static int previous;
    previous += Offset + (0 + ... + values);
    return previous;
}
int add_sample(int a, long b);
