#include <elf.h>
unsigned short add16(unsigned short x, unsigned short y) { return x + y; }
int main() {
    if (sizeof(Elf64_Ehdr) != 64 || sizeof(Elf64_Phdr) != 56 ||
        sizeof(Elf64_Shdr) != 64 || sizeof(Elf64_Sym) != 24 ||
        sizeof(Elf64_Rela) != 24) return 1;
    unsigned short values[] = {1, 65535, 89};
    values[1] = add16(values[1], 2);
    if (values[1] != 1 || values[0] != 1 || values[2] != 89) return 2;
    const char marker[] = "\177" "EL" "F";
    return sizeof(marker) != 5 || marker[3] != 'F' || ("ht" "9")[2] != '9';
}
