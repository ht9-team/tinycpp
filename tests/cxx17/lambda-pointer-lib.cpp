extern "C" int apply(int (*cb)(int), int n) { return cb(n); }
