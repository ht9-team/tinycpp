#pragma once
#define FROM_HEADER __LINE__
#define CURRENT_PATH() __FILE__
#line 61 "generated/detail.hpp"
constexpr int header_line = FROM_HEADER;
const char *header_path = CURRENT_PATH();
#include "relative.h"
constexpr int after_relative = __LINE__;
