#include "tcpp.h"
#include "libtcpp.h"
#include "version.h"
#include <string.h>

static bool needs_preprocessing(Source source) {
    if (memchr(source.data, '#', source.size)) return true;
    // All predefined macro names start with __. A headerless source can
    // still depend on them, even without a single preprocessor directive.
    for (size_t i = 1; i < source.size; ++i) {
        if (source.data[i - 1] == '%' && source.data[i] == ':') return true;
        if (source.data[i - 1] == '_' && source.data[i] == '_') return true;
        if (source.data[i - 1] == 92 && (source.data[i] == '\n' || source.data[i] == '\r'))
            return true;
    }
    return false;
}

bool tcpp_compile(TCPPState *state, Source source, ObjectImage *out) {
    state->error = {};
    out->size = 0;
#ifdef TCPP_WITH_PASSES
    state->stats = {};
#endif
    state->error_file[0] = 0;
    Unit unit = {};
    ObjectImage expanded = {};
    if (state->pp.define_count || state->pp.forced_count || needs_preprocessing(source)) {
        if (!preprocess(state, source, &expanded, &unit))
            return false;
        source = {expanded.size ? (const char *)expanded.data : "", expanded.size};
    }
    if (!parse_unit(state, source, &unit)) {
#ifdef TCPP_WITH_PASSES
        state->stats = {};
#endif
        return false;
    }
#ifdef TCPP_WITH_PASSES
    if (state->pass && state->pass->finish_x86_64 &&
        !state->pass->finish_x86_64(&state->stats, &unit, state->seed)) {
        state->error = {{1, 1}, "invalid function layout"};
        return false;
    }
#endif
    if (!write_elf64(out, &unit)) {
        state->error = {{1, 1}, "cannot allocate object image"};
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
