#include <stdint.h>
short delta(signed char, short);
signed char small(short);
static_assert(sizeof(true ? (unsigned char)255 : -1) == sizeof(int));
static_assert((false ? (unsigned char)255 : -1) == -1);
static_assert((true ? -1 : (unsigned char)255) == -1);
static_assert(sizeof(true ? (unsigned short)2 : (short)-1) == sizeof(int));
static_assert(sizeof(true ? (unsigned short)2 : (unsigned short)1) == sizeof(unsigned short));
static_assert((false ? true : 42) == 42);
struct SmallField { unsigned code : 5; };
int read_or_end(bool ready, unsigned char byte) { return ready ? byte : -1; }
int main() {
    if (read_or_end(true, 255) != 255 || read_or_end(false, 255) != -1) return 5;
    SmallField field = {31};
    if ((field.code == 0 ? field.code : -1) >= 0) return 6;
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
