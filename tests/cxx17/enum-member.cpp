struct Packet {
    enum class Code : unsigned char;
#ifdef REPEAT_ENUM_DECLARATIONS
    enum class Code : unsigned char;
#endif
    enum Status : short { start = -2, done = start + 44 };
    static int answer() { return done; }
    struct Header {
        enum Size : unsigned;
        enum class Flag : bool;
    };
};
enum class Packet::Code : unsigned char { active = 42 };
enum Packet::Header::Size : unsigned { length = 7, capacity = 6 * length };
enum struct Packet::Header::Flag : bool { off, on };
enum Packet::Header::Size width = Packet::Header::capacity;
enum Packet::Code code = Packet::Code::active;
using Flag = Packet::Header::Flag;
static_assert(Flag::on == Flag{true});
static_assert(sizeof(Packet::Code) == 1 && sizeof(Packet::Status) == 2);
static_assert(Packet::done == Packet::Status::done);
struct Derived : Packet {};
static_assert(Derived::done == 42 && Derived::Code::active == Packet::Code{42});

template<class T> struct Flags {
    enum class Key : T { first = 1, last = first + 1 };
#ifdef REPEAT_ENUM_DECLARATIONS
    enum Number : T;
#endif
    enum Number : T { low = 40, high = low + 2 };
};
using Small = Flags<short>;
using Large = Flags<unsigned long>;
static_assert(sizeof(Small::Key) == 2 && sizeof(Large::Number) == 8);
static_assert(Small::high == Small::Number::high && Large::low == 40);
static_assert(Small::Key::last == Small::Key{2});

class Private {
    enum Value : int { secret = 42 };
public:
    static int get() { return secret; }
};

int calls;
Packet make() { ++calls; return Packet{}; }
int main() {
    if (width != 42 || code != Packet::Code{42}) return 1;
    if (Packet::answer() != 42 || Private::get() != 42) return 2;
    if (make().done != 42 || calls != 1) return 3;
    return Large::high != 42 || Packet::Header::length != 7;
}
