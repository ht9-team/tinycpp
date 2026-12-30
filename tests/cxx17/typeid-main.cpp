#include "typeid.h"
struct Pending { long value; };
#include <type_traits>
int calls;
BaseType *get(BaseType *p) { ++calls; return p; }
int side_effect() { ++calls; return 42; }
bool observe_type(BaseType *p) {
    return typeid(*p) == typeid(DerivedType) && typeid(*p) != typeid(BaseType);
}
static_assert(std::is_same_v<decltype(typeid(int)), const std::type_info &>);
int main() {
    BaseType b;
    DerivedType d;
    if (!from_other_unit() || identify(d) != typeid(DerivedType) || identify(b) != typeid(BaseType)) return 1;
    if (typeid(side_effect()) != plain_id() || calls != 0) return 2;
    if (typeid(*get(&d)) != typeid(d) || calls != 1) return 3;
    if (typeid(get(&d)) != typeid(BaseType *) || calls != 1) return 4;
    if (typeid(const int &) != typeid(int) || typeid(int *) == typeid(const int *)) return 5;
    if (typeid(int).hash_code() != plain_id().hash_code() || !typeid(double).name()[0]) return 6;
    if (typeid(int).before(typeid(long)) == typeid(long).before(typeid(int))) return 7;
    if (typeid(int[2]) == typeid(int[3]) || typeid(int[2]) == typeid(int *)) return 8;
    using Fn = int();
    if (typeid(side_effect) != typeid(Fn) || typeid(&side_effect) == typeid(Fn)) return 9;
    if (typeid(const int[2][3]) != typeid(int[2][3])) return 10;
    if (typeid(const int *[3]) == typeid(int *[3])) return 11;
    if (unknown_id() != typeid(Pending[]) || fixed_id() != typeid(Pending[3])) return 12;
    if (fixed_id() == unknown_id() || fixed_id() == typeid(Pending[4])) return 13;
    if (typeid(int[]) != typeid(const int[]) || typeid(int[]) == typeid(int[2])) return 14;
    if (typeid(int[][3]) == typeid(int[][4]) || typeid(int[][3]) == typeid(int[1][3])) return 15;
    if (typeid(int (*)[]) == typeid(int (*)[1])) return 16;
    BothBases both;
    if (identify(both) != typeid(BothBases)) return 17;
    return 0;
}
