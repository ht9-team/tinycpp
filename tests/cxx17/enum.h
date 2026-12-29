#pragma once
enum class Status { start = -1, ok, done = ok + 7 };
enum class Code : unsigned char { ok = 250, next };
enum struct Flag : unsigned long long { low = 1, high = 1ULL << 63 };
Status advance(Status s);
int result(Status s);
int result(Code c);
Flag flip(Flag f);
