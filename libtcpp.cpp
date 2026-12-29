#include "tcpp.h"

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
