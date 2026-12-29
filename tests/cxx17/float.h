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
