#include "exception-rtti.h"

Circle &before_header(Shape &shape) { return dynamic_cast<Circle &>(shape); }
#include <exception>
#include <typeinfo>

int calls;
Shape *nothing() { ++calls; return nullptr; }
int main() {
    Shape plain;
    Circle circle;
    if (&require_circle(circle) != &circle || unwound != 1) return 1;
    Shape *p = &plain;
    if (dynamic_cast<Circle *>(p)) return 2;
    try {
        try { require_circle(plain); return 3; }
        catch (const std::exception &e) {
            if (unwound != 2 || !e.what()[0] || typeid(e) != typeid(std::bad_cast)) return 4;
            throw;
        }
    } catch (const std::bad_cast &e) {
        if (!e.what()[0]) return 5;
    }
    try { before_header(plain); return 6; }
    catch (const std::bad_cast &) {}
    int *unused = nullptr;
    if (typeid((++calls, *unused)) != typeid(int) || calls) return 7;
    try {
        if (typeid(*nothing()) == typeid(Shape)) return 8;
        return 9;
    } catch (const std::bad_cast &) { return 10; }
    catch (const std::bad_typeid &e) {
        const std::exception &base = e;
        if (calls != 1 || !base.what()[0] || typeid(base) != typeid(std::bad_typeid)) return 11;
    }
    return 0;
}
