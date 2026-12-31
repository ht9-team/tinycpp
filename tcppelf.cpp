#include "tcppunit.h"
#include <string.h>

// Emit target bytes explicitly. No host ELF SDK or host struct packing.
static void put(unsigned char *p, uint64_t value, unsigned width) {
    for (unsigned i = 0; i < width; ++i)
        p[i] = (unsigned char)(value >> (8 * i));
}

enum SectionIndex { ZERO, TEXT, SYMTAB, STRTAB, GNU_STACK, DATA, RELA_TEXT, RODATA, RELA_DATA, INIT_ARRAY, RELA_INIT_ARRAY, FINI_ARRAY, RELA_FINI_ARRAY, SECTION_COUNT };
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

static size_t align8(size_t pos) {
    return (pos + 7) & ~(size_t)7;
}

// Section and symbol names share one string table.
static const char names[] = "\0.text\0.symtab\0.strtab\0.note.GNU-stack\0.data\0.rela.text\0.rodata\0.rela.data";

static const char init_names[] = ".init_array\0.rela.init_array";

static const char fini_names[] = ".fini_array\0.rela.fini_array";

static void lifetime_sections(unsigned char *table, unsigned index, unsigned name,
                              unsigned type, size_t offset, size_t count) {
    unsigned char *entries = table + index * SH_SIZE;
    section(entries, name, type, 3, offset, count * 8, 8);
    put(entries + 56, 8, 8);
    unsigned char *rel = entries + SH_SIZE;
    section(rel, name + sizeof(".init_array"), 4, 0, offset + count * 8, count * 24, 8);
    put(rel + 40, SYMTAB, 4);
    put(rel + 44, index, 4);
    put(rel + 56, 24, 8);
}

static bool weak_linkage(Unit *unit, Symbol *s) {
    if (s->defined && s->is_inline) return true;
    for (WeakName *name = unit->weak_names; name; name = name->next)
        if (!strcmp(s->link_name, name->text)) return true;
    return false;
}

bool write_elf64(ObjectImage *out, Unit *unit) {
    // Resolve base constructor/destructor aliases only after code placement.
    for (Symbol *s = unit->symbols; s; s = s->next) {
        if (s->deleted || s->deferred_body || (!s->constructor && !s->destructor) || (!s->defined && !s->base_variant)) continue;
        Symbol *alias = base_entry(unit, s);
        if (!alias) return false;
        alias->defined = s->defined;
        alias->is_inline = s->is_inline;
        int prefix = s->defined && s->context_slot ? 8 : 0;
        alias->offset = s->offset + prefix;
        alias->size = s->size - prefix;
        alias->next = unit->symbols;
        unit->symbols = alias;
    }
    const size_t initializers = unit->initializer_count;
    const size_t finalizers = unit->finalizer_count;
    const unsigned sections = finalizers ? SECTION_COUNT : initializers ? FINI_ARRAY : INIT_ARRAY;
    const size_t name_size = sizeof(names) + (initializers || finalizers ? sizeof(init_names) : 0) +
                             (finalizers ? sizeof(fini_names) : 0);
    size_t strings = name_size;
    size_t count = 1;
    for (Symbol *s = unit->symbols; s; s = s->next) {
        if (s->deleted || s->deferred_body) continue;
        if (s->literal || s->internal)
            s->index = count++;
        strings += strlen(s->link_name) + 1;
    }
    size_t first_global = count;
    for (Symbol *s = unit->symbols; s; s = s->next)
        if (!s->deleted && !s->deferred_body && !s->literal && !s->internal)
            s->index = count++;
    size_t relsize = 0;
    for (Relocation *r = unit->relocs; r; r = r->next)
        relsize += 24;
    const size_t text = EH_SIZE;
    const size_t alignment = unit->data_alignment > 8 ? unit->data_alignment : 8;
    const size_t data = (text + unit->text.size + alignment - 1) & ~(alignment - 1);
    const size_t rodata = align8(data + unit->data.size);
    const size_t rela = align8(rodata + unit->rodata.size);
    const size_t data_rela = rela + relsize;
    size_t data_relsize = 0;
    for (DataRelocation *r = unit->data_relocs; r; r = r->next)
        data_relsize += 24;
    const size_t init = data_rela + data_relsize;
    const size_t init_rela = init + 8 * initializers;
    const size_t fini = init_rela + 24 * initializers;
    const size_t fini_rela = fini + 8 * finalizers;
    const size_t sym = fini_rela + 24 * finalizers;
    const size_t str = sym + count * SYM_SIZE;
    const size_t sh = align8(str + strings);
    const size_t total = sh + sections * SH_SIZE;
    if (!out->resize(total))
        return false;

    unsigned char *h = out->data;
    memcpy(h, "\177ELF\002\001\001", 7);
    put(h + 16, 1, 2);   // ET_REL
    put(h + 18, 62, 2);  // EM_X86_64
    put(h + 20, 1, 4);
    put(h + 40, sh, 8);
    put(h + 52, EH_SIZE, 2);
    put(h + 58, SH_SIZE, 2);
    put(h + 60, sections, 2);
    put(h + 62, STRTAB, 2);

    if (unit->text.size)
        memcpy(h + text, unit->text.data, unit->text.size);
    if (unit->data.size)
        memcpy(h + data, unit->data.data, unit->data.size);
    if (unit->rodata.size)
        memcpy(h + rodata, unit->rodata.data, unit->rodata.size);
    memcpy(h + str, names, sizeof(names));
    if (initializers || finalizers) memcpy(h + str + sizeof(names), init_names, sizeof(init_names));
    if (finalizers) memcpy(h + str + sizeof(names) + sizeof(init_names), fini_names, sizeof(fini_names));
    size_t pos = name_size;
    for (Symbol *s = unit->symbols; s; s = s->next) {
        if (s->deleted || s->deferred_body) continue;
        size_t length = strlen(s->link_name) + 1;
        memcpy(h + str + pos, s->link_name, length);
        unsigned char *entry = h + sym + SYM_SIZE * s->index;
        put(entry, pos, 4);
        pos += length;
        entry[4] = !s->defined ? 0x10 : s->literal ? 0x01 : s->arity >= 0 ? 0x12 : 0x11;
        if (s->internal)
            entry[4] &= 0x0f;
        else if (!s->literal && weak_linkage(unit, s))
            entry[4] = (entry[4] & 0x0f) | 0x20; // STB_WEAK
        if (s->defined)
            put(entry + 6, s->literal ? RODATA : s->arity >= 0 ? TEXT : DATA, 2);
        put(entry + 8, s->offset, 8);
        put(entry + 16, s->size, 8);
        if (s->init_order || s->fini_order) {
            // Symbols are prepended, but constructors run in source order.
            size_t index = (s->init_order ? s->init_order : s->fini_order) - 1;
            if (index >= (s->init_order ? initializers : finalizers)) return false;
            unsigned char *r = h + (s->init_order ? init_rela : fini_rela) + 24 * index;
            put(r, 8 * index, 8);
            put(r + 8, ((uint64_t)s->index << 32) | 1, 8);
        }
    }
    pos = rela;
    for (Relocation *r = unit->relocs; r; r = r->next) {
        put(h + pos, r->offset, 8);
        put(h + pos + 8, ((uint64_t)r->symbol->index << 32) | r->type, 8);
        put(h + pos + 16, (uint64_t)-4, 8); // PC is after the 4-byte operand
        pos += 24;
    }

    for (DataRelocation *r = unit->data_relocs; r; r = r->next) {
        put(h + pos, r->offset, 8);
        put(h + pos + 8, ((uint64_t)r->symbol->index << 32) | 1, 8); // R_X86_64_64
        put(h + pos + 16, r->addend, 8);
        pos += 24;
    }

    unsigned char *table = h + sh;
    section(table + TEXT * SH_SIZE, 1, 1, 6, text, unit->text.size, 16);
    unsigned char *symbols = table + SYMTAB * SH_SIZE;
    section(symbols, 7, 2, 0, sym, count * SYM_SIZE, 8);
    put(symbols + 40, STRTAB, 4);
    put(symbols + 44, first_global, 4);
    put(symbols + 56, SYM_SIZE, 8);
    section(table + STRTAB * SH_SIZE, 15, 3, 0, str, strings, 1);
    section(table + GNU_STACK * SH_SIZE, 23, 1, 0, sh, 0, 1);
    section(table + DATA * SH_SIZE, 39, 1, 3, data, unit->data.size, (unsigned)alignment);
    section(table + RODATA * SH_SIZE, 56, 1, 2, rodata, unit->rodata.size, 4);
    unsigned char *rel = table + RELA_TEXT * SH_SIZE;
    section(rel, 45, 4, 0, rela, relsize, 8);
    put(rel + 40, SYMTAB, 4);
    put(rel + 44, TEXT, 4);
    put(rel + 56, 24, 8);
    rel = table + RELA_DATA * SH_SIZE;
    section(rel, 64, 4, 0, data_rela, data_relsize, 8);
    put(rel + 40, SYMTAB, 4);
    put(rel + 44, DATA, 4);
    put(rel + 56, 24, 8);
    if (initializers || finalizers) lifetime_sections(table, INIT_ARRAY, sizeof(names), 14, init, initializers);
    if (finalizers) lifetime_sections(table, FINI_ARRAY, sizeof(names) + sizeof(init_names), 15, fini, finalizers);
    return true;
}
