#pragma once
extern int events, arguments;
struct Root {
    int data;
    Root(int);
    virtual int id();
    virtual Root *identity(bool);
    virtual Root &ref();
    virtual ~Root();
};
struct Left : virtual public Root {
    int left = data + 1;
    Left();
    int id() override;
    ~Left() override;
};
struct Right : public virtual Root {
    int right = data + 2;
    Right();
    int id() override;
    ~Right() override;
};
struct Join : Left, Right {
    Join();
    int id() override;
    Join *identity(bool) override;
    Join &ref() override;
    ~Join() override;
};
Root *from_left(Left *);
Root *from_right(Right *);
Right *cross(Left *);
int observe(Root *);
