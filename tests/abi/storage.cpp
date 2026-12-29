#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct Pair { int first; int second; };

int main() {
    uint32_t all = (unsigned)-1;
    if (all / 2 != INT32_MAX || all >> 31 != 1) return 1;
    if ((uint64_t)all + 1 != ((size_t)1 << 32)) return 2;
    if ((uint8_t)-1 != 255 || (char)255 != -1 || (int)(size_t)-3 != -3) return 3;
    if ((SIZE_MAX >> 63) != 1 || sizeof(uint32_t) != 4) return 4;
    Pair source = {41, 17};
    void *memory = calloc(2, sizeof(Pair));
    if (!memory) return 5;
    Pair *items = (Pair *)memory;
    memcpy(items, &source, sizeof(Pair));
    if (items[0].first != 41 || items[1].second != 0) return 6;
    unsigned char *bytes = (unsigned char *)(items + 1);
    memset(bytes, 255, sizeof(Pair));
    int result = bytes[2] == 255 && items[1].first == -1 ? 0 : 7;
    free(items);
    return result;
}
