#include "counter.h"
void Counter::set(int next) {
    this->value = next;
}
int Counter::add(int amount) {
    adjust(amount);
    return current();
}
