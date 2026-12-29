#pragma once
struct Left { double weight; };
struct Right {
    using Index = int;
    static constexpr int unit = 2;
    int value;
    int read() const;
    void add(int n);
};
struct Both : public Left, Right {
    int extra;
    int total() const;
};
struct More : Both { long tail; };
Right *right_of(Both *p);
Right &right_ref(Both &p);
Both *whole(Right *p);
Right slice(Both b);
Both shift(Both b, int n);
More update(More m);
int take_right(Right r);
int select_base(const Right &r);
int select_base(const Both &b);
