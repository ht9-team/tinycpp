#pragma once
extern int attempts, stopped, destroyed, live, ready;
struct Item {
    int id;
    Item();
    ~Item();
};
void make_grid(int rows);
void make_one();
void nested_failure();
void make_invalid(int count);
