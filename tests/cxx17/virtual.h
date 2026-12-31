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

struct Identity {
    virtual const Identity *address(bool empty) const = 0;
    virtual Identity &self() = 0;
};
struct Object : Identity {
    int tag = 41;
    const Object *address(bool empty) const override { if (empty) return nullptr; return this; }
    Object &self() override { return *this; }
};
template<class T> struct Forward final : T {
    int apply(int n) const override { return T::apply(n) + 1; }
};
bool identity(Identity &value);

struct PlainPrefix { int prefix = 7; };
struct Key {
    int key = 3;
    virtual int common() const { return key; }
};
struct Channel {
    int id = 5;
    virtual int common() const { return id; }
    virtual Triple packet(int a, int b, int c, int d, int e, int f) const = 0;
    virtual double scale(double factor) const { return id * factor; }
};
struct Combined : PlainPrefix, Key, Channel {
    int tag = 11;
    int common() const override { return key + id + tag + prefix; }
    Triple packet(int a, int b, int c, int d, int e, int f) const override {
        return {tag + a + b, key + c + d, id + e + f};
    }
    double scale(double factor) const override { return tag * factor; }
};
struct More : Combined {
    int common() const override { return tag * 2; }
};
struct OuterKey { virtual int other() { return 42; } };
struct Nested : OuterKey, Combined {};
struct Introduce : PlainPrefix, Triple {
    virtual long data() const { return prefix + a; }
};
using ChannelOp = int (Channel::*)() const;
using CombinedOp = int (Combined::*)() const;
int key_value(const Key *p);
int channel_value(const Channel *p);
int check_packet(const Channel *p);
int through_member(const Combined &obj, CombinedOp fn);
int from_secondary();

// Return adjustment is independent of the receiver adjustment.
struct RowBase { int id = 42; };
struct RowPrefix { long n = 7; };
struct Row : RowPrefix, RowBase {};
struct ColPrefix { long col = 9; };
struct RichRow : ColPrefix, Row {};
struct Reader {
    virtual RowBase *read(int a, int b, int c, int d, int e, int f, int g, double factor) = 0;
    virtual RowBase &ref() = 0;
};
struct RowReader : Reader {
    Row row;
    Row *read(int a, int b, int c, int d, int e, int f, int g, double factor) override {
        if (a+b+c+d+e+f+g == 28 && factor == 2.5) return &row;
        return nullptr;
    }
    Row &ref() override { return row; }
};
struct RichReader : RowReader {
    RichRow rich;
    RichRow *read(int a, int b, int c, int d, int e, int f, int g, double factor) override {
        if (a+b+c+d+e+f+g == 28 && factor == 2.5) return &rich;
        return nullptr;
    }
    RichRow &ref() override { return rich; }
};
struct Side {
    virtual Side *probe(int a, int b, int c, int d, int e, int f) = 0;
    virtual Side &view() = 0;
};
struct Panel : Key, Side {
    int marker = 21;
    Panel *probe(int a, int b, int c, int d, int e, int f) override {
        if (a+b+c+d+e+f == marker) return this;
        return nullptr;
    }
    Panel &view() override { return *this; }
};
bool read_base(Reader &reader, RowBase *expected);
bool read_row(RowReader &reader, Row *expected);
bool check_side(Side *side);

// Pass a secondary base of a constant object across the compiler ABI.
struct ConstantLeft { virtual int left() const { return -1; } };
struct ConstantRight { virtual int right() const { return -2; } };
struct ConstantPair : ConstantLeft, ConstantRight {
    int n;
    constexpr ConstantPair(int value) : n(value) {}
    int left() const override { return n; }
    int right() const override { return n + 2; }
};
const ConstantRight *from_constant();
int via_constant(const ConstantRight &);
