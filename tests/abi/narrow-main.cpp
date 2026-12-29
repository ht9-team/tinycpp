#include <stdint.h>
short delta(signed char, short);
signed char small(short);
int main() {
    int16_t a = -1234;
    signed char b = -3;
    if (delta(b, a) != 1231 || small(255) != -1) return 1;
    if ((short)65535 != -1 || sizeof(signed short int) != 2) return 2;
    unsigned int bits = 2;
    bits <<= 3;
    a >>= bits >> 3;
    if (bits != 16 || a != -309) return 3;
    int index = 0;
    int data[2] = {5, 6};
    data[index++] <<= 2;
    if (index != 1 || data[0] != 20) return 4;
    for (index = 0, bits = 1; index < 3; ++index, bits <<= 1) {}
    return (a = 5, a + bits) != 13;
}
