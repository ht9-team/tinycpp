#pragma once
extern int alive, destroyed, copied, moved, misplaced, trace;

struct Pinned {
    const Pinned *self;
    int value;
    Pinned(int n);
    Pinned(const Pinned &) = delete;
    Pinned(Pinned &&) = delete;
    ~Pinned();
};
struct PacketError {
    int n;
    PacketError(int v);
    PacketError(const PacketError &other);
    PacketError(PacketError &&other);
    ~PacketError();
};
struct Reason {
    virtual int read() const { return 1; }
    virtual ~Reason() { trace = trace * 10 + 1; }
};

void throw_pinned(int value);
void throw_local();
void throw_copy(const PacketError &p);
void throw_hidden();
int translate(int n);
