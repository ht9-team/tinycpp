#pragma once

struct Prefix { int tag; };
struct alignas(64) Report { int code; };
struct Lifetime {
    Lifetime();
    ~Lifetime();
};
struct alignas(4096) Fault : Prefix, Report {
    Lifetime part;
    const Fault *self;
    Fault(int n);
    Fault(const Fault &other);
    ~Fault();
};
struct alignas(32) Note { int code; };
struct Message {
    int tag;
    alignas(128) int code;
};

extern int live, parts, copies, dropped, wrong;
void raise_fault(int code);
void raise_copy(const Fault &source);
void raise_note();
void raise_message();
