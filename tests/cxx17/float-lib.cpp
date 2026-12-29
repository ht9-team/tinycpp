#include "float.h"
double mix(double a, int b, float c, long d, double e) {
    return a * b + c / d - e;
}
float twice(float x) { return x + x; }
double identity(double x) { return x; }
double many(double a, int i, float b, int j, double c, int k, float d, int l,
            double e, int m, float f, int n, double g, int o, float h, double p, float q, int r) {
    return a+b+c+d+e+f+g+h+p+q + i+j+k+l+m+n+o+r;
}
int classify(float) { return 1; }
int classify(double) { return 2; }
int classify(int) { return 3; }
double from_u64(unsigned long long n) { return static_cast<double>(n); }
unsigned long long to_u64(double x) { return static_cast<unsigned long long>(x); }
void adjust(float &x, double &y) { x += .25; y *= 2; }
double plus(double a, double b) { return a + b; }
Vec3 reverse_vec(Vec3 v) { return {{v.values[2], v.values[1], v.values[0]}}; }
Numbers scale_pair(double x, Numbers p, double y) { return {p.first * x, p.second * y}; }
Sample flip(Reversed r) { return {r.tag + 1, r.value * 2}; }
Reversed flip(Sample s) { return {s.value + 1, s.tag + 1}; }
Packed step(Packed p) { return {p.value + .5f, p.tag + 1}; }
Block shifted(Block b, double delta) {
    b.point.first += delta;
    b.point.second -= delta;
    b.scale *= delta;
    return b;
}
double rollback_gp(int a, int b, int c, int d, int e, int f, Sample s, double x) {
    return a+b+c+d+e+f + s.value - s.tag + x;
}
double rollback_fp(double a, double b, double c, double d, double e, double f,
                   double g, Reversed r, Numbers p, int n) {
    return a+b+c+d+e+f+g + r.value + r.tag + p.first - p.second + n;
}
