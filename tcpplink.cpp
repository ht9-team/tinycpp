#include "tcpplink.h"
#include "lib/linux-start.h"
#include <elf.h>
#include <string.h>

// The Linux driver links little-endian ELF64 REL objects. Every input offset
// is checked before use. Copy fields out of input to avoid unaligned accesses.
static const uint64_t base = 0x400000;
static const size_t page = 4096;
static const size_t max_image = 256 * 1024 * 1024;

static size_t round_up(size_t n, size_t alignment) {
    return (n + alignment - 1) & ~(alignment - 1);
}

struct InputSection {
    Elf64_Shdr header;
    size_t offset;
};

struct InputObject {
    const unsigned char *data;
    size_t size;
    InputSection *sections;
    size_t section_count;
    Elf64_Sym *symbols;
    size_t symbol_count;
    const char *strings;
    size_t strings_size;

    bool contains(uint64_t pos, uint64_t length) const {
        return pos <= size && length <= size - pos;
    }

    bool parse(const ObjectImage *image, Arena *arena) {
        data = image->data;
        size = image->size;
        Elf64_Ehdr h;
        if (!contains(0, sizeof(h)))
            return false;
        memcpy(&h, data, sizeof(h));
        if (memcmp(h.e_ident, ELFMAG, SELFMAG) || h.e_ident[EI_CLASS] != ELFCLASS64 ||
            h.e_ident[EI_DATA] != ELFDATA2LSB || h.e_machine != EM_X86_64 ||
            h.e_type != ET_REL || h.e_shentsize != sizeof(Elf64_Shdr) ||
            !h.e_shnum || !contains(h.e_shoff, h.e_shnum * sizeof(Elf64_Shdr)))
            return false;
        section_count = h.e_shnum;
        sections = (InputSection *)arena->alloc(section_count * sizeof(InputSection));
        if (!sections)
            return false;
        size_t symtab = 0;
        for (size_t i = 0; i < section_count; ++i) {
            Elf64_Shdr *s = &sections[i].header;
            memcpy(s, data + h.e_shoff + i * sizeof(*s), sizeof(*s));
            if (s->sh_type != SHT_NOBITS && !contains(s->sh_offset, s->sh_size))
                return false;
            if (s->sh_type == SHT_SYMTAB) {
                if (symtab || s->sh_entsize != sizeof(Elf64_Sym) ||
                    s->sh_size % sizeof(Elf64_Sym) || s->sh_link >= section_count)
                    return false;
                symtab = i;
            }
            if (s->sh_flags & SHF_ALLOC) {
                uint64_t alignment = s->sh_addralign;
                // GCC may add an allocated read-only .note.gnu.property.
                bool note = s->sh_type == SHT_NOTE &&
                            !(s->sh_flags & (SHF_EXECINSTR | SHF_WRITE));
                if ((!note && s->sh_type != SHT_NOBITS && s->sh_type != SHT_PROGBITS) ||
                    (s->sh_flags & (SHF_TLS | SHF_COMPRESSED)) ||
                    ((s->sh_flags & SHF_WRITE) && (s->sh_flags & SHF_EXECINSTR)) ||
                    alignment > page || (alignment && (alignment & (alignment - 1))) ||
                    s->sh_size > max_image)
                    return false;
            }
        }
        if (!symtab)
            return false;
        const Elf64_Shdr *table = &sections[symtab].header;
        const Elf64_Shdr *str = &sections[table->sh_link].header;
        if (str->sh_type != SHT_STRTAB || !str->sh_size || !table->sh_size)
            return false;
        strings = (const char *)data + str->sh_offset;
        strings_size = str->sh_size;
        if (strings[strings_size - 1])
            return false;
        symbol_count = table->sh_size / sizeof(Elf64_Sym);
        symbols = (Elf64_Sym *)arena->alloc(table->sh_size);
        if (!symbols)
            return false;
        memcpy(symbols, data + table->sh_offset, table->sh_size);
        for (size_t i = 0; i < symbol_count; ++i) {
            const Elf64_Sym *s = &symbols[i];
            if (s->st_name >= strings_size)
                return false;
            if (s->st_shndx == SHN_UNDEF || s->st_shndx == SHN_ABS)
                continue;
            if (s->st_shndx >= section_count)
                return false;
            uint64_t length = sections[s->st_shndx].header.sh_size;
            if (s->st_value > length || s->st_size > length - s->st_value)
                return false;
        }
        for (size_t i = 1; i < section_count; ++i) {
            const Elf64_Shdr *r = &sections[i].header;
            if (r->sh_type == SHT_REL)
                return false;
            if (r->sh_type == SHT_RELA && (r->sh_info >= section_count ||
                    r->sh_link != symtab || r->sh_entsize != sizeof(Elf64_Rela) ||
                    r->sh_size % sizeof(Elf64_Rela)))
                return false;
        }
        return true;
    }
};

struct Definition {
    const char *name;
    InputSection *section;
    uint64_t value;
    Definition *next;
};

struct Linker {
    Arena arena;
    InputObject *objects;
    size_t count;
    Definition *definitions;
    bool wants_puts, wants_write, wants_syscall;
    ObjectImage *out;
    const char **error;

    bool fail(const char *message) {
        *error = message;
        return false;
    }

    Definition *find(const char *name) {
        for (Definition *d = definitions; d; d = d->next)
            if (!strcmp(d->name, name))
                return d;
        return nullptr;
    }

    bool define(const char *name, InputSection *section, uint64_t value) {
        if (find(name))
            return fail("duplicate global definition");
        Definition *d = (Definition *)arena.alloc(sizeof(Definition));
        if (!d)
            return fail("out of memory");
        *d = {name, section, value, definitions};
        definitions = d;
        return true;
    }

    bool add(const ObjectImage *image) {
        InputObject *o = &objects[count++];
        if (!o->parse(image, &arena))
            return fail("invalid or unsupported ELF64 object");
        for (size_t i = 1; i < o->symbol_count; ++i) {
            const Elf64_Sym *s = &o->symbols[i];
            if (ELF64_ST_BIND(s->st_info) == STB_LOCAL)
                continue;
            if (ELF64_ST_BIND(s->st_info) != STB_GLOBAL)
                return fail("unsupported symbol binding");
            const char *name = o->strings + s->st_name;
            if (s->st_shndx == SHN_UNDEF) {
                if (!strcmp(name, "puts"))
                    wants_puts = true;
                if (!strcmp(name, "write"))
                    wants_write = true;
                if (!strcmp(name, "__tcpp_syscall"))
                    wants_syscall = true;
            } else if (s->st_shndx == SHN_ABS ||
                       !(o->sections[s->st_shndx].header.sh_flags & SHF_ALLOC)) {
                return fail("unsupported symbol section");
            } else if (!define(name, &o->sections[s->st_shndx], s->st_value)) {
                return false;
            }
        }
        return true;
    }

    bool segment(Elf64_Phdr *ph, unsigned flags, size_t start) {
        for (size_t j = 0; j < count; ++j) {
            InputObject *o = &objects[j];
            for (size_t i = 1; i < o->section_count; ++i) {
                InputSection *s = &o->sections[i];
                Elf64_Shdr *h = &s->header;
                if (!(h->sh_flags & SHF_ALLOC))
                    continue;
                unsigned permissions = PF_R | (h->sh_flags & SHF_WRITE ? PF_W : 0) |
                                       (h->sh_flags & SHF_EXECINSTR ? PF_X : 0);
                if (permissions != flags)
                    continue;
                s->offset = round_up(out->size, h->sh_addralign ? h->sh_addralign : 1);
                size_t end = s->offset + h->sh_size;
                if (end > max_image || !out->resize(end))
                    return fail("linked image too large");
                if (h->sh_type != SHT_NOBITS && h->sh_size)
                    memcpy(out->data + s->offset, o->data + h->sh_offset, h->sh_size);
            }
        }
        if (!out->resize(round_up(out->size, page)))
            return fail("out of memory");
        ph->p_type = PT_LOAD;
        ph->p_flags = flags;
        ph->p_offset = start;
        ph->p_vaddr = ph->p_paddr = base + start;
        ph->p_filesz = ph->p_memsz = out->size - start;
        ph->p_align = page;
        return true;
    }

    bool relocate(InputObject *o) {
        for (size_t i = 1; i < o->section_count; ++i) {
            const Elf64_Shdr *r = &o->sections[i].header;
            if (r->sh_type != SHT_RELA)
                continue;
            InputSection *dest = &o->sections[r->sh_info];
            if (!(dest->header.sh_flags & SHF_ALLOC))
                continue;
            for (size_t off = 0; off < r->sh_size; off += sizeof(Elf64_Rela)) {
                Elf64_Rela rel;
                memcpy(&rel, o->data + r->sh_offset + off, sizeof(rel));
                size_t index = ELF64_R_SYM(rel.r_info);
                unsigned type = ELF64_R_TYPE(rel.r_info);
                if (index >= o->symbol_count)
                    return fail("invalid relocation symbol");
                size_t width = type == R_X86_64_64 ? 8 : 4;
                if (rel.r_offset > dest->header.sh_size ||
                    width > dest->header.sh_size - rel.r_offset)
                    return fail("relocation outside section");
                const Elf64_Sym *s = &o->symbols[index];
                uint64_t value;
                if (s->st_shndx == SHN_UNDEF) {
                    Definition *d = find(o->strings + s->st_name);
                    if (!d)
                        return fail("undefined symbol");
                    value = d->value;
                } else if (s->st_shndx == SHN_ABS) {
                    value = s->st_value;
                } else {
                    InputSection *section = &o->sections[s->st_shndx];
                    if (!(section->header.sh_flags & SHF_ALLOC))
                        return fail("reference to discarded section");
                    value = base + section->offset + s->st_value;
                }
                size_t pos = dest->offset + rel.r_offset;
                value += (uint64_t)rel.r_addend;
                if (type == R_X86_64_PC32 || type == R_X86_64_PLT32)
                    value -= base + pos;
                else if (type != R_X86_64_64 && type != R_X86_64_32 && type != R_X86_64_32S)
                    return fail("unsupported relocation type");
                if (width == 4 && (type == R_X86_64_32 ? value > UINT32_MAX :
                                    (uint64_t)(int64_t)(int32_t)value != value))
                    return fail("relocation overflow");
                memcpy(out->data + pos, &value, width);
            }
        }
        return true;
    }
};

bool link_linux(ObjectImage *objects, size_t count, bool no_runtime,
                ObjectImage *output, const char **error) {
    Linker l = {};
    l.out = output;
    l.error = error;
    l.objects = (InputObject *)l.arena.alloc((count + 1) * sizeof(InputObject));
    if (!l.objects)
        return l.fail("out of memory");
    for (size_t i = 0; i < count; ++i)
        if (!l.add(&objects[i]))
            return false;

    ObjectImage runtime = {};
    if (!no_runtime && l.wants_puts && !l.find("puts")) {
        TCPPState compiler = {};
        if (!tcpp_compile(&compiler, {puts_source, sizeof(puts_source) - 1}, &runtime) ||
            !l.add(&runtime))
            return l.fail("cannot compile built-in puts");
    }
    Definition *entry = l.find(no_runtime ? "_start" : "main");
    if (!entry || !entry->section || !(entry->section->header.sh_flags & SHF_EXECINSTR))
        return l.fail("missing executable entry point");

    Elf64_Ehdr h = {};
    Elf64_Phdr ph[4] = {};
    const size_t start = round_up(sizeof(h) + sizeof(ph), 16);
    if (!output->resize(start + (no_runtime ? 0 : sizeof(start_code))))
        return l.fail("out of memory");
    if (!no_runtime) {
        memcpy(output->data + start, start_code, sizeof(start_code));
        if (l.wants_syscall && !l.find("__tcpp_syscall")) {
            size_t offset = output->size;
            if (!l.define("__tcpp_syscall", nullptr, base + offset) ||
                !output->resize(offset + sizeof(syscall_code)))
                return l.fail("cannot add Linux system call entry");
            memcpy(output->data + offset, syscall_code, sizeof(syscall_code));
        }
        if (l.wants_write && !l.find("write")) {
            size_t offset = output->size;
            if (!l.define("write", nullptr, base + offset) ||
                !output->resize(offset + sizeof(write_code)))
                return l.fail("cannot add built-in write");
            memcpy(output->data + offset, write_code, sizeof(write_code));
        }
    }
    if (!l.segment(&ph[0], PF_R | PF_X, 0) ||
        !l.segment(&ph[1], PF_R, output->size) ||
        !l.segment(&ph[2], PF_R | PF_W, output->size))
        return false;
    ph[3].p_type = PT_GNU_STACK;
    ph[3].p_flags = PF_R | PF_W;
    ph[3].p_align = 16;
    for (Definition *d = l.definitions; d; d = d->next)
        if (d->section)
            d->value += base + d->section->offset;
    for (size_t i = 0; i < l.count; ++i)
        if (!l.relocate(&l.objects[i]))
            return false;
    if (!no_runtime) {
        uint32_t displacement = (uint32_t)(entry->value - (base + start + 20));
        memcpy(output->data + start + 16, &displacement, 4);
    }
    memcpy(h.e_ident, ELFMAG, SELFMAG);
    h.e_ident[EI_CLASS] = ELFCLASS64;
    h.e_ident[EI_DATA] = ELFDATA2LSB;
    h.e_ident[EI_VERSION] = EV_CURRENT;
    h.e_type = ET_EXEC;
    h.e_machine = EM_X86_64;
    h.e_version = EV_CURRENT;
    h.e_entry = no_runtime ? entry->value : base + start;
    h.e_ehsize = sizeof(h);
    h.e_phoff = sizeof(h);
    h.e_phentsize = sizeof(ph[0]);
    h.e_phnum = 4;
    memcpy(output->data, &h, sizeof(h));
    memcpy(output->data + sizeof(h), ph, sizeof(ph));
    return true;
}
