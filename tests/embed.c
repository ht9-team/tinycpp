#include "libtcpp.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

int main(void) {
    const char source[] = "int main(){return 42;}";
    const size_t len = sizeof(source) - 1;
    unsigned char data[1024] = {0};
    TCPPResult result;
    const char mapped[] = "#define V 42\n#line 77 \"mapped.cpp\"\nint f(){return V\n  }\n";
    if (tcpp_compile_buffer(mapped, sizeof(mapped)-1, data, sizeof(data), &result)
            != TCPP_SOURCE_ERROR || result.line != 78 || result.column != 3 ||
            !result.message || data[0])
        return 10;
    const char anonymous[] = "static_assert(sizeof(__FILE__) == 9 && __LINE__ == 1);\n"
                             "static_assert(sizeof(__DATE__) == 12 && sizeof(__TIME__) == 9);\n"
                             "int main(){return __LINE__ != 3;}";
    if (tcpp_compile_buffer(anonymous, sizeof(anonymous)-1, NULL, 0, &result)
            != TCPP_BUFFER_TOO_SMALL)
        return 11;
    const char with_include[] = "#include <not-allowed.h>\n";
    const char probe[] = "#if __has_include(\"/etc/passwd\") || __has_include(<stdio.h>)\n"
                         "#error filesystem access\n#endif\nint main(){return 0;}";
    if (tcpp_compile_buffer(probe, sizeof(probe)-1, NULL, 0, &result) != TCPP_BUFFER_TOO_SMALL)
        return 8;
    const char with_macro[] = "#define VALUE 42\nint main(){return VALUE;}";
    if (tcpp_compile_buffer(with_include, sizeof(with_include)-1, data, sizeof(data), &result)
            != TCPP_SOURCE_ERROR || !result.message)
        return 6;
    if (tcpp_compile_buffer(with_macro, sizeof(with_macro)-1, NULL, 0, &result)
            != TCPP_BUFFER_TOO_SMALL)
        return 7;
    if (!tcpp_version()[0] ||
        tcpp_compile_buffer(NULL, 0, NULL, 0, &result) != TCPP_INVALID_ARGUMENT ||
        tcpp_compile_buffer(source, len, NULL, 0, &result) != TCPP_BUFFER_TOO_SMALL)
        return 1;
    size_t required = result.size;
    if (!required || required > sizeof(data) ||
        tcpp_compile_buffer(source, len, data, required - 1, &result) != TCPP_BUFFER_TOO_SMALL ||
        data[0] != 0)
        return 2;
    if (tcpp_compile_buffer(source, len - 1, data, required, &result) != TCPP_SOURCE_ERROR ||
        !result.message || result.line != 1 || result.column != len || data[0] != 0)
        return 3;
    if (tcpp_compile_buffer(source, len, data, required, &result) != TCPP_OK ||
        result.size != required || result.message)
        return 4;
#ifdef _WIN32
    if (_setmode(_fileno(stdout), _O_BINARY) == -1)
        return 9;
#endif
    return fwrite(data, 1, result.size, stdout) == result.size ? 0 : 5;
}
