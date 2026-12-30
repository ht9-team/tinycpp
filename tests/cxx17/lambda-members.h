#ifndef TINYCPP_LAMBDA_MEMBERS_H
#define TINYCPP_LAMBDA_MEMBERS_H

using Hook = int (*)(int);
template<class T> struct Pipeline {
    static T (*apply)(T);
    static Hook add;
    static T total;
    static int unused;
};

template<class V> V (*Pipeline<V>::apply)(V) = [](V n) { return n + n; };
template<class V> Hook Pipeline<V>::add = [](auto n) { return n + 2; };
template<class V> V Pipeline<V>::total = 1;
// Instantiating Pipeline<int> alone must not request this definition.
template<class V> int Pipeline<V>::unused = V::missing;

Hook *other_slot();
int update_total(int x);
int run_hook(int x);
#endif
