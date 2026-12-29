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
