#ifndef TCPP_STAT_H
#define TCPP_STAT_H
// Linux x86-64 stat layout, including reserved trailing fields.
struct stat {
    unsigned long st_dev, st_ino, st_nlink;
    unsigned st_mode, st_uid, st_gid, pad;
    unsigned long st_rdev;
    long st_size, st_blksize, st_blocks;
    long times[6];
    long reserved[3];
};
#define S_ISREG(m) (((m) & 0xf000) == 0x8000)
#define S_IRWXU 448
extern "C" int stat(const char *, struct stat *);
extern "C" int lstat(const char *, struct stat *);
extern "C" int fchmod(int, unsigned);
#endif
