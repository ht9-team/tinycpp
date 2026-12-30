#include "dynamic.h"
Branch *as_branch(Item *item) { return dynamic_cast<Branch *>(item); }
Last *as_last(Item *item) { return dynamic_cast<Last *>(item); }
bool cross_unit() {
    Last last;
    return consumer(&last);
}
