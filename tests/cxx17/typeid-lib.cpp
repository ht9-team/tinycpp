#include "typeid.h"
const std::type_info &identify(const BaseType &object) { return typeid(object); }
const std::type_info &plain_id() { return typeid(int); }
bool from_other_unit() {
    DerivedType obj;
    return observe_type(&obj);
}
const std::type_info &unknown_id() { return typeid(Pending[]); }
const std::type_info &fixed_id() { return typeid(Pending[3]); }
