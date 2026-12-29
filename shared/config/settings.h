#ifndef TCPP_SETTINGS_H
#define TCPP_SETTINGS_H
#include <stddef.h>
#include <string.h>

// This header also compiles with TinyCPP in the standalone driver.
struct Theme {
    char id[16];
    int background, surface, foreground, accent, border, error;
};

static const Theme themes[] = {
    {"system",   0xf3f5f9,0xffffff,0x182438,0x1455b5,0xd0d7e2,0xb42318},
    {"light",    0xf8fafc,0xffffff,0x161d29,0x194ecc,0xd8dfe8,0xb42318},
    {"dark",     0x17191e,0x21242b,0xeceef4,0x94b8ff,0x424653,0xff9287},
    {"contrast", 0xffffff,0xffffff,0x000000,0x0000aa,0x000000,0x990000},
    {"black",    0x000000,0x000000,0xffffff,0xffea00,0xffffff,0xff8888},
    {"graphite", 0x252627,0x303133,0xeeeeec,0xa3d4df,0x59595b,0xffaaa0},
    {"midnight", 0x101827,0x18253d,0xe3edff,0x83b4ff,0x354863,0xff9898},
    {"ocean",    0x06283c,0x0d3850,0xe2f5ff,0x6adeff,0x32617c,0xffaca1},
    {"teal",     0xe7f6f4,0xf7fffe,0x103932,0x00685c,0xb8dcd5,0xa42a31},
    {"forest",   0x112c25,0x1b3b31,0xe5f1e9,0x8ce0ae,0x3e6454,0xffafa0},
    {"olive",    0xf1f3e6,0xfafbf4,0x30371f,0x4b650c,0xd0d8b9,0x962c25},
    {"amber",    0xfff4da,0xfffcf1,0x432b10,0x904800,0xecd5ad,0xa42522},
    {"coral",    0xffeeea,0xfffafa,0x472521,0xb03826,0xf0cbc2,0x9c171f},
    {"rose",     0x341e30,0x46283c,0xffecf8,0xffabce,0x75455c,0xffb8a7},
    {"violet",   0x251e3e,0x33294f,0xf3eaff,0xc4a8ff,0x584975,0xffa8a0},
    {"warm-gray",0xf2efe9,0xfffcf8,0x362f2b,0x80532e,0xd9cec2,0xae2528}
};

struct Settings {
    int theme;
    bool debug, color;
};

struct SettingsReader {
    const char *p;
    size_t left;
    void spaces() {
        while (left && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) {
            ++p;
            --left;
        }
    }
    bool take(const char *s) {
        spaces();
        size_t n = strlen(s);
        if (left < n || memcmp(p, s, n)) return false;
        p += n;
        left -= n;
        return true;
    }
    bool key(const char *s) {
        spaces();
        size_t n = strlen(s);
        if (left < n + 2 || p[0] != '"' || p[n+1] != '"' || memcmp(p+1, s, n))
            return false;
        p += n + 2;
        left -= n + 2;
        return true;
    }
    bool flag(bool *out) {
        if (take("true")) { *out = true; return true; }
        if (take("false")) { *out = false; return true; }
        return false;
    }
    bool diagnostics(Settings *v) {
        if (!take("{")) return false;
        int mask = 0;
        do {
            if (key("debug")) {
                if ((mask & 1) || !take(":") || !flag(&v->debug)) return false;
                mask |= 1;
            } else if (key("color")) {
                if ((mask & 2) || !take(":") || !flag(&v->color)) return false;
                mask |= 2;
            } else return false;
        } while (take(","));
        return mask == 3 && take("}");
    }
    bool parse(Settings *out) {
        Settings value = {};
        if (left > 4096 || !take("{")) return false;
        int mask = 0;
        do {
            if (key("schemaVersion")) {
                if ((mask & 1) || !take(":") || !take("1")) return false;
                mask |= 1;
            } else if (key("theme")) {
                if ((mask & 2) || !take(":")) return false;
                for (int i = 0; i < 16; ++i) {
                    if (key(themes[i].id)) {
                        value.theme = i;
                        mask |= 2;
                        break;
                    }
                }
                if (!(mask & 2)) return false;
            } else if (key("diagnostics")) {
                if ((mask & 4) || !take(":") || !diagnostics(&value)) return false;
                mask |= 4;
            } else return false;
        } while (take(","));
        if (mask != 7 || !take("}")) return false;
        spaces();
        if (left) return false;
        *out = value;
        return true;
    }
};
#endif
