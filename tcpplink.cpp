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
    InputObject *next;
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

    bool parse(const unsigned char *bytes, size_t length, Arena *arena) {
        data = bytes;
        size = length;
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
                bool init = (s->sh_type == SHT_INIT_ARRAY || s->sh_type == SHT_FINI_ARRAY) &&
                            !(s->sh_flags & SHF_EXECINSTR) &&
                            s->sh_size % 8 == 0 && (!s->sh_entsize || s->sh_entsize == 8);
                if ((!note && !init && s->sh_type != SHT_NOBITS && s->sh_type != SHT_PROGBITS) ||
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
    bool weak;
};

struct Reference {
    const char *name;
    Reference *next;
};

struct Linker {
    Arena arena;
    InputObject *objects, *last;
    Reference *references;
    Definition *definitions;
    ObjectImage *out;
    size_t objects_start, objects_end;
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

    bool define(const char *name, InputSection *section, uint64_t value, bool weak = false) {
        Definition *prior = find(name);
        if (prior) {
            if (weak) return true;
            if (!prior->weak) return fail("duplicate global definition");
            prior->weak = false;
            prior->section = section;
            prior->value = value;
            return true;
        }
        Definition *d = (Definition *)arena.alloc(sizeof(Definition));
        if (!d)
            return fail("out of memory");
        *d = {name, section, value, definitions, weak};
        definitions = d;
        return true;
    }

    bool needed(const char *name) {
        if (find(name))
            return false;
        for (Reference *r = references; r; r = r->next)
            if (!strcmp(name, r->name))
                return true;
        return false;
    }

    bool require_symbol(const char *name) {
        if (find(name) || needed(name))
            return true;
        Reference *r = (Reference *)arena.alloc(sizeof(Reference));
        if (!r)
            return fail("out of memory");
        *r = {name, references};
        references = r;
        return true;
    }

    bool add_stub(const char *name, const unsigned char *code, size_t size) {
        if (!needed(name)) return true;
        size_t offset = out->size;
        if (!define(name, nullptr, base + offset) || !out->resize(offset + size))
            return false;
        memcpy(out->data + offset, code, size);
        return true;
    }

    bool include_object(InputObject *o) {
        if (last)
            last->next = o;
        else
            objects = o;
        last = o;
        o->next = nullptr;
        for (size_t i = 1; i < o->symbol_count; ++i) {
            const Elf64_Sym *s = &o->symbols[i];
            if (ELF64_ST_BIND(s->st_info) == STB_LOCAL)
                continue;
            int binding = ELF64_ST_BIND(s->st_info);
            if (binding != STB_GLOBAL && binding != STB_WEAK && binding != STB_GNU_UNIQUE)
                return fail("unsupported symbol binding");
            if (s->st_shndx == SHN_UNDEF)
                continue;
            if (s->st_shndx == SHN_ABS || !(o->sections[s->st_shndx].header.sh_flags & SHF_ALLOC))
                return fail("unsupported symbol section");
            if (!define(o->strings + s->st_name, &o->sections[s->st_shndx], s->st_value,
                        binding != STB_GLOBAL))
                return false;
        }
        // A declaration alone must not pull a library member into the executable.
        for (size_t i = 1; i < o->section_count; ++i) {
            const Elf64_Shdr *r = &o->sections[i].header;
            if (r->sh_type != SHT_RELA || !(o->sections[r->sh_info].header.sh_flags & SHF_ALLOC))
                continue;
            for (size_t off = 0; off < r->sh_size; off += sizeof(Elf64_Rela)) {
                Elf64_Rela rel;
                memcpy(&rel, o->data + r->sh_offset + off, sizeof(rel));
                size_t index = ELF64_R_SYM(rel.r_info);
                if (index >= o->symbol_count)
                    return fail("invalid relocation symbol");
                const Elf64_Sym *s = &o->symbols[index];
                if (s->st_shndx == SHN_UNDEF && ELF64_ST_BIND(s->st_info) != STB_WEAK &&
                    !require_symbol(o->strings + s->st_name))
                    return false;
            }
        }
        return true;
    }

    bool archive(const ObjectImage *image) {
        InputObject *members = nullptr, *tail = nullptr;
        size_t pos = 8;
        while (pos < image->size) {
            const unsigned char *h = image->data + pos;
            if (image->size - pos < 60 || h[58] != 96 || h[59] != '\n')
                return fail("invalid archive member header");
            pos += 60;
            size_t size = 0, i = 48;
            while (i < 58 && h[i] >= '0' && h[i] <= '9') {
                size = size * 10 + h[i] - '0';
                ++i;
            }
            if (i == 48 || size > image->size - pos)
                return fail("invalid archive member size");
            while (i < 58)
                if (h[i++] != ' ')
                    return fail("invalid archive size field");
            // GNU/LLVM index and filename table. Long names /123 are ordinary objects.
            if (memcmp(h, "/ ", 2) && memcmp(h, "// ", 3) && memcmp(h, "/SYM64/ ", 8)) {
                InputObject *o = (InputObject *)arena.alloc(sizeof(InputObject));
                if (!o || !o->parse(image->data + pos, size, &arena))
                    return fail("invalid or unsupported ELF64 archive member");
                if (tail)
                    tail->next = o;
                else
                    members = o;
                tail = o;
            }
            pos += size;
            if (size & 1) {
                if (pos == image->size || image->data[pos] != '\n')
                    return fail("invalid archive padding");
                ++pos;
            }
        }
        // Rescan this archive only. A member may depend on an earlier member.
        bool changed = true;
        while (changed) {
            changed = false;
            InputObject **cursor = &members;
            while (*cursor) {
                InputObject *o = *cursor;
                bool take = false;
                for (size_t i = 1; i < o->symbol_count; ++i) {
                    const Elf64_Sym *s = &o->symbols[i];
                    int binding = ELF64_ST_BIND(s->st_info);
                    if (s->st_shndx != SHN_UNDEF &&
                        (binding == STB_GLOBAL || binding == STB_WEAK || binding == STB_GNU_UNIQUE) &&
                        needed(o->strings + s->st_name)) {
                        take = true;
                        break;
                    }
                }
                if (take) {
                    *cursor = o->next;
                    if (!include_object(o))
                        return false;
                    changed = true;
                } else {
                    cursor = &o->next;
                }
            }
        }
        return true;
    }

    bool add(const ObjectImage *image) {
        if (image->size >= 8 && !memcmp(image->data, "!<arch>\n", 8))
            return archive(image);
        InputObject *o = (InputObject *)arena.alloc(sizeof(InputObject));
        if (!o || !o->parse(image->data, image->size, &arena))
            return fail("invalid or unsupported ELF64 object");
        return include_object(o);
    }

    bool segment(Elf64_Phdr *ph, unsigned flags, size_t start) {
        for (InputObject *o = objects; o; o = o->next) {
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

    // First reserve one entry stub per pointer. Once all sections have
    // final addresses, fill each RIP-relative displacement in link order.
    bool lifetime_calls(size_t start, bool emit, bool no_runtime, bool finish) {
        size_t width = finish ? sizeof(fini_call) : sizeof(init_call);
        unsigned kind = finish ? SHT_FINI_ARRAY : SHT_INIT_ARRAY;
        for (InputObject *o = objects; o; o = o->next) {
            for (size_t i = 1; i < o->section_count; ++i) {
                InputSection *s = &o->sections[i];
                if (s->header.sh_type != kind || !(s->header.sh_flags & SHF_ALLOC)) continue;
                size_t count = s->header.sh_size / 8;
                if (!count) continue;
                if (no_runtime) return fail("initializers require the built-in startup code");
                if (!emit) {
                    if (count > (max_image - out->size) / width ||
                        !out->resize(out->size + count * width))
                        return fail("initializer table too large");
                    continue;
                }
                for (size_t j = 0; j < count; ++j) {
                    size_t slot = s->offset + 8 * j;
                    uint64_t target;
                    memcpy(&target, out->data + slot, 8);
                    if (target < base + objects_start || target >= base + objects_end)
                        return fail("invalid initializer target");
                    // Fill the exit sequence backwards, across objects as
                    // well as within a single translation unit.
                    if (finish) start -= width;
                    if (finish) memcpy(out->data + start, fini_call, width);
                    else memcpy(out->data + start, init_call, width);
                    uint32_t displacement = (uint32_t)(slot - (start + width));
                    memcpy(out->data + start + width - 4, &displacement, 4);
                    if (!finish) start += width;
                }
            }
        }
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
                int binding = ELF64_ST_BIND(s->st_info);
                // Even locally defined weak symbols must resolve through the
                // selected definition to share state across translation units.
                if (s->st_shndx == SHN_UNDEF || binding == STB_WEAK || binding == STB_GNU_UNIQUE) {
                    Definition *d = find(o->strings + s->st_name);
                    if (!d && binding != STB_WEAK)
                        return fail("undefined symbol");
                    value = d ? d->value : 0;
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
    if (!l.require_symbol(no_runtime ? "_start" : "main"))
        return false;
    for (size_t i = 0; i < count; ++i)
        if (!l.add(&objects[i]))
            return false;

    ObjectImage runtime = {}, abort_runtime = {}, allocation_runtime = {}, memory_runtime = {};
    bool aligned = !no_runtime && l.needed("aligned_alloc");
    bool resize = !no_runtime && l.needed("realloc");
    if (!no_runtime && (aligned || resize || l.needed("calloc") || l.needed("malloc") || l.needed("free")) &&
        !l.find("malloc") && !l.find("calloc") && !l.find("free") &&
        !l.find("realloc") && !l.find("aligned_alloc")) {
        TCPPState compiler = {};
        const char *options[2] = {};
        if (aligned) options[compiler.pp.define_count++] = "TCPP_USE_ALIGNED_ALLOC";
        if (resize) options[compiler.pp.define_count++] = "TCPP_USE_REALLOC";
        compiler.pp.defines = options;
        if (!tcpp_compile(&compiler, {allocation_source, sizeof(allocation_source) - 1},
                          &allocation_runtime) || !l.add(&allocation_runtime))
            return l.fail("cannot compile built-in allocation helpers");
    }
    if (!no_runtime && l.needed("abort")) {
        TCPPState compiler = {};
        if (!tcpp_compile(&compiler, {abort_source, sizeof(abort_source) - 1}, &abort_runtime) ||
            !l.add(&abort_runtime))
            return l.fail("cannot compile built-in abort");
    }
    if (!no_runtime && l.needed("puts")) {
        TCPPState compiler = {};
        if (!tcpp_compile(&compiler, {puts_source, sizeof(puts_source) - 1}, &runtime) ||
            !l.add(&runtime))
            return l.fail("cannot compile built-in puts");
    }
    if (!no_runtime) {
        const char *options[3] = {};
        size_t n = 0;
        if (l.needed("memcpy")) options[n++] = "TCPP_USE_MEMCPY";
        if (l.needed("memcmp")) options[n++] = "TCPP_USE_MEMCMP";
        if (l.needed("strlen")) options[n++] = "TCPP_USE_STRLEN";
        if (n) {
            TCPPState compiler = {};
            compiler.pp.defines = options;
            compiler.pp.define_count = n;
            if (!tcpp_compile(&compiler, {memory_source, sizeof(memory_source) - 1}, &memory_runtime) ||
                !l.add(&memory_runtime))
                return l.fail("cannot compile built-in memory helpers");
        }
    }
    Definition *entry = l.find(no_runtime ? "_start" : "main");
    if (!entry || !entry->section || !(entry->section->header.sh_flags & SHF_EXECINSTR))
        return l.fail("missing executable entry point");

    Elf64_Ehdr h = {};
    Elf64_Phdr ph[4] = {};
    const size_t start = round_up(sizeof(h) + sizeof(ph), 16);
    if (!output->resize(start)) return l.fail("out of memory");
    if (!l.lifetime_calls(start, false, no_runtime, false)) return false;
    const size_t main_start = output->size;
    if (!output->resize(main_start + (no_runtime ? 0 : sizeof(start_code))))
        return l.fail("out of memory");
    size_t after_main = output->size;
    if (!l.lifetime_calls(0, false, no_runtime, true)) return false;
    size_t fini_end = output->size;
    if (!no_runtime) {
        memcpy(output->data + main_start, start_code, sizeof(start_code));
        if (fini_end != after_main) {
            fini_end += sizeof(save_status);
            if (!output->resize(fini_end + sizeof(restore_status))) return l.fail("out of memory");
            memcpy(output->data + after_main, save_status, sizeof(save_status));
            memcpy(output->data + fini_end, restore_status, sizeof(restore_status));
        }
        size_t stop = output->size;
        if (!output->resize(stop + sizeof(exit_code))) return l.fail("out of memory");
        memcpy(output->data + stop, exit_code, sizeof(exit_code));
        if (!l.add_stub("__tcpp_syscall", syscall_code, sizeof(syscall_code)))
            return l.fail("cannot add Linux system call entry");
        if (!l.add_stub("read", read_code, sizeof(read_code)))
            return l.fail("cannot add built-in read");
        if (!l.add_stub("write", write_code, sizeof(write_code)))
            return l.fail("cannot add built-in write");
    }
    l.objects_start = output->size;
    if (!l.segment(&ph[0], PF_R | PF_X, 0)) return false;
    l.objects_end = output->size;
    if (!l.segment(&ph[1], PF_R, output->size) ||
        !l.segment(&ph[2], PF_R | PF_W, output->size))
        return false;
    ph[3].p_type = PT_GNU_STACK;
    ph[3].p_flags = PF_R | PF_W;
    ph[3].p_align = 16;
    for (Definition *d = l.definitions; d; d = d->next)
        if (d->section)
            d->value += base + d->section->offset;
    for (InputObject *o = l.objects; o; o = o->next)
        if (!l.relocate(o))
            return false;
    if (!no_runtime) {
        if (!l.lifetime_calls(start, true, false, false) ||
            !l.lifetime_calls(fini_end, true, false, true)) return false;
        uint32_t displacement = (uint32_t)(entry->value - (base + main_start + 20));
        memcpy(output->data + main_start + 16, &displacement, 4);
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
