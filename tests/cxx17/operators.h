#pragma once
struct Number {
    int value;
    int operator+() const;
    int operator-() const;
    int operator+(int n) &&;
    int operator*(int n) const;
    int &operator*();
    Number &operator+=(int n);
    Number &operator=(int n);
    bool operator!() const;
    bool operator==(const Number &other) const;
};
int operator+(const Number &n, int offset);
int operator+(int offset, const Number &n);
Number operator-(const Number &n, const Number &other);
int operator~(const Number &n);
int operator<<(const Number &n, int shift);
int operator++(Number &n, int);
Number &operator++(Number &n);
struct Handle {
    Number *ptr;
    Number *operator->() const;
};
struct Wrapper {
    Handle handle;
    Handle operator->() const;
};
