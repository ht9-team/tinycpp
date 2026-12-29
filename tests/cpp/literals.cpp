static const char bytes[] = "\177ELF\002\001\001";
int main() {
    const char small[] = "a\0b";
    if (sizeof(bytes) != 8 || sizeof(small) != 4 || bytes[0] != 0x7f ||
        bytes[4] != 2 || bytes[7] || small[1] || small[2] != 'b')
        return 1;
    unsigned char flags = 0xF5;
    flags &= 0x0f;
    flags |= 0x80;
    flags ^= 0X05;
    return flags != 128;
}
