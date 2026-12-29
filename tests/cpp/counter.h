#pragma once
class Counter {
public:
    int current() const { return value; }
    void set(int next);
    int add(int amount = 1);
private:
    int value;
    void adjust(int amount) { value += amount; }
};
int diff(const Counter *a, Counter *b, const Counter *c);
int update_ref(int &target, const int &source);
