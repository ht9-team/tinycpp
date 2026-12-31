#ifndef TCPP_H
#define TCPP_H

#include "tcppast.h"

struct FunctionCode {
    const char *symbol;
    const unsigned char *bytes;
    size_t size;
};

#ifdef TCPP_WITH_PASSES
#include "tcpppass.h"
#endif

struct IncludeFile {
    const char *path;
    Source contents;
};

struct ForcedHeader {
    const char *path;
    bool macros_only;
};

struct PPOptions {
    const char *input;
    const char **defines;
    size_t define_count;
    void *context;
    // A null output requests a lookup only, without reading or recording a dependency.
    bool (*include)(void *, Arena *, const char *, const char *, bool, IncludeFile *);
    const bool *undefines;
    const ForcedHeader *forced;
    size_t forced_count;
    const char *timestamp; // optional driver snapshot, YYYY-MM-DD HH:MM:SS
};

struct TCPPState {
    PPOptions pp;
    char error_file[1024];
    Diagnostic error;
#ifdef TCPP_WITH_PASSES
    const Pass *pass;
    size_t seed;
    PassStats stats;
#endif
};

bool preprocess(TCPPState *state, Source source, ObjectImage *out, Unit *unit = nullptr);
bool decode_filename(Token token, ObjectImage *text);
void source_location(TCPPState *state, Source source, SourceMap *map);
bool condition_value(Source source, bool *value);
bool parse_unit(TCPPState *state, Source source, Unit *unit);
bool tcpp_compile(TCPPState *state, Source source, ObjectImage *out);

#endif
