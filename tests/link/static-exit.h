#pragma once

extern "C" int puts(const char *);

struct ExitLog {
    const char *finish;
    ExitLog(const char *start, const char *stop) : finish(stop) { puts(start); }
    ~ExitLog() { puts(finish); }
};

inline ExitLog *shared_log() {
    static ExitLog log("shared+", "shared-");
    return &log;
}

ExitLog *library_log();
ExitLog *during_startup();
ExitLog *startup_address();
int *attempt(bool abandon, int value);
