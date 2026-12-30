#include "unicode.h"
#include <type_traits>

static_assert(sizeof(wchar_t) == 4 && sizeof(char16_t) == 2 && sizeof(char32_t) == 4);
static_assert(std::is_integral_v<char16_t> && std::is_integral_v<char32_t> && std::is_integral_v<wchar_t>);
static_assert(!std::is_same_v<char16_t, unsigned short> && !std::is_same_v<char32_t, unsigned>);
static_assert(!std::is_same_v<wchar_t, int>);
static_assert(std::is_same_v<decltype(+u'a'), int>);
static_assert(std::is_same_v<decltype(+L'a'), int>);
static_assert(std::is_same_v<decltype(+U'a'), unsigned>);
static_assert(u'中' == 0x4e2d && U'🙂' == 0x1f642 && L'\U0001f642' == 0x1f642);
static_assert(sizeof(u"🙂") == 6 && sizeof(U"🙂") == 8);
constexpr char16_t units[] = u"\U0001f642" "中";
constexpr char32_t points[] = "🙂" U"\u4e2d";
constexpr wchar_t wide[] = LR"tag(中🙂)tag";
constexpr const char16_t *last = u"🙂中" + 2;
static_assert(units[0] == 0xd83d && units[1] == 0xde42 && *last == 0x4e2d);
static_assert(points[0] == 0x1f642 && wide[1] == 0x1f642);
static_assert(uR"(a\nb)"[1] == u'\\' && UR"(a\nb)"[2] == U'n');
static_assert(u"\xFFFF"[0] == 65535 && U"\xFFFFFFFF"[0] == 0xffffffffu);
static_assert((char32_t)0xffffffffu > 0 && (wchar_t)-1 < 0);
constexpr int promoted(int) { return 1; }
constexpr int promoted(unsigned) { return 2; }
static_assert(promoted(u'a') == 1 && promoted(U'a') == 2 && promoted(L'a') == 1);

int main() {
    if (tag(u'x') != 16 || tag(U'x') != 32 || tag(L'x') != 4) return 1;
    if (next_unit(65534) != 65535 || next_unit(65535) != 0) return 2;
    if (widen((char32_t)0xffffffffu) != 4294967295UL) return 3;
    if (inspect_text(units, points, wide)) return 4;
    if (inspect_text(u"🙂中", U"🙂中", L"中🙂")) return 5;
    char16_t local[] = u"🙂中";
    return local[1] != 0xde42 || *last != local[2] || local[3] != 0;
}
