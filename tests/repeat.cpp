#include "tcpp.h"
#include <stdio.h>
#include <string.h>

// Both sources share the specialization. Only the selected constructor
// differs, so a stale diagnostic or instantiation affects the next pass.
#define MEMBER_CASE "struct P { int n; };" \
    "template<class T> struct Holder { T item = T(42);" \
    " Holder(){} Holder(T v): item(v){} };"
static const char supplied[] = MEMBER_CASE
    "int main(){ Holder<P> h{P{21}}; return h.item.n != 21; }";
static const char missing[] = MEMBER_CASE
    "int main(){ Holder<P> h; return h.item.n; }";
#undef MEMBER_CASE

// Both variants share a byte offset. A failed inactive read must not
// affect the next translation unit, even when it declares the same names.
#define UNION_CASE "struct Packet { char tag; union { unsigned code : 6; int data; };" \
    "constexpr Packet(int n):tag(1),code(n){} }; constexpr Packet p(37);"
static const char active[] = UNION_CASE
    "static_assert(p.code==37); int main(){return p.code!=37;}";
static const char inactive[] = UNION_CASE
    "static_assert(p.data==37); int main(){return 0;}";
#undef UNION_CASE

int main() {
    const char good[] = "int main(){return 42;}";
    const char bad[] = "int main(){return 42}";
    TCPPState enabled = {}, plain = {};
    enabled.pass = &stats_pass;
    ObjectImage a = {}, b = {};
    for (int i = 0; i < 100000; ++i) {
        if (!tcpp_compile(&enabled, {good, sizeof(good)-1}, &a) ||
            !tcpp_compile(&plain, {good, sizeof(good)-1}, &b) ||
            !a.size || a.size != b.size || memcmp(a.data, b.data, a.size) ||
            enabled.error.message || enabled.stats.functions != 1 ||
            enabled.stats.text_bytes != 6 || plain.stats.functions != 0)
            return 1;
        if (tcpp_compile(&enabled, {bad, sizeof(bad)-1}, &a) ||
            a.size || !enabled.error.message || enabled.stats.functions)
            return 2;
    }
    puts("100000 iterations, 300000 compilations, independent states OK");
    if (!tcpp_compile(&plain, {supplied, sizeof(supplied)-1}, &b) || !b.size || plain.error.message)
        return 3;
    for (int i = 0; i < 1000; ++i) {
        if (tcpp_compile(&enabled, {missing, sizeof(missing)-1}, &a) ||
            a.size || !enabled.error.message || !enabled.error.at.line || enabled.stats.functions)
            return 4;
        if (!tcpp_compile(&enabled, {supplied, sizeof(supplied)-1}, &a) ||
            enabled.error.message || !enabled.stats.functions ||
            a.size != b.size || memcmp(a.data, b.data, a.size))
            return 5;
    }
    puts("1000 deferred constructor failure/recovery cycles, identical ELF objects OK");
    if (!tcpp_compile(&plain, {active, sizeof(active)-1}, &b) || !b.size || plain.error.message)
        return 6;
    for (int i = 0; i < 1000; ++i) {
        if (tcpp_compile(&enabled, {inactive, sizeof(inactive)-1}, &a) ||
            a.size || !enabled.error.message || !enabled.error.at.line || enabled.stats.functions)
            return 7;
        if (!tcpp_compile(&enabled, {active, sizeof(active)-1}, &a) ||
            enabled.error.message || !enabled.stats.functions ||
            a.size != b.size || memcmp(a.data, b.data, a.size))
            return 8;
    }
    puts("1000 inactive union failure/recovery cycles, identical ELF objects OK");
    return 0;
}
