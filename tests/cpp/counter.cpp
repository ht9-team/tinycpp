#include "counter.h"
void Counter::set(int next) {
    this->value = next;
}
int Counter::add(int amount) {
    adjust(amount);
    return current();
}
int diff(const Counter *a, Counter *b, const Counter *c) {
    return a->current() + c->current() - b->current();
}
int update_ref(int &target, const int &source) {
    target += source;
    return target;
}
