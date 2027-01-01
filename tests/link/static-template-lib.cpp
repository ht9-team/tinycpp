#include "static-template.h"

Counter library_local() { return &counters::local<int>; }
Counter library_declared() { return &counters::declared<int>; }
Counter library_seeded() { return &counters::seeded<int>; }
Counter library_callback() { return &counters::callback<int>; }
Counter library_shared() { return &counters::shared<int>; }
Counter library_special() { return &counters::special<int>; }
Counter library_hidden() { return &hidden<int>; }
int *library_cell() { return &counters::cell<int>; }
int library_before() { return counters::before_definition(0); }
int library_update(int n) { return counters::shared(n); }
