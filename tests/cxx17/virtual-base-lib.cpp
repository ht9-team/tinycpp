#include "virtual-base.h"
int events, arguments;
int input(int n) { ++arguments; return n; }
int observe(Root *p) { return p->id(); }
void record(Root *p) { events = events * 10 + observe(p); }
Root::Root(int n) : data(n) { record(this); }
int Root::id() { return 1; }
Root *Root::identity(bool valid) { return valid ? this : nullptr; }
Root &Root::ref() { return *this; }
Root::~Root() { record(this); }
Left::Left() : Root(input(11)) { record(this); }
int Left::id() { return 2; }
Left::~Left() { record(this); }
Right::Right() : Root(input(22)) { record(this); }
int Right::id() { return 3; }
Right::~Right() { record(this); }
Join::Join() : Root(input(42)) { record(this); }
int Join::id() { return 4; }
Join *Join::identity(bool valid) { return valid ? this : nullptr; }
Join &Join::ref() { return *this; }
Join::~Join() { record(this); }
Root *from_left(Left *p) { return p; }
Root *from_right(Right *p) { return static_cast<Root *>(p); }
Right *cross(Left *p) { return dynamic_cast<Right *>(p); }
