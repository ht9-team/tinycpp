#pragma once
#include <cstdarg>

enum class Channel : unsigned char { primary = 251, backup = 252 };
enum Reading { invalid = -1, valid = 4294967296UL };
Reading read_samples(std::va_list args);
int classify(Reading value);
int classify(int value);
