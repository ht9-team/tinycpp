// The small prefix forces the following object to need section padding.
char prefix = 7;
alignas(64) extern int counter;
alignas(64) int counter = 19;
alignas(4096) unsigned char block[3] = {1, 2, 3};
alignas(128) auto detected = 23;
alignas(long) char one = 4, two = 5;

int *cached(int value) {
    alignas(256) static int result = value;
    return &result;
}

struct Parts { int x, y; };
Parts parts{20, 22};
alignas(32) auto [first, second] = parts;
int *binding_address() { return &first; }
int sum() { return first + second; }
