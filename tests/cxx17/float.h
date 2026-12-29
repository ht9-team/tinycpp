#pragma once
double mix(double a, int b, float c, long d, double e);
float twice(float x);
double identity(double x);
double many(double a, int i, float b, int j, double c, int k, float d, int l,
            double e, int m, float f, int n, double g, int o, float h, double p, float q, int r);
int classify(float x);
int classify(double x);
int classify(int x);
double from_u64(unsigned long long n);
unsigned long long to_u64(double x);
void adjust(float &x, double &y);
double plus(double a, double b = .25);
struct Vec3 { float values[3]; };
struct Numbers { double first, second; };
struct Sample { int tag; double value; };
struct Reversed { double value; int tag; };
struct Packed { float value; int tag; };
struct Block { Numbers point; double scale; };
Vec3 reverse_vec(Vec3 v);
Numbers scale_pair(double x, Numbers p, double y);
Sample flip(Reversed r);
Reversed flip(Sample s);
Packed step(Packed p);
Block shifted(Block b, double delta);
double rollback_gp(int a, int b, int c, int d, int e, int f, Sample s, double x);
double rollback_fp(double a, double b, double c, double d, double e, double f,
                   double g, Reversed r, Numbers p, int n);
