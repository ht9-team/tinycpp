#pragma once
struct Triple { long a, b, c; };
struct Source {
    int n = 5;
    virtual int read(int delta = 2) const noexcept { return n + delta; }
    virtual int read() { return n; }
    virtual Triple wide(int a, int b, int c, int d, int e, int f) const {
        return {a, b, c};
    }
    int through_this() const { return read(1); }
};
struct Offset : Source {
    int extra = 7;
    int read(int delta = 9) const noexcept override { return Source::read(delta) + extra; }
    Triple wide(int a, int b, int c, int d, int e, int f) const override {
        return {n + a + b, extra + c + d, e + f};
    }
};
struct Leaf final : Offset {
    int read(int delta) const noexcept final { return 2 * Offset::read(delta); }
};
struct Abstract {
    virtual int apply(int x) const = 0;
};
struct Times : Abstract {
    int apply(int x) const { return 3 * x; }
};
int inspect(const Source &s);
int observed(const Source *s);
int invoke(const Abstract &a);
int from_library();
