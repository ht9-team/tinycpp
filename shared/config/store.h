#ifndef TCPP_STORE_H
#define TCPP_STORE_H
#include "settings.h"
#include <string>
#include <cstdio>
#include <cerrno>
#ifdef _WIN32
#include <windows.h>
using Path = std::wstring;
#define TCPP_PATH(s) L##s
#else
#include <unistd.h>
#include <sys/stat.h>
using Path = std::string;
#define TCPP_PATH(s) s
#endif

inline std::string settings_json(const Settings &v) {
    return std::string("{\"schemaVersion\":1,\"theme\":\"") + themes[v.theme].id +
        "\",\"diagnostics\":{\"color\":" + (v.color ? "true" : "false") +
        ",\"debug\":" + (v.debug ? "true" : "false") + "}}\n";
}

inline bool parse_settings(const std::string &text, Settings &out) {
    SettingsReader reader{text.data(), text.size()};
    return reader.parse(&out);
}

inline bool read_small(const Path &path, std::string &text, bool optional = false) {
    text.clear();
#ifdef _WIN32
    FILE *f = _wfopen(path.c_str(), L"rb");
#else
    FILE *f = fopen(path.c_str(), "rb");
#endif
    if (!f) return optional && errno == ENOENT;
    char data[4097];
    size_t n = fread(data, 1, sizeof(data), f);
    bool ok = n && n < sizeof(data) && !ferror(f);
    fclose(f);
    if (ok) text.assign(data, n);
    return ok;
}

inline bool replace_file(const Path &path, const std::string &text) {
    if (text.empty() || text.size() > 4096) return false;
#ifdef _WIN32
    Path tmp = path + L".tmp-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
               std::to_wstring(GetTickCount64());
    HANDLE file = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0;
    bool ok = WriteFile(file, text.data(), (DWORD)text.size(), &n, nullptr) &&
              n == text.size() && FlushFileBuffers(file);
    CloseHandle(file);
    if (ok) ok = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok) DeleteFileW(tmp.c_str());
#else
    struct stat info{};
    if (lstat(path.c_str(), &info) == 0 && !S_ISREG(info.st_mode)) return false;
    Path tmp = path + ".XXXXXX";
    int fd = mkstemp(tmp.data());
    if (fd < 0) return false;
    size_t pos = 0;
    while (pos < text.size()) {
        ssize_t n = write(fd, text.data() + pos, text.size() - pos);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        pos += (size_t)n;
    }
    bool ok = pos == text.size() && fsync(fd) == 0;
    if (close(fd)) ok = false;
    if (ok) ok = rename(tmp.c_str(), path.c_str()) == 0;
    if (!ok) unlink(tmp.c_str());
#endif
    return ok;
}

struct SettingsStore {
    Path path;
    bool load(Settings &out) const {
        std::string text;
        if (!read_small(path, text, true)) return false;
        if (text.empty()) { out = {}; return true; }
        return parse_settings(text, out);
    }
    bool save(const Settings &value) const {
        if (value.theme < 0 || value.theme >= 16) return false;
        std::string old;
        Settings checked{};
        if (!read_small(path, old, true)) return false;
        if (!old.empty()) {
            if (!parse_settings(old, checked)) return false;
            if (settings_json(checked) == settings_json(value)) return true;
            if (!replace_file(path + TCPP_PATH(".bak"), settings_json(checked))) return false;
        }
        return replace_file(path, settings_json(value));
    }
    bool import_file(const Path &from) const {
        std::string text;
        Settings parsed{};
        return read_small(from, text) && parse_settings(text, parsed) && save(parsed);
    }
    bool rollback() const { return import_file(path + TCPP_PATH(".bak")); }
};
#endif
