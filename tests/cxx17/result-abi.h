#pragma once
extern int made, alive, lost, bad_address, copied, moved;

// Small enough for registers by size, but never relocatable by a byte copy.
struct Anchor {
    Anchor *home;
    int n;
    Anchor(int value);
    Anchor(const Anchor &) = delete;
    Anchor(Anchor &&) = delete;
    ~Anchor();
    int read() const;
    Anchor shifted(int delta) const;
};
struct Box {
    int left;
    Anchor item;
    int right;
    Box(int v);
};
struct Packet {
    int n;
    Packet(int v);
    Packet(const Packet &p);
    Packet(Packet &&p);
    ~Packet();
};
struct Number {
    double n;
    Number(int value) : n(value) {}
};
Anchor build(int n);
Anchor relay(int depth, int n);
Anchor select_one(bool first, int n);
Anchor stacked_result(int a, int b, int c, int d, int e, int f, int g);
Anchor operator+(const Anchor &a, int delta);
Box boxed(int n);
int consume_result(Anchor a);
Packet from_reference(const Packet &p);
Packet from_parameter(Packet p);
Number fraction(int n);
