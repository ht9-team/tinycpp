#include "tcpp.h"
#include "version.h"
#include "shared/config/settings.h"
#include "tcpplink.h"
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

struct Dependency {
    const char *path;
    Dependency *next;
};

struct Options {
    Arena *paths;
    Dependency *headers, *last_header, *responses;
    bool dependencies, scan_only, phony;
    const char *depfile;
    const char *targets[64];
    bool quote_target[64];
    size_t target_count;
    const char *inputs[64];
    bool library[64];
    const char *library_dirs[64];
    size_t library_count;
    size_t count;
    bool no_runtime;
    bool link;
    const char *output;
    bool debug;
    bool color;
    bool stats, layout, has_seed;
    size_t seed;
    const char *directories[64];
    size_t directory_count;
    const char *defines[64];
    bool undefines[64];
    size_t define_count;
    ForcedHeader forced[64];
    size_t forced_count;
};

static void help() {
    puts("TinyCPP " TCPP_VERSION "  (Linux x86-64 ELF)\n"
         "Usage: tcpp [options] FILE... [-o OUTPUT]\n"
         "  FILE...              link sources, ELF64 objects and archives (default: a.out, max 64)\n"
         "  @FILE                expand quoted arguments (off, max depth 16, 4096 arguments)\n"
         "  -std=c++17           select C++17 mode (default, partial language support)\n"
         "  -fsyntax-only        check sources without writing or linking (default: off)\n"
         "  -static              link a static executable (default)\n"
         "  -run FILE [ARGS...]  execute a trusted program, remaining arguments go to it\n"
         "  -L DIR               static library search path (default: no directories)\n"
         "  -l NAME              resolve libNAME.a in -L paths at this input position\n"
         "  -nostdlib            omit built-in runtime, require _start\n"
         "  -c FILE              compile one file, no linking\n"
         "  -M, -MM              only list dependencies for one source (default: stdout)\n"
         "  -MD, -MMD            write dependencies with -c (off, no system paths)\n"
         "  -MF FILE             dependency file (- for stdout, default with -c: .d)\n"
         "  -MT TARGET           literal Make target (repeatable, max 64 with -MQ)\n"
         "  -MQ TARGET           Make-escaped target (default: object name)\n"
         "  -MP                  add empty rules for headers (default: off)\n"
         "  -E FILE              preprocess only (default: stdout)\n"
         "  -I DIR               header search path (default: no added directories)\n"
         "  -imacros FILE         load macros before forced includes (default: none)\n"
         "  -include FILE         include before each source (default: none, 64 combined)\n"
         "  -D NAME[=VALUE]      define a macro (default value: 1)\n"
         "  -U NAME              undefine a macro in argument order (default: none)\n"
         "  -o OUTPUT            output path (default for -c: a.o)\n"
         "  -h, --help           show this help\n"
         "  --version, --verison show build version\n"
         "  -d                   detailed logging (default: off)\n"
         "  --config FILE        read validated JSON diagnostics (default: no file)\n"
         "  -color               color on supported terminals (default: off)\n"
         "  -fpass=stats         function and code sizes (default: off, requires WITH_PASSES=1)\n"
         "  -fpass=layout        test function placement (off, WITH_PASSES=1, requires -fseed)\n"
         "  -fseed=N             layout index, decimal 0..2147483647 (no default)\n"
         "Examples:\n"
         "  tcpp main.cpp -o hello\n"
         "  tcpp -std=c++17 -fsyntax-only main.cpp library.cpp\n"
         "  tcpp -imacros options.h -include prefix.h -c main.cpp -o main.o\n"
         "  tcpp @compile.rsp -UDEBUG -c main.cpp -o main.o\n"
         "  tcpp -run main.cpp first second\n"
         "  tcpp -c main.cpp\n"
         "  tcpp -MM main.cpp -MQ 'build dir/main.o' -MF main.d\n"
         "  tcpp -c main.cpp -MMD -MP -MF main.d -MT main.o -o main.o\n"
         "  tcpp main.o -Llib -lwide -o demo\n"
         "  tcpp -c library.cpp -fpass=layout -fseed=1 -o layout.o\n"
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

static bool read_source(const char *path, Source *source, size_t limit = SIZE_MAX) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    long size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    if (size < 0 || (size_t)size > limit || fseek(f, 0, SEEK_SET) != 0) {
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

// Response files are transient build inputs. Protect them from output
// replacement without adding them to Make dependency lists.
struct Arguments {
    char *items[4097];
    int count, files;
    size_t bytes;
    bool run, option_value;

    bool add(Options *opt, char *arg, int depth) {
        if (run || option_value || arg[0] != '@' || !arg[1]) {
            if (count == 4096) return false;
            items[count++] = arg;
            if (option_value) option_value = false;
            else if (!strcmp(arg, "-run")) run = true;
            else option_value = !strcmp(arg, "-o") || !strcmp(arg, "--config") ||
                                !strcmp(arg, "-include") || !strcmp(arg, "-imacros") ||
                                !strcmp(arg, "-D") || !strcmp(arg, "-U") || !strcmp(arg, "-I") ||
                                !strcmp(arg, "-L") || !strcmp(arg, "-l") ||
                                !strcmp(arg, "-MF") || !strcmp(arg, "-MT") || !strcmp(arg, "-MQ");
            return true;
        }
        if (depth >= 16 || ++files > 256) return false;
        Source file;
        if (!read_source(arg + 1, &file, 4194304 - bytes)) return false;
        bytes += file.size;
        Dependency *input = (Dependency *)opt->paths->alloc(sizeof(Dependency));
        char *text = (char *)opt->paths->alloc(file.size + 1);
        if (text) memcpy(text, file.data, file.size);
        free((void *)file.data);
        if (!text || !input || memchr(text, 0, file.size)) return false;
        input->path = arg + 1;
        input->next = opt->responses;
        opt->responses = input;
        // Unquote in place. Quotes can start midway through an option.
        size_t i = 0;
        while (i < file.size) {
            char ch = text[i];
            if (ch == ' ' || (ch >= '\t' && ch <= '\r')) {
                ++i;
                continue;
            }
            char *start = text + i;
            size_t end = i;
            char quote = 0;
            while (i < file.size) {
                ch = text[i++];
                if (!quote && (ch == ' ' || (ch >= '\t' && ch <= '\r'))) break;
                if (ch == 92) {
                    if (i == file.size) return false;
                    ch = text[i++];
                } else if (quote && ch == quote) {
                    quote = 0;
                    continue;
                } else if (!quote && (ch == 39 || ch == '"')) {
                    quote = ch;
                    continue;
                }
                text[end++] = ch;
            }
            if (quote) return false;
            text[end] = 0;
            if (!add(opt, start, depth + 1)) return false;
        }
        return true;
    }
};

static const char *find_library(Options *opt, Arena *arena, const char *name) {
    if (memchr(name, '/', strlen(name)))
        return nullptr;
    for (size_t i = 0; i < opt->library_count; ++i) {
        const char *dir = opt->library_dirs[i];
        char *path = (char *)arena->alloc(strlen(dir) + strlen(name) + sizeof("/lib.a"));
        if (!path)
            return nullptr;
        strcpy(path, dir);
        strcat(path, "/lib");
        strcat(path, name);
        strcat(path, ".a");
        struct stat info;
        if (!stat(path, &info) && S_ISREG(info.st_mode))
            return path;
    }
    return nullptr;
}

static bool remember_header(Options *opt, const char *path) {
    for (Dependency *d = opt->headers; d; d = d->next)
        if (!strcmp(d->path, path)) return true;
    Dependency *d = (Dependency *)opt->paths->alloc(sizeof(Dependency));
    char *name = (char *)opt->paths->alloc(strlen(path) + 1);
    if (!d || !name) return false;
    d->path = strcpy(name, path);
    if (opt->last_header) opt->last_header->next = d;
    else opt->headers = d;
    opt->last_header = d;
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
        if (!file) {
            struct stat info;
            if (stat(path, &info) || !S_ISREG(info.st_mode)) continue;
            FILE *probe = fopen(path, "rb");
            if (!probe) continue;
            fclose(probe);
            return true;
        }
        Source source;
        if (!read_source(path, &source))
            continue;
        char *copy = (char *)arena->alloc(source.size + 1);
        if (copy)
            memcpy(copy, source.data, source.size);
        free((void *)source.data);
        if (!copy)
            return false;
        if (!remember_header(opt, path)) return false;
        *file = {path, {copy, source.size}};
        return true;
    }
    return false;
}

static bool valid_destination(const Options *opt, const char *path) {
    struct stat dest;
    if (lstat(path, &dest) == 0) {
        if (!S_ISREG(dest.st_mode)) {
            errno = EINVAL;
            return false;
        }
        for (size_t i = 0; i < opt->count; ++i) {
            struct stat src;
            if (stat(opt->inputs[i], &src) != 0)
                return false;
            if (src.st_dev == dest.st_dev && src.st_ino == dest.st_ino) {
                errno = EINVAL;
                return false;
            }
        }
        for (Dependency *d = opt->responses; d; d = d->next) {
            struct stat src;
            if (stat(d->path, &src) != 0) return false;
            if (src.st_dev == dest.st_dev && src.st_ino == dest.st_ino) {
                errno = EINVAL;
                return false;
            }
        }
        for (Dependency *d = opt->headers; d; d = d->next) {
            struct stat src;
            if (stat(d->path, &src) != 0) return false;
            if (src.st_dev == dest.st_dev && src.st_ino == dest.st_ino) {
                errno = EINVAL;
                return false;
            }
        }
    } else if (errno != ENOENT) {
        return false;
    }
    return true;
}

static bool save_object(const Options *opt, const ObjectImage *obj) {
    if (!valid_destination(opt, opt->output)) return false;
    char *tmp = (char *)malloc(strlen(opt->output) + sizeof(".XXXXXX"));
    if (!tmp)
        return false;
    strcpy(tmp, opt->output);
    strcat(tmp, ".XXXXXX");
    int fd = mkstemp(tmp);
    bool ok = false;
    if (fd >= 0) {
        size_t done = 0;
        while (done < obj->size) {
            ssize_t n = write(fd, obj->data + done, obj->size - done);
            if (n < 0 && errno == EINTR)
                continue;
            if (n <= 0)
                break;
            done += (size_t)n;
        }
        ok = done == obj->size && (!opt->link || fchmod(fd, S_IRWXU) == 0);
        if (close(fd) != 0)
            ok = false;
        if (ok)
            ok = rename(tmp, opt->output) == 0;
        if (!ok) {
            int saved = errno;
            unlink(tmp);
            errno = saved;
        }
    }
    free(tmp);
    return ok;
}

static bool dep_text(ObjectImage *out, const char *s, bool escape) {
    size_t pos = out->size;
    size_t len = strlen(s);
    if (len > (INT32_MAX - pos) / 2 || !out->resize(pos + 2 * len)) return false;
    for (size_t i = 0; i < len; ++i) {
        char c = s[i];
        if (escape && (c == '\r' || c == '\n')) return false;
        if (escape && (c == ' ' || c == '\t' || c == '#' || c == ':' || c == 92))
            out->data[pos++] = 92;
        if (escape && c == '$') out->data[pos++] = '$';
        out->data[pos++] = c;
    }
    out->size = pos;
    return true;
}

static bool parent_info(Arena *arena, const char *path, struct stat *info) {
    const char *slash = strrchr(path, '/');
    if (!slash) return stat(".", info) == 0;
    size_t len = slash - path + 1;
    char *dir = (char *)arena->alloc(len + 1);
    if (!dir) return false;
    memcpy(dir, path, len);
    return stat(dir, info) == 0;
}

static const char *replace_extension(Arena *arena, const char *path, const char *suffix) {
    const char *slash = strrchr(path, '/');
    const char *name = slash ? slash + 1 : path;
    const char *dot = strrchr(name, '.');
    size_t len = dot && dot != name ? (size_t)(dot - path) : strlen(path);
    char *out = (char *)arena->alloc(len + strlen(suffix) + 1);
    if (!out) return nullptr;
    memcpy(out, path, len);
    strcpy(out + len, suffix);
    return out;
}

static bool save_dependencies(Options *opt) {
    const char *object = opt->output;
    if (opt->scan_only) {
        if (!opt->depfile) opt->depfile = object ? object : "-";
        const char *input = opt->inputs[0];
        const char *slash = strrchr(input, '/');
        object = replace_extension(opt->paths, slash ? slash + 1 : input, ".o");
        if (!object) return false;
    } else if (!opt->depfile) {
        opt->depfile = replace_extension(opt->paths, object, ".d");
        if (!opt->depfile) return false;
    }
    bool stream = !strcmp(opt->depfile, "-");
    if (!opt->scan_only) {
        if (!valid_destination(opt, object)) return false;
        if (!stream) {
            // Compare parent directories even if neither output exists yet.
            const char *slash = strrchr(object, '/');
            const char *name = slash ? slash + 1 : object;
            const char *sep = strrchr(opt->depfile, '/');
            struct stat a, b;
            if (!parent_info(opt->paths, object, &a) || !parent_info(opt->paths, opt->depfile, &b) ||
                (a.st_dev == b.st_dev && a.st_ino == b.st_ino && !strcmp(name, sep ? sep + 1 : opt->depfile)))
                return false;
        }
    }
    ObjectImage rule = {};
    if (!opt->target_count && !dep_text(&rule, object, true)) return false;
    for (size_t i = 0; i < opt->target_count; ++i) {
        if (i && !dep_text(&rule, " ", false)) return false;
        if (!dep_text(&rule, opt->targets[i], opt->quote_target[i])) return false;
    }
    if (!dep_text(&rule, ": ", false) || !dep_text(&rule, opt->inputs[0], true)) return false;
    for (Dependency *d = opt->headers; d; d = d->next)
        if (!dep_text(&rule, " ", false) || !dep_text(&rule, d->path, true)) return false;
    if (!dep_text(&rule, "\n", false)) return false;
    if (opt->phony) {
        for (Dependency *d = opt->headers; d; d = d->next)
            if (!dep_text(&rule, d->path, true) || !dep_text(&rule, ":\n", false)) return false;
    }
    if (stream) return fwrite(rule.data, 1, rule.size, stdout) == rule.size && !fflush(stdout);
    const char *saved = opt->output;
    opt->output = opt->depfile;
    bool ok = save_object(opt, &rule);
    opt->output = saved;
    return ok;
}

// Run a trusted program as a child so a normal exit never terminates the
// compiler before its private output directory has been cleaned up.
static int run_program(Options *opt, const ObjectImage *image, char **args) {
    char directory[] = "/tmp/tinycpp-XXXXXX";
    if (!mkdtemp(directory)) {
        log_line(opt, "ERROR", "cannot create private run directory: %s", strerror(errno));
        return 1;
    }
    char file[sizeof(directory) + sizeof("/program")];
    strcpy(file, directory);
    strcat(file, "/program");
    opt->output = file;
    int result = 1;
    if (!save_object(opt, image)) {
        log_line(opt, "ERROR", "cannot write executable: %s", strerror(errno));
    } else {
        pid_t child = fork();
        if (child == 0) {
            execv(file, args);
            log_line(opt, "ERROR", "cannot execute program: %s", strerror(errno));
            _exit(126);
        }
        if (child < 0) {
            log_line(opt, "ERROR", "cannot start program: %s", strerror(errno));
        } else {
            int status = 0;
            pid_t waited;
            do {
                waited = waitpid(child, &status, 0);
            } while (waited < 0 && errno == EINTR);
            if (waited < 0)
                log_line(opt, "ERROR", "cannot wait for program: %s", strerror(errno));
            else if (WIFEXITED(status))
                result = WEXITSTATUS(status);
            else if (WIFSIGNALED(status))
                result = 128 + WTERMSIG(status);
        }
        if (unlink(file) != 0)
            log_line(opt, "ERROR", "cannot remove temporary executable: %s", strerror(errno));
    }
    if (rmdir(directory) != 0)
        log_line(opt, "ERROR", "cannot remove private run directory: %s", strerror(errno));
    opt->output = nullptr;
    return result;
}

#ifdef TCPP_FREESTANDING
void tcpp_runtime_init(char **env);
#endif

int main(int argc, char **argv) {
#ifdef TCPP_FREESTANDING
    tcpp_runtime_init(argv + argc + 1);
#endif
    Options opt = {};
    Arena paths = {};
    opt.paths = &paths;
    Arguments expanded = {};
    for (int i = 1; i < argc; ++i) {
        if (!expanded.add(&opt, argv[i], 0)) {
            log_line(&opt, "ERROR", "invalid, unreadable or excessive response arguments at %s", argv[i]);
            return 2;
        }
    }
    argc = expanded.count;
    argv = expanded.items;
    char **run_args = nullptr;
    bool compile = false, pp_only = false, explicit_link = false, syntax_only = false;
    Settings settings = {};
    bool configured = false;
    for (int i = 0; i < argc; ++i) {
        const char *arg = argv[i];
        if (!strcmp(arg, "-h") || !strcmp(arg, "--help")) {
            help();
            return 0;
        } else if (!strcmp(arg, "--version") || !strcmp(arg, "--verison")) {
            puts("TinyCPP " TCPP_VERSION);
            return 0;
        } else if (!strcmp(arg, "--config") && i + 1 < argc && !configured) {
            FILE *config = fopen(argv[++i], "rb");
            char data[4097];
            size_t size = config ? fread(data, 1, sizeof(data), config) : 0;
            if (config) fclose(config);
            SettingsReader reader = {data, size};
            if (!reader.parse(&settings)) {
                log_line(&opt, "ERROR", "invalid settings file");
                return 2;
            }
            configured = true;
            opt.debug = opt.debug || settings.debug;
        } else if (!strcmp(arg, "-d")) {
            opt.debug = true;
        } else if (!strcmp(arg, "-color")) {
            const char *term = getenv("TERM");
            opt.color = isatty(STDERR_FILENO) && !getenv("NO_COLOR") &&
                        term && strcmp(term, "dumb");
        } else if (!strcmp(arg, "-run")) {
            if (++i == argc || opt.count == 64 || compile || pp_only || opt.output) {
                log_line(&opt, "ERROR", "expected -run FILE [ARGS...] without -o, -c or -E");
                return 2;
            }
            opt.inputs[opt.count++] = argv[i];
            run_args = &argv[i];
            break;
        } else if (!strcmp(arg, "-std=c++17")) {
            continue;
        } else if (!strcmp(arg, "-fsyntax-only")) {
            syntax_only = true;
        } else if (!strcmp(arg, "-static")) {
            explicit_link = true;
        } else if (!strcmp(arg, "-nostdlib")) {
            opt.no_runtime = true;
        } else if (!strcmp(arg, "-E")) {
            pp_only = true;
        } else if (!strncmp(arg, "-L", 2) || !strncmp(arg, "-l", 2)) {
            const char *value = arg[2] ? arg + 2 : i + 1 < argc ? argv[++i] : nullptr;
            if (!value || !*value || (arg[1] == 'L' ? opt.library_count : opt.count) == 64) {
                log_line(&opt, "ERROR", "expected a value for -%c (limit 64)", arg[1]);
                return 2;
            }
            explicit_link = true;
            if (arg[1] == 'L') {
                opt.library_dirs[opt.library_count++] = value;
            } else {
                opt.library[opt.count] = true;
                opt.inputs[opt.count++] = value;
            }
        } else if (!strcmp(arg, "-include") || !strcmp(arg, "-imacros")) {
            if (++i == argc || !*argv[i] || opt.forced_count >= 64) {
                log_line(&opt, "ERROR", "expected a header for %s (combined limit 64)", arg);
                return 2;
            }
            opt.forced[opt.forced_count++] = {argv[i], !strcmp(arg, "-imacros")};
        } else if (!strncmp(arg, "-I", 2) || !strncmp(arg, "-D", 2) || !strncmp(arg, "-U", 2)) {
            const char *value = arg[2] ? arg + 2 : i + 1 < argc ? argv[++i] : nullptr;
            if (!value || !*value || (arg[1] == 'I' ? opt.directory_count : opt.define_count) == 64) {
                log_line(&opt, "ERROR", "expected a value for -%c (limit 64)", arg[1]);
                return 2;
            }
            if (arg[1] == 'I')
                opt.directories[opt.directory_count++] = value;
            else {
                opt.undefines[opt.define_count] = arg[1] == 'U';
                opt.defines[opt.define_count++] = value;
            }
        } else if (!strcmp(arg, "-M") || !strcmp(arg, "-MM")) {
            opt.scan_only = true;
        } else if (!strcmp(arg, "-MD") || !strcmp(arg, "-MMD")) {
            opt.dependencies = true;
        } else if (!strcmp(arg, "-MP")) {
            opt.phony = true;
        } else if (!strncmp(arg, "-MF", 3) || !strncmp(arg, "-MT", 3) || !strncmp(arg, "-MQ", 3)) {
            const char *value = arg[3] ? arg + 3 : i + 1 < argc ? argv[++i] : nullptr;
            if (!value || !*value || memchr(value, '\n', strlen(value)) ||
                memchr(value, '\r', strlen(value))) {
                log_line(&opt, "ERROR", "expected a dependency path or target");
                return 2;
            }
            if (arg[2] == 'F') opt.depfile = value;
            else {
                if (opt.target_count == 64) {
                    log_line(&opt, "ERROR", "too many dependency targets (limit 64)");
                    return 2;
                }
                opt.quote_target[opt.target_count] = arg[2] == 'Q';
                opt.targets[opt.target_count++] = value;
            }
        } else if (!strcmp(arg, "-c")) {
            compile = true;
        } else if (!strcmp(arg, "-o") && i + 1 < argc) {
            opt.output = argv[++i];
        } else if (!strcmp(arg, "-fpass=stats") && !opt.stats) {
            opt.stats = true;
        } else if (!strcmp(arg, "-fpass=layout") && !opt.layout) {
            opt.layout = true;
        } else if (!strncmp(arg, "-fseed=", 7) && arg[7] && !opt.has_seed) {
            opt.has_seed = true;
            for (const char *p = arg + 7; *p; ++p) {
                if (*p < '0' || *p > '9' || opt.seed > (2147483647 - (*p - '0')) / (size_t)10) {
                    log_line(&opt, "ERROR", "invalid decimal layout index");
                    return 2;
                }
                opt.seed = opt.seed * 10 + (*p - '0');
            }
        } else if (*arg != '-' && opt.count < 64) {
            opt.inputs[opt.count++] = arg;
        } else {
            log_line(&opt, "ERROR", "invalid argument '%s' (see -h)", arg);
            return 2;
        }
    }
    if (opt.layout != opt.has_seed || (opt.layout && opt.stats)) {
        log_line(&opt, "ERROR", "use -fpass=layout with one -fseed=N and no other pass");
        return 2;
    }
    if (configured && !settings.color) opt.color = false;
    if (opt.scan_only) {
        if (run_args || syntax_only || compile || opt.dependencies || (opt.depfile && opt.output)) {
            log_line(&opt, "ERROR", "-M/-MM expects one source and at most one of -MF and -o");
            return 2;
        }
        pp_only = true;
    }
    if (syntax_only && (run_args || opt.output || pp_only || explicit_link || opt.no_runtime)) {
        log_line(&opt, "ERROR", "-fsyntax-only expects sources without linking or output");
        return 2;
    }
    opt.link = !compile && !pp_only && !syntax_only;
    if (!opt.output && !pp_only)
        opt.output = opt.link ? "a.out" : "a.o";
    if (!opt.count || (compile && pp_only) || (opt.output && !*opt.output) ||
        (pp_only && (opt.stats || opt.layout)) || (!opt.link && !syntax_only && (opt.count != 1 || explicit_link || opt.no_runtime))) {
        log_line(&opt, "ERROR", "expected FILE... or one -c / -E input (see -h)");
        return 2;
    }
    if ((opt.dependencies && (!compile || syntax_only || run_args)) ||
        (!opt.dependencies && !opt.scan_only && (opt.phony || opt.target_count || opt.depfile))) {
        log_line(&opt, "ERROR", "use -M/-MM or compile with -MD/-MMD");
        return 2;
    }
    TCPPState state = {};
    time_t moment = time(nullptr);
    tm calendar = {};
    char timestamp[32] = {};
    if (moment != (time_t)-1 && localtime_r(&moment, &calendar))
        strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S", &calendar);
    state.pp = {nullptr, opt.defines, opt.define_count, &opt, read_header, opt.undefines,
                opt.forced, opt.forced_count, timestamp};
    if (opt.stats || opt.layout) {
#ifdef TCPP_WITH_PASSES
        state.pass = opt.layout ? &layout_pass : &stats_pass;
        state.seed = opt.seed;
#else
        log_line(&opt, "ERROR", "pass requires WITH_PASSES=1");
        return 2;
#endif
    }
    ObjectImage objects[64] = {};
    ObjectImage executable = {};
    for (size_t i = 0; i < opt.count; ++i) {
        const char *input = opt.inputs[i];
        if (opt.library[i]) {
            const char *path = find_library(&opt, &paths, input);
            if (!path) {
                log_line(&opt, "ERROR", "cannot find static library -l%s in -L paths", input);
                return 1;
            }
            opt.inputs[i] = input = path;
            if (opt.debug)
                log_line(&opt, "DEBUG", "selected library %s", path);
        }
        state.pp.input = input;
        Source source = {};
        if (!read_source(input, &source)) {
            log_line(&opt, "ERROR", "cannot read %s", input);
            return 1;
        }
        if (opt.debug)
            log_line(&opt, "DEBUG", "target=x86_64-linux-gnu input_bytes=%zu", source.size);
        size_t length = strlen(input);
        if (opt.link && ((length >= 2 && (!strcmp(input + length - 2, ".o") ||
                                           !strcmp(input + length - 2, ".a"))) ||
                         (source.size >= 8 && !memcmp(source.data, "!<arch>\n", 8)) ||
                         (source.size >= 4 && !memcmp(source.data, "\177ELF", 4)))) {
            objects[i].data = (unsigned char *)source.data;
            objects[i].size = objects[i].capacity = source.size;
            continue;
        }
        bool ok = pp_only ? preprocess(&state, source, &objects[i]) :
                            tcpp_compile(&state, source, &objects[i]);
        free((void *)source.data);
        if (!ok) {
            Diagnostic d = state.error;
            log_line(&opt, "ERROR", "%s:%zu:%zu: %s", state.error_file[0] ? state.error_file : input,
                     d.at.line, d.at.column, d.message);
            return 1;
        }
#ifdef TCPP_WITH_PASSES
        if (opt.layout)
            log_line(&opt, "LAYOUT", "seed=%zu split=%zu functions=%zu text_bytes=%zu",
                     state.seed, state.stats.split, state.stats.functions, state.stats.text_bytes);
        if (opt.stats)
            log_line(&opt, "STATS", "functions=%zu text_bytes=%zu",
                     state.stats.functions, state.stats.text_bytes);
#endif
    }
    if (syntax_only) {
        log_line(&opt, "INFO", "checked %zu translation units", opt.count);
        return 0;
    }
    if (opt.link) {
        const char *message = nullptr;
        if (!link_linux(objects, opt.count, opt.no_runtime, &executable, &message)) {
            log_line(&opt, "ERROR", "link: %s", message);
            return 1;
        }
    }
    if (run_args)
        return run_program(&opt, &executable, run_args);
    const ObjectImage *obj = opt.link ? &executable : &objects[0];
    if (opt.dependencies || opt.scan_only) {
        if (!save_dependencies(&opt)) {
            log_line(&opt, "ERROR", "cannot write dependencies for %s", opt.inputs[0]);
            return 1;
        }
        if (opt.debug) log_line(&opt, "DEBUG", "wrote dependencies %s", opt.depfile);
        if (opt.scan_only) return 0;
    }
    if (!opt.output) {
        if ((obj->size && fwrite(obj->data, 1, obj->size, stdout) != obj->size) || fflush(stdout)) {
            log_line(&opt, "ERROR", "cannot write preprocessed source");
            return 1;
        }
        return 0;
    }
    if (!save_object(&opt, obj)) {
        log_line(&opt, "ERROR", "cannot write %s: %s", opt.output, strerror(errno));
        return 1;
    }
    log_line(&opt, "INFO", "wrote %s (%zu bytes)", opt.output, obj->size);
    return 0;
}
