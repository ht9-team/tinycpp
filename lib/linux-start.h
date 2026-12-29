#ifndef TCPP_LINUX_START_H
#define TCPP_LINUX_START_H

// Linux AMD64 process entry. The linker fills the call displacement.
static const unsigned char start_code[] = {
    0x31, 0xed,                   // xor ebp,ebp
    0x48, 0x8b, 0x3c, 0x24,       // mov rdi,[rsp]
    0x48, 0x8d, 0x74, 0x24, 0x08, // lea rsi,[rsp+8]
    0x48, 0x83, 0xe4, 0xf0,       // and rsp,-16
    0xe8, 0, 0, 0, 0,             // call main
    0x89, 0xc7,                   // mov edi,eax
    0xb8, 60, 0, 0, 0,            // SYS_exit
    0x0f, 0x05, 0xf4
};
static const unsigned char write_code[] = {
    0xb8, 1, 0, 0, 0, 0x0f, 0x05, 0xc3 // SYS_write
};

// Compile this source with TinyCPP only when puts is referenced.
static const char puts_source[] =
    "extern \"C\" int write(int, const char *, int);\n"
    "extern \"C\" int puts(const char *s) {\n"
    "  int length = 0; while (s[length]) ++length;\n"
    "  int sent = 0; while (sent < length) {\n"
    "    int n = write(1, s + sent, length - sent);\n"
    "    if (n <= 0) return -1;\n"
    "    sent += n;\n"
    "  }\n"
    "  return write(1, \"\\n\", 1) == 1 ? 0 : -1;\n"
    "}\n";
#endif
