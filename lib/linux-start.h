#ifndef TCPP_LINUX_START_H
#define TCPP_LINUX_START_H

// Linux provides a 16-byte-aligned stack. Restore argc/argv/envp for
// each System V initializer without consuming any of the entry stack.
static const unsigned char init_call[] = {
    0x48, 0x8b, 0x3c, 0x24,             // mov rdi,[rsp]
    0x48, 0x8d, 0x74, 0x24, 0x08,       // lea rsi,[rsp+8]
    0x48, 0x8d, 0x54, 0xfe, 0x08,       // lea rdx,[rsi+rdi*8+8]
    0xff, 0x15, 0, 0, 0, 0              // call [rip+disp32]
};

// Linux AMD64 process entry. The linker fills the call displacement.
static const unsigned char start_code[] = {
    0x31, 0xed,                   // xor ebp,ebp
    0x48, 0x8b, 0x3c, 0x24,       // mov rdi,[rsp]
    0x48, 0x8d, 0x74, 0x24, 0x08, // lea rsi,[rsp+8]
    0x48, 0x83, 0xe4, 0xf0,       // and rsp,-16
    0xe8, 0, 0, 0, 0              // call main
};
// Two pushes keep the stack aligned while preserving main's return value.
static const unsigned char save_status[] = {0x50, 0x50};
static const unsigned char fini_call[] = {0xff, 0x15, 0, 0, 0, 0};
static const unsigned char restore_status[] = {0x58, 0x58};
static const unsigned char exit_code[] = {
    0x89, 0xc7,                   // mov edi,eax
    0xb8, 60, 0, 0, 0,            // SYS_exit
    0x0f, 0x05, 0xf4
};
// Raw descriptor I/O. Retry -EINTR, returning other kernel results unchanged.
static const unsigned char read_code[] = {
    0x31, 0xc0,                   // xor eax,eax (SYS_read)
    0x0f, 0x05,                   // syscall
    0x48, 0x83, 0xf8, 0xfc,       // cmp rax,-4
    0x74, 0xf6, 0xc3              // je read; ret
};
static const unsigned char write_code[] = {
    0xb8, 1, 0, 0, 0,             // mov eax,1 (SYS_write)
    0x0f, 0x05,                   // syscall
    0x48, 0x83, 0xf8, 0xfc,       // cmp rax,-4
    0x74, 0xf3, 0xc3              // je write; ret
};

// Adapt the SysV function ABI to Linux's six-argument syscall ABI.
static const unsigned char syscall_code[] = {
    0x48, 0x89, 0xf8,       // rax = rdi
    0x48, 0x89, 0xf7,       // rdi = rsi
    0x48, 0x89, 0xd6,       // rsi = rdx
    0x48, 0x89, 0xca,       // rdx = rcx
    0x4d, 0x89, 0xc2,       // r10 = r8
    0x4d, 0x89, 0xc8,       // r8 = r9
    0x4c, 0x8b, 0x4c, 0x24, 0x08, // r9 = [rsp+8]
    0x0f, 0x05, 0xc3
};

// Deliver SIGABRT to the calling process and exit if a handler returns.
static const char abort_source[] =
    "extern \"C\" long __tcpp_syscall(long, ...);\n"
    "extern \"C\" void abort() {\n"
    "  long pid = __tcpp_syscall(39);\n"
    "  __tcpp_syscall(62, pid, 6);\n"
    "  __tcpp_syscall(60, 134);\n"
    "  for (;;) {}\n"
    "}\n";

// The fallback allocator is linked as a family. A program with its own
// allocator must supply its matching deallocator. Anonymous pages start zeroed.
// Keep the header on the page containing p[-1], even for page alignment.
static const char allocation_source[] =
    "extern \"C\" long __tcpp_syscall(long, long, long, long, long, long, long);\n"
    "static void *__tcpp_map(unsigned long size, unsigned long prefix) {\n"
    "  if (!size) size = 1;\n"
    "  if (size > ~0UL - prefix) return nullptr;\n"
    "  unsigned long bytes = size + prefix;\n"
    "  long addr = __tcpp_syscall(9, 0, bytes, 3, 34, -1, 0);\n"
    "  if (addr < 0) return nullptr;\n"
    "  *(unsigned long *)addr = bytes; return (unsigned char *)addr + prefix;\n"
    "}\n"
    "extern \"C\" void *calloc(unsigned long n, unsigned long size) {\n"
    "  if (n && size > ~0UL / n) return nullptr;\n"
    "  return __tcpp_map(n * size, 16);\n"
    "}\n"
    "extern \"C\" void *malloc(unsigned long size) { return __tcpp_map(size, 16); }\n"
    "extern \"C\" void free(void *p) {\n"
    "  if (!p) return;\n"
    "  unsigned long *base = (unsigned long *)(((unsigned long)p - 1) & ~4095UL);\n"
    "  __tcpp_syscall(11, (long)base, *base, 0, 0, 0, 0);\n"
    "}\n"
    "#ifdef TCPP_USE_ALIGNED_ALLOC\n"
    "extern \"C\" void *aligned_alloc(unsigned long a, unsigned long size) {\n"
    "  if (!a || a > 4096 || (a & (a - 1)) || (size & (a - 1))) return nullptr;\n"
    "  return __tcpp_map(size, a < 16 ? 16UL : a);\n"
    "}\n"
    "#endif\n"
    "#ifdef TCPP_USE_REALLOC\n"
    "extern \"C\" void *realloc(void *p, unsigned long size) {\n"
    "  if (!p) return malloc(size);\n"
    "  if (!size) { free(p); return nullptr; }\n"
    "  unsigned long start = ((unsigned long)p - 1) & ~4095UL;\n"
    "  unsigned long prefix = (unsigned long)p - start;\n"
    "  unsigned long capacity = *(unsigned long *)start - prefix;\n"
    "  if (size <= capacity) return p;\n"
    "  unsigned char *out = (unsigned char *)__tcpp_map(size, prefix);\n"
    "  if (!out) return nullptr;\n"
    "  for (unsigned long i=0; i<capacity; ++i) out[i] = ((unsigned char *)p)[i];\n"
    "  free(p); return out;\n"
    "}\n"
    "#endif\n";

// Compile only the missing byte operations, even when a user supplies
// some of these functions in an object or archive.
static const char memory_source[] =
    "#ifdef TCPP_USE_MEMCPY\n"
    "extern \"C\" void *memcpy(void *dst, const void *src, unsigned long n) {\n"
    "  unsigned char *to = (unsigned char *)dst;\n"
    "  const unsigned char *from = (const unsigned char *)src;\n"
    "  for (unsigned long i = 0; i < n; ++i) to[i] = from[i];\n"
    "  return dst;\n"
    "}\n"
    "#endif\n"
    "#ifdef TCPP_USE_MEMCMP\n"
    "extern \"C\" int memcmp(const void *a, const void *b, unsigned long n) {\n"
    "  const unsigned char *x = (const unsigned char *)a;\n"
    "  const unsigned char *y = (const unsigned char *)b;\n"
    "  for (unsigned long i = 0; i < n; ++i) if (x[i] != y[i]) return x[i] - y[i];\n"
    "  return 0;\n"
    "}\n"
    "#endif\n"
    "#ifdef TCPP_USE_STRLEN\n"
    "extern \"C\" unsigned long strlen(const char *s) {\n"
    "  unsigned long n = 0; while (s[n]) ++n; return n;\n"
    "}\n"
    "#endif\n";

// Compile this source with TinyCPP only when puts is referenced.
static const char puts_source[] =
    "extern \"C\" long write(int, const void *, unsigned long);\n"
    "extern \"C\" int puts(const char *s) {\n"
    "  unsigned long length = 0; while (s[length]) ++length;\n"
    "  unsigned long sent = 0; while (sent < length) {\n"
    "    long n = write(1, s + sent, length - sent);\n"
    "    if (n <= 0) return -1;\n"
    "    sent += n;\n"
    "  }\n"
    "  return write(1, \"\\n\", 1) == 1 ? 0 : -1;\n"
    "}\n";
#endif
