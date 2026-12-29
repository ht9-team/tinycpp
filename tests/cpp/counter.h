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
