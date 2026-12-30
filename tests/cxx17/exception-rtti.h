#pragma once
struct Shape { virtual int id() const { return 1; } };
struct Circle : Shape { int id() const override { return 2; } };
extern int unwound;
Circle &require_circle(Shape &shape);
