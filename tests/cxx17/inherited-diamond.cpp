// Each arm has a deleted default constructor. Both arms still need
// initialization, but their shared Payload subobject has only one lifetime.
int events, inputs;
int mark(int n) { events = events * 10 + n; return n; }
int input() { ++inputs; return 40; }
struct Data {
    int value;
    explicit Data(int n) : value(n) { mark(1); }
    ~Data() { mark(7); }
};
struct Payload : Data { using Data::Data; };
struct Left : virtual Payload {
    using Payload::Payload;
    Left() = delete;
    int left = value + mark(2);
    ~Left() { mark(6); }
};
struct Right : virtual Payload {
    using Payload::Payload;
    Right() = delete;
    int right = value + mark(3);
    ~Right() { mark(5); }
};
struct Combined : Left, Right {
    using Right::Right, Left::Left;
    int sum = left + right + mark(4);
};
struct Fails {
    Fails() { throw 42; }
};
struct Interrupted : Left, Right {
    using Left::Left, Right::Right;
    Fails fail;
};
struct More : Combined {
    using Combined::Combined;
    int result = value + 2;
};
int main() {
    {
        More d(input());
        Left *a = &d;
        Right *b = &d;
        Payload *p = a;
        Payload *q = b;
        if (p != q || events != 1234 || inputs != 1) return 1;
        if (d.left != 42 || d.right != 43 || d.sum != 89 || d.result != 42) return 2;
    }
    if (events != 1234567) return 3;
    events = 0;
    try {
        Interrupted aborted(input());
        return 4;
    } catch (int n) {
        if (n != 42 || events != 123567 || inputs != 2) return 5;
    }
    return 0;
}
