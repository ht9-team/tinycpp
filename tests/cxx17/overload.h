#pragma once
int pick();
int pick(int);
int pick(long);
int pick(long long);
int pick(unsigned);
int pick(char);
int pick(bool);
int pick(int, int);
int indirect(int *);
int indirect(const int *);
int indirect(const void *);
int read_ref(int &);
int read_ref(const int &);
int with_default(int, int = 9);
int with_default(long);
struct Choice {
    int tag;
    Choice();
    Choice(int n);
    Choice(long n);
    int value();
    int value() const;
    int add(int n) const;
    int add(long n) const;
};
