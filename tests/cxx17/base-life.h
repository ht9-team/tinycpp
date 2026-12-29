#pragma once
extern long events;
void note(int n);
struct FirstBase {
    int first;
    FirstBase(int n = 1);
    ~FirstBase();
};
struct SecondBase {
    int second;
    SecondBase(int n = 2);
    ~SecondBase();
};
struct EmptyBase {
    EmptyBase();
    ~EmptyBase();
};
