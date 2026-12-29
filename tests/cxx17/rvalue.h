#pragma once
struct Cell {
    int value;
    int read() &;
    int read() const &;
    int read() && noexcept;
    int read() const &&;
    int fallback() const &;
    int named() &&;
};
int pick(int &n);
int pick(const int &n);
int pick(int &&n);
int pick(const int &&n);
int combine_refs(int &x, int &&y, int &&z);
int &&transfer(int &n);
int take(Cell &&cell);
