#include "sum.h"
#include <initializer_list>

template<class T> struct Sum {
    T value;
    Sum(std::initializer_list<T> items) : value(0) {
        for (T item : items) value += item;
    }
};

int sum_values(int first, int second) {
    Sum result{first, second};
    return result.value;
}
