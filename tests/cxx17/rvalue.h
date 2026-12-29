#pragma once
struct Cell { int value; };
int pick(int &n);
int pick(const int &n);
int pick(int &&n);
int pick(const int &&n);
int combine_refs(int &x, int &&y, int &&z);
int &&transfer(int &n);
int take(Cell &&cell);
