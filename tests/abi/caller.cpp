extern int counter;
extern "C" int weighted(int,int,int,int,int,int,int,int);
int seven(int,int,int,int,int,int,int);
int factorial(int);
int main() {
    if (counter != 7) return 1;
    int v = 2 + weighted(1,2,3,4,5,6,7,8);
    if (v != 206 || counter != 9) return 2;
    if (seven(10,2,3,4,5,6,7) != 13) return 3;
    if (factorial(6) != 720) return 4;
    counter = 33;
    if (counter != 33) return 5;
    if (1 + seven(1,2,3,4,5,6,factorial(3)) != 4) return 6;
    return 0;
}
