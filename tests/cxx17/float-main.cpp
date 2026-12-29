#include "float.h"
static_assert(sizeof(float) == 4 && sizeof(double) == 8);
static_assert(sizeof(1.f + 1) == 4 && sizeof(1.f + 1.) == 8);
static_assert(0x1.5p+5 == 42 && 42.e-1 == 4.2 && 4'2.0e+0 == 42);
static_assert(0x1p-149f > 0 && 0x1p-1074 > 0 && 0x1.fffffffffffffp1023 > 1e308);
static_assert(0.1 == 0x1.999999999999ap-4 && 0.1f == 0x1.99999ap-4f);
static_assert(1.000000059604644775390625f == 1.f);
static_assert(1.000000059604644775390626f > 1.f);
static_assert(.25f + .75 == 1 && static_cast<int>(-3.9) == -3);
static_assert(!-0.0 && -0.f == 0 && 1e-7f < 0.001);
static_assert(static_cast<unsigned long long>(0x1.8p63) == 0xc000000000000000ULL);
static_assert(static_cast<double>(0xffffffffffffffffULL) == 0x1p64);
constexpr int mixed_width(int n) {
    unsigned long mask = 1;
    mask |= 1ULL << 52;
    n /= 3LL;
    unsigned x = 0xffffffffU;
    x /= -2L;
    return mask == 0x10000000000001ULL && x == 0x80000001U ? n : 0;
}
static_assert(mixed_width(-126) == -42);
constexpr double scale(double x) { x *= 2; ++x; return x; }
static_assert(scale(20.5) == 42);
constexpr float a = 1.25f;
constexpr auto fraction = .25;
struct Limit { static constexpr double factor = 2.; };
static_assert(a * Limit::factor + fraction == 2.75);
double global = -2.5;
float table[3] = { .5f, 1.f, 1.5f };
template<class T> T square(T x) { return x * x; }
int main() {
    if (mix(10.5, 4, 6.f, 3, 2.) != 42.) return 1;
    if (many(1.,1,2.f,2,3.,3,4.f,4,5.,5,6.f,6,7.,7,8.f,9.,10.f,8) != 91.) return 2;
    if (classify(1.f) != 1 || classify(1.0) != 2 || classify(1) != 3) return 3;
    if (from_u64(0xffffffffffffffffULL) != 0x1p64 ||
        to_u64(0x1.8p63) != 0xc000000000000000ULL) return 4;
    constexpr auto local = fraction;
    static_assert(local == .25);
    const float ordinary = a;
    float x = ordinary;
    double y = global;
    adjust(x, y);
    if (x != 1.5f || y != -5 || x++ != 1.5 || --y != -6 || x != 2.5) return 5;
    if (twice(table[2]) != 3.f || plus(.75) != 1 || plus(plus(1.,2.), plus(3.,4.)) != 10) return 6;
    double (*fp)(double) = identity;
    if (fp(-1.25) != -1.25 || square(1.5f) != 2.25 || square(2.) != 4) return 7;
    if ((int)identity(-4.75) != -4 || static_cast<unsigned>(identity(4294967295.)) != 4294967295U) return 8;
    double zero = identity(-0.);
    if (zero || !identity(.5) || zero != 0. || 1. / zero >= 0.) return 9;
    double nan = zero / zero;
    if (nan == nan || !(nan != nan) || nan < 1. || nan <= 1. || nan > 1. || nan >= 1. || !nan) return 10;
    if (scale(20.5) != 42 || !(y <= x && x > y && x >= 2.5 && y < 0)) return 11;
    int value = 40;
    value += 2.75;
    if (value != 42 || (x > 2 ? .25 : 10) != .25) return 12;
    Vec3 original = {{1.25f, 2.5f, 3.75f}};
    Vec3 rev = reverse_vec(original);
    if (rev.values[0] != 3.75f || rev.values[1] != 2.5f || rev.values[2] != 1.25f) return 13;
    Numbers nums{4., 6.};
    Numbers scaled = scale_pair(.5, nums, 7);
    if (scaled.first != 2 || scaled.second != 42) return 14;
    Sample s{10, 20.};
    Reversed r = flip(s);
    Sample result = flip(r);
    if (r.tag != 11 || r.value != 21 || result.tag != 12 || result.value != 42) return 15;
    Packed packed = step(Packed{1.5f, 41});
    if (packed.value != 2 || packed.tag != 42) return 16;
    Block block = {{1., 10.}, 21.};
    Block moved = shifted(block, 2.);
    if (moved.point.first != 3 || moved.point.second != 8 || moved.scale != 42) return 17;
    if (rollback_gp(1, 2, 3, 4, 5, 6, s, 11.) != 42) return 18;
    if (rollback_fp(1, 2, 3, 4, 5, 6, 7, r, nums, 4) != 62) return 19;
    if (mixed_width(-126) != -42) return 20;
    int items[2] = {-128, 8};
    int index = 0;
    items[index++] /= 3L;
    if (index != 1 || items[0] != -42 || items[1] != 8) return 21;
    return 0;
}
