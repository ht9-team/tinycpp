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

// The second base has non-zero displacement. Access does not change layout.
class Enclosed : public Left, Right {
public:
    Enclosed(int n);
    Right *address();
    static Enclosed *recover(Right *p);
    int inspect() const;
    friend int edit(Enclosed &e);
};
struct Middle : protected Right {
    Middle(int n) : Right{n} {}
};
struct Last : Middle {
    Last(int n) : Middle(n) {}
    Right &expose();
    int read_twice() const;
};
