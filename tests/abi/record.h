#pragma once
struct Cell {
    char tag;
    int value;
    Cell *next;
    int data[3];
};

extern Cell root;
extern int numbers[4];
int sum(int values[], int n);
Cell *advance(Cell *p, int distance);
int distance(int *first, int *last);
extern "C" int inspect(char, int, int, int, char, int, Cell *);
