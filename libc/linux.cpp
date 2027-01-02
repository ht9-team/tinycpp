// Single-threaded Linux x86-64 runtime for the self-hosted driver.
// Only the functions used by TinyCPP and its freestanding examples are here.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/wait.h>

extern "C" long __tcpp_syscall(long, long, long, long, long, long, long);
static int last_error;
static char **environment;
void tcpp_runtime_init(char **env) { environment = env; }
int *__errno_location() { return &last_error; }

static long os(long number, long a = 0, long b = 0, long c = 0,
               long d = 0, long e = 0, long f = 0) {
    long result = __tcpp_syscall(number, a, b, c, d, e, f);
    if (result < 0 && result >= -4095) {
        last_error = (int)-result;
        return -1;
    }
    return result;
}

void *memcpy(void *dst, const void *src, size_t n) {
    unsigned char *to = (unsigned char *)dst;
    const unsigned char *from = (const unsigned char *)src;
    for (size_t i = 0; i < n; ++i)
        to[i] = from[i];
    return dst;
}
void *memmove(void *dst, const void *src, size_t n) {
    if ((uintptr_t)dst <= (uintptr_t)src)
        return memcpy(dst, src, n);
    unsigned char *to = (unsigned char *)dst;
    const unsigned char *from = (const unsigned char *)src;
    while (n) {
        --n;
        to[n] = from[n];
    }
    return dst;
}
void *memset(void *dst, int value, size_t n) {
    unsigned char *to = (unsigned char *)dst;
    for (size_t i = 0; i < n; ++i)
        to[i] = (unsigned char)value;
    return dst;
}
int memcmp(const void *a, const void *b, size_t n) {
    const unsigned char *x = (const unsigned char *)a;
    const unsigned char *y = (const unsigned char *)b;
    for (size_t i = 0; i < n; ++i)
        if (x[i] != y[i]) return x[i] - y[i];
    return 0;
}
const void *memchr(const void *p, int c, size_t n) {
    const unsigned char *s = (const unsigned char *)p;
    for (size_t i = 0; i < n; ++i)
        if (s[i] == (unsigned char)c) return s + i;
    return nullptr;
}
size_t strlen(const char *s) {
    size_t n = 0;
    while (s[n]) ++n;
    return n;
}
int strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        int diff = (unsigned char)a[i] - (unsigned char)b[i];
        if (diff || !a[i]) return diff;
    }
    return 0;
}
int strcmp(const char *a, const char *b) { return strncmp(a, b, SIZE_MAX); }
char *strcpy(char *dst, const char *src) {
    memcpy(dst, src, strlen(src) + 1);
    return dst;
}
char *strcat(char *dst, const char *src) {
    strcpy(dst + strlen(dst), src);
    return dst;
}
const char *strrchr(const char *s, int c) {
    const char *last = nullptr;
    do {
        if (*s == (char)c) last = s;
    } while (*s++);
    return last;
}
char *strerror(int code) {
    if (code == 2) return (char *)"No such file or directory";
    if (code == 13) return (char *)"Permission denied";
    if (code == 17) return (char *)"File exists";
    if (code == 22) return (char *)"Invalid argument";
    if (code == 28) return (char *)"No space left on device";
    return (char *)"System call failed";
}

struct Mapping { size_t length, capacity; };
// mmap returns a page boundary. A prefix between sizeof(Mapping) and
// one page keeps the header on the page containing the preceding byte.
static void *map_bytes(size_t bytes, size_t prefix) {
    if (!bytes) bytes = 1;
    if (bytes > SIZE_MAX - prefix - 4095) return nullptr;
    size_t length = (bytes + prefix + 4095) & ~(size_t)4095;
    long address = os(9, 0, length, 3, 0x22, -1, 0);
    if (address == -1) return nullptr;
    Mapping *m = (Mapping *)address;
    m->length = length;
    m->capacity = length - prefix;
    return (unsigned char *)m + prefix;
}
void *malloc(size_t bytes) { return map_bytes(bytes, sizeof(Mapping)); }
void *aligned_alloc(size_t alignment, size_t bytes) {
    if (!alignment || alignment > 4096 || (alignment & (alignment - 1)) ||
        (bytes & (alignment - 1))) {
        errno = EINVAL;
        return nullptr;
    }
    return map_bytes(bytes, alignment < sizeof(Mapping) ? sizeof(Mapping) : alignment);
}
void *calloc(size_t count, size_t width) {
    if (count && width > SIZE_MAX / count) return nullptr;
    return malloc(count * width); // anonymous mappings start zero-filled
}
void free(void *p) {
    if (!p) return;
    Mapping *m = (Mapping *)(((uintptr_t)p - 1) & ~(uintptr_t)4095);
    os(11, (long)m, m->length);
}
void *realloc(void *p, size_t bytes) {
    if (!p) return malloc(bytes);
    if (!bytes) { free(p); return nullptr; }
    Mapping *m = (Mapping *)(((uintptr_t)p - 1) & ~(uintptr_t)4095);
    if (bytes <= m->capacity) return p;
    void *out = map_bytes(bytes, m->length - m->capacity);
    if (!out) return nullptr;
    memcpy(out, p, m->capacity);
    free(p);
    return out;
}

char *getenv(const char *name) {
    size_t n = strlen(name);
    for (char **p = environment; p && *p; ++p)
        if (!strncmp(*p, name, n) && (*p)[n] == '=')
            return *p + n + 1;
    return nullptr;
}
int stat(const char *path, struct stat *s) { return os(4, (long)path, (long)s); }
int lstat(const char *path, struct stat *s) { return os(6, (long)path, (long)s); }
int fchmod(int fd, unsigned mode) { return os(91, fd, mode); }
int rename(const char *from, const char *to) { return os(82, (long)from, (long)to); }
int unlink(const char *path) { return os(87, (long)path); }
int rmdir(const char *path) { return os(84, (long)path); }
// Retry only an interrupted syscall. Short reads and writes are observable.
static ssize_t io_call(int operation, int fd, long data, size_t size) {
    ssize_t n;
    do { n = os(operation, fd, data, size); } while (n < 0 && errno == EINTR);
    return n;
}
// scanf may inspect one byte past a field on a pipe. Keep byte + 1 so
// a pending NUL differs from an empty slot. A short read is permitted.
static int pending_input;
ssize_t read(int fd, void *p, size_t n) {
    if (!fd && n && pending_input) {
        *(unsigned char *)p = (unsigned char)(pending_input - 1);
        pending_input = 0;
        return 1;
    }
    return io_call(0, fd, (long)p, n);
}
ssize_t write(int fd, const void *p, size_t n) { return io_call(1, fd, (long)p, n); }
int close(int fd) {
    if (!fd) pending_input = 0;
    return os(3, fd);
}
int isatty(int fd) {
    char settings[64];
    return os(16, fd, 0x5401, (long)settings) == 0;
}
pid_t fork() { return os(57); }
int execv(const char *path, char **argv) {
    return os(59, (long)path, (long)argv, (long)environment);
}
void _exit(int code) { os(60, code); }
pid_t waitpid(pid_t child, int *status, int options) {
    return os(61, child, (long)status, options, 0);
}

static int temporary(char *path, bool directory) {
    size_t n = strlen(path);
    if (n < 6 || strcmp(path + n - 6, "XXXXXX")) { errno = EINVAL; return -1; }
    for (int attempt = 0; attempt < 64; ++attempt) {
        unsigned char rnd[6];
        if (os(318, (long)rnd, 6, 0) != 6) return -1;
        for (int i = 0; i < 6; ++i)
            path[n - 6 + i] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-"[rnd[i] & 63];
        int result = directory ? os(83, (long)path, S_IRWXU) :
                     os(2, (long)path, 0xc2, 384); // O_CREAT | O_EXCL | O_RDWR
        if (result >= 0 || errno != 17) return result;
    }
    return -1;
}
int mkstemp(char *path) { return temporary(path, false); }
char *mkdtemp(char *path) { return temporary(path, true) == 0 ? path : nullptr; }

// FILE is an opaque handle. Offset descriptors by one so fd 0 remains valid.
static int descriptor(FILE *f) { return (int)(long)f - 1; }
FILE *fopen(const char *path, const char *mode) {
    if (strcmp(mode, "rb") && strcmp(mode, "r")) return nullptr;
    return (FILE *)(os(2, (long)path, 0) + 1);
}
int fclose(FILE *f) { return close(descriptor(f)); }
int fseek(FILE *f, long offset, int origin) {
    if (f == stdin && pending_input && origin == 1) {
        if (offset == INT64_MIN) return -1;
        --offset;
    }
    if (os(8, descriptor(f), offset, origin) < 0) return -1;
    if (f == stdin) pending_input = 0;
    return 0;
}
long ftell(FILE *f) {
    long pos = os(8, descriptor(f), 0, 1);
    return pos > 0 && f == stdin && pending_input ? pos - 1 : pos;
}
int fflush(FILE *f) { return 0; }
static size_t transfer(int operation, long data, size_t size, size_t count, FILE *f) {
    if (!size || count > SIZE_MAX / size) return 0;
    size_t total = size * count;
    size_t pos = 0;
    while (pos < total) {
        long n = operation ? io_call(operation, descriptor(f), data + pos, total - pos) :
                             read(descriptor(f), (void *)(data + pos), total - pos);
        if (n <= 0) break;
        pos += (size_t)n;
    }
    return pos / size;
}
size_t fread(void *p, size_t width, size_t n, FILE *f) {
    return transfer(0, (long)p, width, n, f);
}
size_t fwrite(const void *p, size_t width, size_t n, FILE *f) {
    return transfer(1, (long)p, width, n, f);
}
// Read exactly the requested line, leaving the next byte available
// even when callers mix fgets, fgetc and fread on an unbuffered handle.
static int read_byte(FILE *f, unsigned char *out) {
    return (int)read(descriptor(f), out, 1);
}
int fgetc(FILE *f) {
    unsigned char byte;
    return read_byte(f, &byte) == 1 ? (int)byte : EOF;
}
int getchar() { return fgetc(stdin); }
char *fgets(char *s, int limit, FILE *f) {
    if (limit <= 0) return nullptr;
    int pos = 0;
    while (pos < limit - 1) {
        unsigned char byte;
        int n = read_byte(f, &byte);
        if (n < 0 || (!n && !pos)) return nullptr;
        if (!n) break;
        s[pos++] = (char)byte;
        if (byte == '\n') break;
    }
    s[pos] = 0;
    return s;
}
int fputc(int c, FILE *f) {
    char byte = (char)c;
    return fwrite(&byte, 1, 1, f) == 1 ? (unsigned char)c : -1;
}
int puts(const char *s) {
    size_t n = strlen(s);
    if (fwrite(s, 1, n, stdout) != n) return -1;
    return fputc(10, stdout);
}

// A null text cursor denotes stdin. Never read the next byte after a
// fixed-width conversion has consumed its last character.
struct ScanInput {
    const char *text;
    int peek() {
        if (text) return *text ? (unsigned char)*text : EOF;
        if (!pending_input) pending_input = getchar() + 1;
        return pending_input - 1;
    }
    void advance() {
        if (text) ++text;
        else pending_input = 0;
    }
};

static bool scan_space(int c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
static int scan_digit(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 16;
}

static bool scan_integer(ScanInput *in, int spec, int width, unsigned long *value) {
    int c = in->peek();
    bool negative = c == '-';
    if (negative || c == '+') {
        in->advance();
        if (!--width) return false;
        c = in->peek();
    }
    int base = spec == 'o' ? 8 : spec == 'x' || spec == 'X' ? 16 : 10;
    unsigned long n = 0;
    bool digits = false;
    if (c == '0' && (spec == 'i' || base == 16)) {
        in->advance();
        --width;
        digits = true;
        if (spec == 'i') base = 8;
        if (width && (in->peek() == 'x' || in->peek() == 'X')) {
            in->advance();
            --width;
            digits = false;
            base = 16;
        }
    }
    while (width > 0) {
        int d = scan_digit(in->peek());
        if (d >= base) break;
        n = n * base + d;
        digits = true;
        in->advance();
        --width;
    }
    *value = negative ? 0UL - n : n;
    return digits;
}

// Negative lengths use integer promotions, positive lengths select the LP64 slot.
static int integer_length(const char **cursor) {
    const char *fmt = *cursor;
    int length = 0;
    if (*fmt == 'h' || *fmt == 'l') {
        int letter = *fmt++;
        length = letter == 'h' ? -1 : 1;
        if (*fmt == letter) {
            ++fmt;
            length *= 2;
        }
    } else if (*fmt == 'z') {
        ++fmt;
        length = 1; // Linux x86-64 size_t is unsigned long
    }
    *cursor = fmt;
    return length;
}

static int scan_input(const char *text, const char *fmt, va_list ap) {
    ScanInput in = {text};
    int count = 0;
    while (*fmt) {
        if (scan_space(*fmt)) {
            do { ++fmt; } while (scan_space(*fmt));
            while (scan_space(in.peek())) in.advance();
            continue;
        }
        if (*fmt != '%') {
            int c = in.peek();
            if (c == EOF) return count ? count : EOF;
            if (c != (unsigned char)*fmt++) return count;
            in.advance();
            continue;
        }
        ++fmt;
        bool skip = *fmt == '*';
        if (skip) ++fmt;
        int width = 0;
        while (*fmt >= '0' && *fmt <= '9') {
            int digit = *fmt++ - '0';
            if (width > (INT32_MAX - digit) / 10) return count;
            width = width * 10 + digit;
        }
        int length = integer_length(&fmt);
        int spec = *fmt++;
        bool number = spec == 'd' || spec == 'i' || spec == 'u' ||
                      spec == 'x' || spec == 'X' || spec == 'o';
        if (!number && (length || (spec != 'c' && spec != 's' && spec != '%'))) return count;
        if (!width) width = spec == 'c' ? 1 : INT32_MAX;
        if (spec != 'c') {
            while (scan_space(in.peek())) in.advance();
        }
        int c = in.peek();
        if (c == EOF) return count ? count : EOF;
        if (spec == '%') {
            if (c != '%') return count;
            in.advance();
            continue;
        }
        if (number) {
            unsigned long n;
            if (!scan_integer(&in, spec, width, &n)) return count;
            if (skip) continue;
            if (spec == 'd' || spec == 'i') {
                if (length == -2) *va_arg(ap, signed char *) = (signed char)n;
                else if (length == -1) *va_arg(ap, short *) = (short)n;
                else if (length == 1) *va_arg(ap, long *) = (long)n;
                else if (length == 2) *va_arg(ap, long long *) = (long long)n;
                else *va_arg(ap, int *) = (int)n;
            } else {
                if (length == -2) *va_arg(ap, unsigned char *) = (unsigned char)n;
                else if (length == -1) *va_arg(ap, unsigned short *) = (unsigned short)n;
                else if (length == 1) *va_arg(ap, unsigned long *) = n;
                else if (length == 2) *va_arg(ap, unsigned long long *) = n;
                else *va_arg(ap, unsigned *) = (unsigned)n;
            }
        } else {
            char *out = skip ? nullptr : va_arg(ap, char *);
            int used = 0;
            while (used < width) {
                c = in.peek();
                if (c == EOF || (spec == 's' && scan_space(c))) break;
                if (!skip) out[used] = (char)c;
                ++used;
                in.advance();
            }
            if (spec == 'c' && used != width) return count ? count : EOF;
            if (skip) continue;
            if (spec == 's') out[used] = 0;
        }
        ++count;
    }
    return count;
}

int scanf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = scan_input(nullptr, fmt, ap);
    va_end(ap);
    return n;
}
int sscanf(const char *text, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = scan_input(text, fmt, ap);
    va_end(ap);
    return n;
}

// Exact decimal digits of a nonnegative finite binary64, least significant
// first. Even the smallest subnormal requires fewer than 800 digits.
static int decimal_text(char *out, uint64_t bits, char spec, int precision, bool alternate) {
    bool upper = spec >= 'A' && spec <= 'Z';
    char form = upper ? (char)(spec + 32) : spec;
    int field = (int)((bits >> 52) & 2047);
    uint64_t mantissa = bits & 0xfffffffffffffULL;
    if (field == 2047) {
        const char *text = mantissa ? (upper ? "NAN" : "nan") : (upper ? "INF" : "inf");
        memcpy(out, text, 3);
        return 3;
    }
    int power = field ? field - 1075 : -1074;
    if (field) mantissa |= 1ULL << 52;
    if (!mantissa) power = 0;
    while (power < 0 && !(mantissa & 1)) {
        mantissa >>= 1;
        ++power;
    }
    unsigned char digits[800];
    int used = 0;
    do {
        digits[used++] = (unsigned char)(mantissa % 10);
        mantissa /= 10;
    } while (mantissa);
    int scale = power < 0 ? -power : 0;
    int steps = power < 0 ? scale : power;
    while (steps--) {
        int carry = 0;
        for (int i = 0; i < used; ++i) {
            int v = digits[i] * (power < 0 ? 5 : 2) + carry;
            digits[i] = (unsigned char)(v % 10);
            carry = v / 10;
        }
        if (carry) digits[used++] = (unsigned char)carry;
    }
    if (precision < 0) precision = 6;
    if (form == 'g' && !precision) precision = 1;
    int cut = form == 'f' ? scale - precision : used - precision - (form == 'e');
    if (cut > 0) {
        bool round_up = false;
        if (cut <= used) {
            int last = digits[cut - 1];
            round_up = last > 5;
            if (last == 5) {
                round_up = cut < used && (digits[cut] & 1);
                for (int i = 0; i < cut - 1; ++i)
                    if (digits[i]) round_up = true;
            }
        }
        for (int i = 0; i < cut && i < used; ++i) digits[i] = 0;
        if (round_up) {
            int i = cut;
            while (i < used && digits[i] == 9) digits[i++] = 0;
            if (i == used) digits[used++] = 1;
            else ++digits[i];
        } else if (cut >= used) {
            digits[0] = 0;
            used = 1;
            scale = 0;
        }
    }
    int exponent = used - scale - 1;
    bool scientific = form == 'e' || (form == 'g' && (exponent < -4 || exponent >= precision));
    int point = scientific ? used - 1 : scale;
    if (form == 'g') {
        precision -= scientific ? 1 : exponent + 1;
        if (!alternate) {
            while (precision > 0 && (point < precision || !digits[point - precision]))
                --precision;
        }
    }
    int pos = 0;
    if (used <= point) out[pos++] = '0';
    for (int i = used - 1; i >= point; --i) out[pos++] = (char)('0' + digits[i]);
    if (precision || alternate) out[pos++] = '.';
    for (int i = 1; i <= precision; ++i)
        out[pos++] = i > point ? '0' : (char)('0' + digits[point - i]);
    if (scientific) {
        out[pos++] = upper ? 'E' : 'e';
        out[pos++] = exponent < 0 ? '-' : '+';
        if (exponent < 0) exponent = -exponent;
        if (exponent >= 100) out[pos++] = (char)('0' + exponent / 100);
        out[pos++] = (char)('0' + exponent / 10 % 10);
        out[pos++] = (char)('0' + exponent % 10);
    }
    return pos;
}

static int format_number(const char **cursor, va_list ap) {
    const char *p = *cursor;
    int value = 0;
    while (*p >= '0' && *p <= '9') {
        if (value > 4096) return 4097;
        value = 10 * value + *p++ - '0';
    }
    if (p == *cursor && *p == '*') {
        ++p;
        value = va_arg(ap, int);
    }
    *cursor = p;
    return value;
}

struct FormatOutput {
    FILE *stream;
    char *buffer;
    size_t capacity;
    int written;
};

// Count the full result even after truncation. Leave one byte for the
// terminator, and never form a buffer address for a zero-capacity query.
static bool format_bytes(FormatOutput *out, const char *bytes, size_t length) {
    if (length > (size_t)(INT32_MAX - out->written)) return false;
    size_t pos = (size_t)out->written;
    if (out->stream) {
        if (length && fwrite(bytes, 1, length, out->stream) != length) return false;
    } else if (pos < out->capacity) {
        size_t room = out->capacity - pos - 1;
        if (length && room) memcpy(out->buffer + pos, bytes, length < room ? length : room);
    }
    out->written += (int)length;
    return true;
}

static bool format_byte(FormatOutput *out, char byte) {
    return format_bytes(out, &byte, 1);
}

static bool format_pad(FormatOutput *out, char c, int count) {
    if (count <= 0) return true;
    char block[64];
    memset(block, c, sizeof(block));
    while (count > 0) {
        int n = count < 64 ? count : 64;
        if (!format_bytes(out, block, n)) return false;
        count -= n;
    }
    return true;
}

static bool format_integer(FormatOutput *out, va_list ap, int length, char spec, int width,
                           int precision, char sign, bool alternate, bool left, bool zero) {
    unsigned long value;
    if (spec == 'd' || spec == 'i') {
        long n;
        if (length == 2) n = (long)va_arg(ap, long long);
        else if (length == 1) n = va_arg(ap, long);
        else {
            n = va_arg(ap, int);
            if (length == -1) n = (short)n;
            if (length == -2) n = (signed char)n;
        }
        // Unsigned subtraction also represents the magnitude of LONG_MIN.
        value = (unsigned long)n;
        if (n < 0) { sign = '-'; value = 0UL - value; }
    } else {
        sign = 0;
        if (length == 2) value = (unsigned long)va_arg(ap, unsigned long long);
        else if (length == 1) value = va_arg(ap, unsigned long);
        else if (length == -1) value = (unsigned short)va_arg(ap, int);
        else if (length == -2) value = (unsigned char)va_arg(ap, int);
        else value = va_arg(ap, unsigned);
    }
    unsigned long base = spec == 'o' ? 8 : spec == 'x' || spec == 'X' ? 16 : 10;
    bool prefix = alternate && base == 16 && value;
    const char *digits = spec == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
    char buffer[24];
    int pos = 24;
    if (value || precision != 0) {
        do {
            buffer[--pos] = digits[value % base];
            value /= base;
        } while (value);
    }
    int count = 24 - pos;
    int zeros = precision > count ? precision - count : 0;
    if (alternate && base == 8 && !zeros && (!count || buffer[pos] != '0')) ++zeros;
    int pad = width - count - zeros - (sign != 0) - (prefix ? 2 : 0);
    if (zero && !left && precision < 0 && pad > 0) { zeros += pad; pad = 0; }
    if (!left && !format_pad(out, ' ', pad)) return false;
    if (sign && !format_byte(out, sign)) return false;
    if (prefix && !format_bytes(out, spec == 'X' ? "0X" : "0x", 2)) return false;
    if (!format_pad(out, '0', zeros) || !format_bytes(out, buffer + pos, count)) return false;
    return !left || format_pad(out, ' ', pad);
}

static int format_output(FormatOutput *out, const char *fmt, va_list ap) {
    while (*fmt) {
        const char *start = fmt;
        while (*fmt && *fmt != '%') ++fmt;
        size_t literal = (size_t)(fmt - start);
        if (!format_bytes(out, start, literal)) return -1;
        if (!*fmt) break;
        ++fmt;
        bool alternate = false, zero = false, left = false;
        char sign = 0;
        while (*fmt == '#' || *fmt == '0' || *fmt == '+' || *fmt == '-' || *fmt == ' ') {
            if (*fmt == '#') alternate = true;
            if (*fmt == '0') zero = true;
            if (*fmt == '-') left = true;
            if (*fmt == '+' || (*fmt == ' ' && !sign)) sign = *fmt;
            ++fmt;
        }
        int width = format_number(&fmt, ap);
        if (width < -4096 || width > 4096) return -1;
        if (width < 0) {
            left = true;
            width = -width;
        }
        int precision = -1;
        if (*fmt == '.') {
            ++fmt;
            precision = format_number(&fmt, ap);
            if (precision > 1024) return -1;
        }
        bool floating_length = *fmt == 'l';
        int length_code = integer_length(&fmt);
        if (!*fmt) return -1;
        char spec = *fmt++;
        if (spec == 'd' || spec == 'i' || spec == 'u' || spec == 'o' || spec == 'x' || spec == 'X') {
            if (!format_integer(out, ap, length_code, spec, width, precision, sign, alternate, left, zero)) return -1;
            continue;
        }
        if (spec == 'f' || spec == 'F' || spec == 'e' || spec == 'E' || spec == 'g' || spec == 'G') {
            if (length_code && (!floating_length || length_code != 1)) return -1;
            double value = va_arg(ap, double);
            uint64_t bits;
            memcpy(&bits, &value, 8);
            if (bits >> 63) sign = '-';
            if (((bits >> 52) & 2047) == 2047) zero = false;
            char buffer[1400];
            int length = decimal_text(buffer, bits, spec, precision, alternate);
            int pad = width - length - (sign != 0);
            if (pad < 0) pad = 0;
            if (!left && !zero)
                for (int i = 0; i < pad; ++i) if (!format_byte(out, ' ')) return -1;
            if (sign && !format_byte(out, sign)) return -1;
            if (!left && zero)
                for (int i = 0; i < pad; ++i) if (!format_byte(out, '0')) return -1;
            if (!format_bytes(out, buffer, length)) return -1;
            if (left)
                for (int i = 0; i < pad; ++i) if (!format_byte(out, ' ')) return -1;
            continue;
        }
        if (length_code || width || precision >= 0 || alternate || sign || left || zero) return -1;
        if (spec == '%') {
            if (!format_byte(out, '%')) return -1;
            continue;
        }
        if (spec == 'p') {
            uintptr_t address = (uintptr_t)va_arg(ap, void *);
            if (!address) {
                if (!format_bytes(out, "(nil)", 5)) return -1;
                continue;
            }
            char hex[16];
            int pos = 16;
            while (address) {
                hex[--pos] = "0123456789abcdef"[address & 15];
                address >>= 4;
            }
            if (!format_bytes(out, "0x", 2) || !format_bytes(out, hex + pos, 16 - pos)) return -1;
        } else if (spec == 's') {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            size_t length = strlen(s);
            if (!format_bytes(out, s, length)) return -1;
        } else if (spec == 'c') {
            if (!format_byte(out, (char)va_arg(ap, int))) return -1;
        } else return -1;
    }
    return out->written;
}

int vfprintf(FILE *f, const char *fmt, va_list ap) {
    FormatOutput out = {f, nullptr, 0, 0};
    return format_output(&out, fmt, ap);
}

int vsnprintf(char *dst, size_t capacity, const char *fmt, va_list ap) {
    FormatOutput out = {nullptr, dst, capacity, 0};
    int result = format_output(&out, fmt, ap);
    size_t n = (size_t)out.written;
    if (capacity) dst[n < capacity ? n : capacity - 1] = 0;
    return result;
}

int snprintf(char *dst, size_t capacity, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int result = vsnprintf(dst, capacity, fmt, ap);
    va_end(ap);
    return result;
}

int vsprintf(char *dst, const char *fmt, va_list ap) {
    return vsnprintf(dst, SIZE_MAX, fmt, ap);
}

int sprintf(char *dst, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int result = vsprintf(dst, fmt, ap);
    va_end(ap);
    return result;
}

int fprintf(FILE *f, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int result = vfprintf(f, fmt, ap);
    va_end(ap);
    return result;
}
int printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int result = vfprintf(stdout, fmt, ap);
    va_end(ap);
    return result;
}

// The standalone driver writes UTC timestamps, independent of zoneinfo.
time_t time(time_t *p) { return os(201, (long)p); }
static bool leap(int year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}
tm *localtime_r(const time_t *p, tm *out) {
    if (*p < 0 || *p / 86400 > 2932896) return nullptr;
    long days = *p / 86400;
    int year = 1970;
    while (days >= 365 + leap(year)) {
        days -= 365 + leap(year);
        ++year;
    }
    int lengths[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (leap(year)) ++lengths[1];
    int month = 0;
    while (days >= lengths[month]) {
        days -= lengths[month];
        ++month;
    }
    out->tm_year = year - 1900;
    out->tm_mon = month;
    out->tm_mday = days + 1;
    out->tm_hour = *p / 3600 % 24;
    out->tm_min = *p / 60 % 60;
    out->tm_sec = *p % 60;
    return out;
}
static void two(char *p, int x) {
    p[0] = (char)('0' + x / 10);
    p[1] = (char)('0' + x % 10);
}
size_t strftime(char *dst, size_t cap, const char *fmt, const tm *t) {
    if (cap < 20 || strcmp(fmt, "%Y-%m-%d %H:%M:%S")) return 0;
    strcpy(dst, "0000-00-00 00:00:00");
    two(dst, (1900 + t->tm_year) / 100);
    two(dst + 2, (1900 + t->tm_year) % 100);
    two(dst + 5, t->tm_mon + 1);
    two(dst + 8, t->tm_mday);
    two(dst + 11, t->tm_hour);
    two(dst + 14, t->tm_min);
    two(dst + 17, t->tm_sec);
    return 19;
}
