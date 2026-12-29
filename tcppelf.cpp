#include "tcpp.h"
#include <string.h>

// Emit target bytes explicitly. No host ELF SDK or host struct packing.
static void put(unsigned char *p, uint64_t value, unsigned width) {
    for (unsigned i = 0; i < width; ++i)
        p[i] = (unsigned char)(value >> (8 * i));
}

enum SectionIndex { ZERO, TEXT, SYMTAB, STRTAB, GNU_STACK, SECTION_COUNT };
enum { EH_SIZE = 64, SH_SIZE = 64, SYM_SIZE = 24 };

static void section(unsigned char *p, unsigned name, unsigned type,
                    unsigned flags, size_t offset, size_t size, unsigned align) {
    put(p, name, 4);
    put(p + 4, type, 4);
    put(p + 8, flags, 8);
    put(p + 24, offset, 8);
    put(p + 32, size, 8);
    put(p + 48, align, 8);
}

bool write_elf64(ObjectImage *out, const FunctionCode *code) {
    // Section names and symbol names may share a single string table.
    static const char names[] = "\0.text\0.symtab\0.strtab\0.note.GNU-stack";
    const size_t text = EH_SIZE;
    if (code->size > sizeof(code->bytes))
        return false;
    const size_t sym = (text + code->size + 7) & ~(size_t)7;
    const size_t str = sym + 2 * SYM_SIZE;
    const size_t len = strlen(code->symbol) + 1;
    if (len > sizeof(out->data))
        return false;
    const size_t strings = sizeof(names) + len;
    const size_t sh = (str + strings + 7) & ~(size_t)7;
    const size_t total = sh + SECTION_COUNT * SH_SIZE;
    if (total > sizeof(out->data))
        return false;

    unsigned char *h = out->data;
    memset(h, 0, total);
    memcpy(h, "\177ELF\002\001\001", 7); // ELF64, little endian, version 1
    put(h + 16, 1, 2);   // ET_REL
    put(h + 18, 62, 2);  // EM_X86_64
    put(h + 20, 1, 4);
    put(h + 40, sh, 8);
    put(h + 52, EH_SIZE, 2);
    put(h + 58, SH_SIZE, 2);
    put(h + 60, SECTION_COUNT, 2);
    put(h + 62, STRTAB, 2);

    memcpy(h + text, code->bytes, code->size);
    memcpy(h + str, names, sizeof(names));
    memcpy(h + str + sizeof(names), code->symbol, len);
    unsigned char *entry = h + sym + SYM_SIZE;
    put(entry, sizeof(names), 4);
    entry[4] = 0x12; // STB_GLOBAL | STT_FUNC
    put(entry + 6, TEXT, 2);
    put(entry + 16, code->size, 8);

    unsigned char *table = h + sh;
    section(table + TEXT * SH_SIZE, 1, 1, 6, text, code->size, 16);
    unsigned char *symbols = table + SYMTAB * SH_SIZE;
    section(symbols, 7, 2, 0, sym, 2 * SYM_SIZE, 8);
    put(symbols + 40, STRTAB, 4);
    put(symbols + 44, 1, 4); // first non-local symbol
    put(symbols + 56, SYM_SIZE, 8);
    section(table + STRTAB * SH_SIZE, 15, 3, 0, str, strings, 1);
    section(table + GNU_STACK * SH_SIZE, 23, 1, 0, sh, 0, 1);
    out->size = total;
    return true;
}
