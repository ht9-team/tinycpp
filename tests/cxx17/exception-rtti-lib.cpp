// No standard headers here. The caller must still recognize std::bad_cast.
#include "exception-rtti.h"
int unwound;
struct Guard { ~Guard() { ++unwound; } };
Circle &require_circle(Shape &shape) {
    Guard guard;
    return dynamic_cast<Circle &>(shape);
}
