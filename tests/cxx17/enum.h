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

enum Mode : unsigned char;
int classify(Mode);
int classify(int);
int promoted(unsigned char);
int promoted(int);
enum Mode : unsigned char { off_mode, safe_mode = 41, next_mode = safe_mode + 1 };
enum Size : unsigned int { high_bit = 0x80000000u };
namespace wire::rx { enum Temp : short; }
enum wire::rx::Temp : short { cold = -3, mild = 12 };
wire::rx::Temp read_temp(wire::rx::Temp);

enum Threshold { below_zero = -1, upper = 4294967296UL };
enum Counter { edge = 2147483647, past_edge };
int classify(Legacy);
int classify(Counter);
Threshold opposite(Threshold);
namespace transfer {
    enum State { waiting, ready = 42 };
    enum { first = ready, second = first + 1 };
    State next(State);
}
