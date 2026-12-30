#include "typeid.h"
const std::type_info &identify(const BaseType &object) { return typeid(object); }
const std::type_info &plain_id() { return typeid(int); }
bool from_other_unit() {
    DerivedType obj;
    return observe_type(&obj);
}
