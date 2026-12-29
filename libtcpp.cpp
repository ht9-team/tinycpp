#include "tcpp.h"
#include "libtcpp.h"
#include "version.h"
#include <string.h>

bool tcpp_compile(TCPPState *state, Source source, ObjectImage *out) {
    state->error = {};
    out->size = 0;
#ifdef TCPP_WITH_PASSES
    state->stats = {};
#endif
    Function fn = {};
    if (!parse_function(source, &fn, &state->error))
        return false;

#ifdef TCPP_WITH_PASSES
    const Pass *pass = state->pass;
    if (pass && pass->on_function)
        pass->on_function(&state->stats, &fn);
#endif

    FunctionCode code = {};
    x86_64_generate(&fn, &code);

#ifdef TCPP_WITH_PASSES
    if (pass && pass->on_x86_64_code)
        pass->on_x86_64_code(&state->stats, &code);
#endif
    if (!write_elf64(out, &code)) {
        state->error = {{1, 1}, "object exceeds M0 output capacity"};
        return false;
    }
    return true;
}

const char *tcpp_version(void) {
    return TCPP_VERSION;
}

TCPPStatus tcpp_compile_buffer(const char *source, size_t length,
                               unsigned char *output, size_t capacity,
                               TCPPResult *result) {
    if (!result)
        return TCPP_INVALID_ARGUMENT;
    *result = {};
    if (!source || (!output && capacity)) {
        result->message = "invalid buffer";
        return TCPP_INVALID_ARGUMENT;
    }
    TCPPState state = {};
    ObjectImage image = {};
    if (!tcpp_compile(&state, {source, length}, &image)) {
        result->message = state.error.message;
        result->line = state.error.at.line;
        result->column = state.error.at.column;
        return TCPP_SOURCE_ERROR;
    }
    result->size = image.size;
    if (capacity < image.size) {
        result->message = "output buffer too small";
        return TCPP_BUFFER_TOO_SMALL;
    }
    memcpy(output, image.data, image.size);
    return TCPP_OK;
}
