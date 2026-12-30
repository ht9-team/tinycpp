#pragma once
#include <typeinfo>
struct BaseType {
    virtual int id() const { return 1; }
};
struct DerivedType final : BaseType {
    int id() const override { return 2; }
};
const std::type_info &identify(const BaseType &object);
const std::type_info &plain_id();
bool from_other_unit();
bool observe_type(BaseType *p);
struct Pending;
const std::type_info &unknown_id();
const std::type_info &fixed_id();
struct OtherBase { virtual int second() { return 8; } };
struct BothBases : OtherBase, BaseType {};
