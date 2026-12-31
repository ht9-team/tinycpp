#include "adapter.h"
template<class U> int adjust(U &counter, typename U::value_type amount) {
    return relay(counter, amount);
}
template int adjust<Counter>(Counter &, int);
