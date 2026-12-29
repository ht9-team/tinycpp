#include "tcpp.h"
#include <stdio.h>
#include <string.h>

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
    return 0;
}
