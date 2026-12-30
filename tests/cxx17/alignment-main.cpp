using Address = unsigned long;
extern char prefix, one, two;
alignas(64) extern int counter;
extern int detected;
alignas(4096) extern unsigned char block[3];
int *cached(int);
int *binding_address();
int sum();
int main() {
    if (prefix != 7 || one + two != 9 || counter + detected != 42) return 1;
    if (reinterpret_cast<Address>(&one) % alignof(long) ||
        reinterpret_cast<Address>(&two) % alignof(long)) return 2;
    if (reinterpret_cast<Address>(&counter) % 64 || reinterpret_cast<Address>(&detected) % 128)
        return 3;
    if (reinterpret_cast<Address>(&block[0]) % 4096 || block[2] != 3 ||
        sizeof(block) != 3 || alignof(decltype(counter)) != alignof(int)) return 4;
    int *p = cached(42);
    if (reinterpret_cast<Address>(p) % 256 || p != cached(1) || *p != 42) return 5;
    if (reinterpret_cast<Address>(binding_address()) % 32 || sum() != 42) return 6;
    return 0;
}
