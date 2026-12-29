int counter = 7;
extern "C" int weighted(int a, int b, int c, int d, int e, int f, int g, int h) {
    counter += 2;
    return a + b*2 + c*3 + d*4 + e*5 + f*6 + g*7 + h*8;
}
int seven(int a, int b, int c, int d, int e, int f, int g) {
    return a-b+c-d+e-f+g;
}
int factorial(int n) {
    return n < 2 ? 1 : n * factorial(n - 1);
}
