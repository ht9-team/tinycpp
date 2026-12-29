#include "tcpp.h"
#include <algorithm>

// A linker test: choose a function boundary in stable symbol-table order.
// Keep the code within every function and all symbol names intact.
static bool place_functions(PassStats *stats, Unit *unit, size_t seed) {
    ObjectImage &text = unit->text;
    if (stats->text_bytes != text.size) return false;
    if (!stats->functions) return !text.size;
    size_t index = seed % stats->functions;
    if (!index) return true;
    size_t cut = 0;
    for (Symbol *s = unit->symbols; s; s = s->next) {
        if (s->defined && !s->literal && s->arity >= 0 && s->offset && !--index) {
            cut = s->offset;
            break;
        }
    }
    if (!cut || cut >= text.size) return false;
    stats->split = cut;
    auto moved = [cut, length = text.size](size_t offset) {
        return offset < cut ? offset + (length - cut) : offset - cut;
    };
    for (Symbol *s = unit->symbols; s; s = s->next)
        if (s->defined && !s->literal && s->arity >= 0)
            s->offset = moved(s->offset);
    for (Relocation *r = unit->relocs; r; r = r->next)
        r->offset = moved(r->offset);
    std::rotate(text.data, text.data + cut, text.data + text.size);
    return true;
}

static void record_function(PassStats *stats, const Function *) {
    ++stats->functions;
}
static void record_size(PassStats *stats, const FunctionCode *code) {
    stats->text_bytes += code->size;
}
const Pass layout_pass = {record_function, record_size, place_functions};
