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
};

static void help() {
    puts("TinyCPP " TCPP_VERSION "  (Linux x86-64 ELF)\n"
         "Usage: tcpp -c FILE [-o OUTPUT] [options]\n"
         "  -c FILE              compile one file, no linking\n"
         "  -o OUTPUT            object path (default: a.o)\n"
         "  -h, --help           show this help\n"
         "  --version, --verison show build version\n"
         "  -d                   detailed logging (default: off)\n"
         "  -color               color on supported terminals (default: off)\n"
         "  -fpass=stats         function and code sizes (default: off, requires WITH_PASSES=1)\n"
         "Examples:\n"
         "  tcpp -c main.cpp\n"
         "  tcpp -c main.cpp -o main.o -d -color -fpass=stats");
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
    opt.output = "a.o";
    bool compile = false;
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
    if (!compile || !opt.input || !*opt.output) {
        log_line(&opt, "ERROR", "expected -c FILE [-o OUTPUT] (see -h)");
        return 2;
    }
    TCPPState state = {};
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
    bool ok = tcpp_compile(&state, source, &obj);
    free((void *)source.data);
    if (!ok) {
        Diagnostic d = state.error;
        log_line(&opt, "ERROR", "%s:%zu:%zu: %s", opt.input, d.at.line, d.at.column, d.message);
        return 1;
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
