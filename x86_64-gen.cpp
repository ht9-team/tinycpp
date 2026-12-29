#include "tcpp.h"

void x86_64_generate(const Function *fn, FunctionCode *code) {
    // System V AMD64 returns int in eax. This leaf needs no stack frame.
    const uint32_t imm = (uint32_t)fn->result.value;
    code->symbol = fn->symbol;
    code->bytes[0] = 0xb8; // mov eax, imm32
    for (unsigned i = 0; i < 4; ++i)
        code->bytes[1 + i] = (unsigned char)(imm >> (8 * i));
    code->bytes[5] = 0xc3; // ret
    code->size = 6;
}
