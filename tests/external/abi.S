/* The original C fixtures declare these names without extern "C". Tail
 * jumps preserve every argument register and the original stack alignment. */
.text
#ifdef CHECK_STACK
.globl _Z14even_argumentsiiiiiiii
_Z14even_argumentsiiiiiiii:
    jmp even_arguments
.globl _Z13odd_argumentsiiiiiiiii
_Z13odd_argumentsiiiiiiiii:
    jmp odd_arguments
#else
.globl _Z7putchari
_Z7putchari:
    jmp putchar@PLT
#endif
.section .note.GNU-stack,"",@progbits
