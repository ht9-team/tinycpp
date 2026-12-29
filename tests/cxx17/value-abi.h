#pragma once
extern int copies, moves, deaths, live;
struct Parcel {
    int n;
    Parcel(int v);
    Parcel(const Parcel &p);
    Parcel(Parcel &&p);
    ~Parcel();
    int read() const;
};
struct Envelope { Parcel p; int tag; };
struct Scalar {
    double x;
    Scalar(int n) : x(n) {}
};
struct Fixed {
    int n;
    Fixed(int value) : n(value) {}
    Fixed(const Fixed &) = delete;
    ~Fixed() { ++deaths; }
};
int consume(Parcel p, const Parcel *original);
int stacked(int a, int b, int c, int d, int e, int f, Parcel p, long tail);
double scale(Scalar x, Parcel p, double bias);
int unpack(Envelope e);
int unique_value(Fixed value);
int borrow(const Parcel &p);
