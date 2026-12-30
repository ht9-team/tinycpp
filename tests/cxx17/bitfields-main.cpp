#include "bitfields.h"
struct Byte { unsigned char : 1, x : 1, y : 2, : 1, z : 3; };
constexpr Byte byte{1, 2, 3};
static_assert(sizeof(Byte) == 1 && byte.x == 1 && byte.y == 2 && byte.z == 3);
struct Count {
    unsigned n : 3;
    int delta : 5;
    constexpr Count(int x) : n(x), delta(-4) { n += 3; ++delta; }
};
constexpr Count count(6);
static_assert(count.n == 1 && count.delta == -3);
template<int N> struct Mask { unsigned value : N; };
struct Full { unsigned long word : 64; };
struct Pair { unsigned a : 4, b : 4; };
Pair global{1, 9};
auto &[ga, gb] = global;
int calls;
Flags &once() { ++calls; return initial; }
int main() {
    if (initial.a != 5 || initial.b != -7 || initial.c != 2748 || !initial.ok ||
        initial.d != 111 || initial.tail != 37) return 1;
    Flags f = revise(initial);
    if (f.a != 7 || f.b != -11 || f.c != (2748 ^ 255) || f.ok ||
        f.d != 55 || f.tail != 38) return 2;
    const unsigned &copy = f.a;
    if (f.a++ != 7 || f.a || copy != 7 || f.b != -11) return 3;
    if (++f.b != -10 || f.a || f.b != -10) return 4;
    unsigned n = 14;
    if ((f.a = n) != 6 || f.b != -10) return 5;
    if (!(-1 < f.a) || ~f.a != -7 || -f.a != -6 || !(+f.a > -1)) return 6;
    once().b += 2;
    if (calls != 1 || initial.a != 5 || initial.b != -5) return 7;
    Wide w{31, (1UL << 58) + 8};
    Wide result = adjust(w);
    if (result.low != 0 || result.high != (1UL << 58) + 15) return 8;
    Mixed m{5, 1823, 23, 9};
    if (!mixed(m)) return 9;
    Split s{987654321, 3, 17};
    split(s);
    if (s.a != 987654321 || s.b != 9 || s.c != -123456) return 10;
    constexpr Flags local{1, -2, 42, true, 99, 12};
    static_assert(local.b == -2 && local.c == 42 && local.ok && local.d == 99);
    if (byte.z != 3 || count.n != 1 || count.delta != -3 || local.tail != 12) return 11;
    auto &[a, b, c, ok, d, tail] = f;
    a = 2;
    ++b;
    if (f.a != 2 || f.b != -9 || c != f.c || ok || d != 55 || tail != 38) return 12;
    ga += 3;
    gb = 5;
    if (global.a != 4 || global.b != 5) return 13;
    Mask<3> mask{7};
    if (++mask.value || mask.value != 0) return 14;
    Full full{~0UL};
    if (full.word++ != ~0UL || full.word) return 15;
    (calls ? f : initial).b -= 2;
    if (f.b != -11 || initial.b != -5) return 16;
    auto raw = reinterpret_cast<const unsigned char *>(&byte);
    if ((*raw & 238) != 106) return 17;
    ExtraBits e{3, 253, 11, (1UL << 63) + 2, 19};
    update_extra(e);
    if (e.small || e.tag != 3 || e.tail != 11 || e.end != 20 || e.large != (1UL << 63) + 13) return 18;
    if (sizeof(ExtraBits) != 24 || alignof(ExtraBits) != 8) return 19;
    if (reinterpret_cast<unsigned long>(&e.tail) - reinterpret_cast<unsigned long>(&e) != 5) return 20;
    return 0;
}
