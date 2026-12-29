#include "tcpp.h"
#include "version.h"
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

struct Options {
    const char *input;
    const char *output;
    bool debug;
    bool color;
    bool stats;
    const char *directories[64];
    size_t directory_count;
    const char *defines[64];
    size_t define_count;
};

static void help() {
    puts("TinyCPP " TCPP_VERSION "  (Linux x86-64 ELF)\n"
         "Usage: tcpp (-c | -E) FILE [-o OUTPUT] [options]\n"
         "  -c FILE              compile one file, no linking\n"
         "  -E FILE              preprocess only (default: stdout)\n"
         "  -I DIR               header search path (default: no added directories)\n"
         "  -D NAME[=VALUE]      define a macro (default value: 1)\n"
         "  -o OUTPUT            output path (default for -c: a.o)\n"
         "  -h, --help           show this help\n"
         "  --version, --verison show build version\n"
         "  -d                   detailed logging (default: off)\n"
         "  -color               color on supported terminals (default: off)\n"
         "  -fpass=stats         function and code sizes (default: off, requires WITH_PASSES=1)\n"
         "Examples:\n"
         "  tcpp -c main.cpp\n"
         "  tcpp -E main.cpp -I include -DDEBUG=1 -o main.ii\n"
         "  tcpp -c main.cpp -I include -DDEBUG=1 -o main.o -d -color -fpass=stats");
}

static void log_line(const Options *opt, const char *level, const char *fmt, ...) {
    time_t now = time(nullptr);
    struct tm local = {};
    localtime_r(&now, &local);
    char stamp[32];
    strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);
    fprintf(stderr, "%s %s[%s]%s ", stamp, opt->color ? "\033[36m" : "",
            level, opt->color ? "\033[0m" : "");
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
}

static bool read_source(const char *path, Source *source) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    long size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    if (size < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return false;
    }
    char *data = (char *)malloc((size_t)size + 1);
    bool ok = data && fread(data, 1, (size_t)size, f) == (size_t)size;
    fclose(f);
    if (!ok) {
        free(data);
        return false;
    }
    data[size] = 0;
    *source = {data, (size_t)size};
    return true;
}

static bool read_header(void *context, Arena *arena, const char *parent,
                        const char *name, bool system, IncludeFile *file) {
    Options *opt = (Options *)context;
    const char *slash = strrchr(parent, '/');
    for (size_t i = 0; i <= opt->directory_count; ++i) {
        if (i == 0 && system && name[0] != '/')
            continue;
        const char *dir = i ? opt->directories[i - 1] : parent;
        size_t prefix = i ? strlen(dir) : slash ? (size_t)(slash - parent + 1) : 0;
        if (name[0] == '/') {
            if (i)
                break;
            prefix = 0;
        }
        char *path = (char *)arena->alloc(prefix + strlen(name) + 2);
        if (!path)
            return false;
        memcpy(path, dir, prefix);
        if (prefix && path[prefix - 1] != '/')
            path[prefix++] = '/';
        strcpy(path + prefix, name);
        Source source;
        if (!read_source(path, &source))
            continue;
        char *copy = (char *)arena->alloc(source.size + 1);
        if (copy)
            memcpy(copy, source.data, source.size);
        free((void *)source.data);
        if (!copy)
            return false;
        *file = {path, {copy, source.size}};
        return true;
    }
    return false;
}

static bool save_object(const Options *opt, const ObjectImage *obj) {
    struct stat src, dest;
    if (stat(opt->input, &src) != 0)
        return false;
    if (lstat(opt->output, &dest) == 0) {
        if (!S_ISREG(dest.st_mode) ||
            (src.st_dev == dest.st_dev && src.st_ino == dest.st_ino)) {
            errno = EINVAL;
            return false;
        }
    } else if (errno != ENOENT) {
        return false;
    }

    char *tmp = (char *)malloc(strlen(opt->output) + sizeof(".XXXXXX"));
    if (!tmp)
        return false;
    strcpy(tmp, opt->output);
    strcat(tmp, ".XXXXXX");
    int fd = mkstemp(tmp);
    bool ok = false;
    if (fd >= 0) {
        ssize_t n = write(fd, obj->data, obj->size);
        ok = close(fd) == 0 && n == (ssize_t)obj->size && rename(tmp, opt->output) == 0;
        if (!ok)
            unlink(tmp);
    }
    free(tmp);
    return ok;
}

int main(int argc, char **argv) {
    Options opt = {};
    bool compile = false, pp_only = false;
    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (!strcmp(arg, "-h") || !strcmp(arg, "--help")) {
            help();
            return 0;
        } else if (!strcmp(arg, "--version") || !strcmp(arg, "--verison")) {
            puts("TinyCPP " TCPP_VERSION);
            return 0;
        } else if (!strcmp(arg, "-d")) {
            opt.debug = true;
        } else if (!strcmp(arg, "-color")) {
            const char *term = getenv("TERM");
            opt.color = isatty(STDERR_FILENO) && !getenv("NO_COLOR") &&
                        term && strcmp(term, "dumb");
        } else if (!strcmp(arg, "-E")) {
            pp_only = true;
        } else if (!strncmp(arg, "-I", 2) || !strncmp(arg, "-D", 2)) {
            const char *value = arg[2] ? arg + 2 : i + 1 < argc ? argv[++i] : nullptr;
            if (!value || !*value || (arg[1] == 'I' ? opt.directory_count : opt.define_count) == 64) {
                log_line(&opt, "ERROR", "expected a value for -%c (limit 64)", arg[1]);
                return 2;
            }
            if (arg[1] == 'I')
                opt.directories[opt.directory_count++] = value;
            else
                opt.defines[opt.define_count++] = value;
        } else if (!strcmp(arg, "-c")) {
            compile = true;
        } else if (!strcmp(arg, "-o") && i + 1 < argc) {
            opt.output = argv[++i];
        } else if (!strcmp(arg, "-fpass=stats")) {
            opt.stats = true;
        } else if (*arg != '-' && !opt.input) {
            opt.input = arg;
        } else {
            log_line(&opt, "ERROR", "invalid argument '%s' (see -h)", arg);
            return 2;
        }
    }
    if (!opt.output && compile)
        opt.output = "a.o";
    if (compile == pp_only || !opt.input || (opt.output && !*opt.output) ||
        (pp_only && opt.stats)) {
        log_line(&opt, "ERROR", "expected -c or -E FILE [-o OUTPUT] (see -h)");
        return 2;
    }
    TCPPState state = {};
    state.pp = {opt.input, opt.defines, opt.define_count, &opt, read_header};
    if (opt.stats) {
#ifdef TCPP_WITH_PASSES
        state.pass = &stats_pass;
#else
        log_line(&opt, "ERROR", "stats requires WITH_PASSES=1");
        return 2;
#endif
    }
    Source source = {};
    if (!read_source(opt.input, &source)) {
        log_line(&opt, "ERROR", "cannot read %s", opt.input);
        return 1;
    }
    if (opt.debug)
        log_line(&opt, "DEBUG", "target=x86_64-linux-gnu input_bytes=%zu", source.size);
    ObjectImage obj = {};
    bool ok = pp_only ? preprocess(&state, source, &obj) : tcpp_compile(&state, source, &obj);
    free((void *)source.data);
    if (!ok) {
        Diagnostic d = state.error;
        log_line(&opt, "ERROR", "%s:%zu:%zu: %s", state.error_file[0] ? state.error_file : opt.input,
                 d.at.line, d.at.column, d.message);
        return 1;
    }
    if (!opt.output) {
        if ((obj.size && fwrite(obj.data, 1, obj.size, stdout) != obj.size) || fflush(stdout)) {
            log_line(&opt, "ERROR", "cannot write preprocessed source");
            return 1;
        }
        return 0;
    }
    if (!save_object(&opt, &obj)) {
        log_line(&opt, "ERROR", "cannot write %s: %s", opt.output, strerror(errno));
        return 1;
    }
#ifdef TCPP_WITH_PASSES
    if (opt.stats)
        log_line(&opt, "STATS", "functions=%zu text_bytes=%zu",
                 state.stats.functions, state.stats.text_bytes);
#endif
    log_line(&opt, "INFO", "wrote %s (%zu bytes)", opt.output, obj.size);
    return 0;
}
