#pragma once
enum class Status { start = -1, ok, done = ok + 7 };
enum class [[nodiscard]] Code : unsigned char;
enum struct Code : unsigned char;
int result(Code);
static_assert(sizeof(Code) == 1);
constexpr Code initial{250};
enum class Code : unsigned char { ok = 250, next [[maybe_unused]] };
enum class Switch : bool;
Switch toggle(Switch);
enum struct Switch : bool { off, on };
enum class Switch : bool;
enum class Opaque;
constexpr Opaque answer{42};
enum class Opaque { value = 42 };
enum Legacy { old_code [[maybe_unused]] = 250 };
enum struct Flag : unsigned long long { low = 1, high = 1ULL << 63 };
Status advance(Status s);
int result(Status s);
int result(Code c);
Flag flip(Flag f);

namespace wire::rx {
    enum class Code : unsigned short;
    int sum(Code, Code);
}
enum class wire::rx::Code : unsigned short { low = 1, high = 40, next };
namespace wire::rx {
    enum class Bit : unsigned char { first = 1, second = 2 };
    Bit operator|(Bit, Bit);
    int mixed(const Code &, const Code &, Bit);
}
namespace wire::tx {
    enum class Code : int { low = -1, high = 2 };
    int sum(Code, Code);
}
int route(wire::rx::Code, wire::tx::Code, wire::rx::Code);
int route(wire::tx::Code, wire::rx::Code, wire::tx::Code);
namespace flags { enum { low = 10 }; }
