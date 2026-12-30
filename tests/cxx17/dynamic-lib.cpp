#include "dynamic.h"
Branch *as_branch(Item *item) { return dynamic_cast<Branch *>(item); }
Last *as_last(Item *item) { return dynamic_cast<Last *>(item); }
bool cross_unit() {
    Last last;
    return consumer(&last);
}
Second *cross(Item *p) { return dynamic_cast<Second *>(p); }
Diamond *complete(Item *p) { return dynamic_cast<Diamond *>(p); }
Item *ambiguous(Observer *p) { return dynamic_cast<Item *>(p); }
PlainSide &side(Item &p) { return dynamic_cast<PlainSide &>(p); }
