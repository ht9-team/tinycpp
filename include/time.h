#ifndef TCPP_TIME_H
#define TCPP_TIME_H
#include <stddef.h>
typedef long time_t;
struct tm {
    int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst;
    long tm_gmtoff;
    const char *tm_zone;
};
extern "C" time_t time(time_t *);
extern "C" tm *localtime_r(const time_t *, tm *);
extern "C" size_t strftime(char *, size_t, const char *, const tm *);
#endif
